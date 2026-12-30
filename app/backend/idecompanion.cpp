#include "idecompanion.h"
#include "luarideutils.h"
#include "luarutils.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>
#include <cstring>
#include <limits>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <wincrypt.h>
#endif

namespace {

const QString kExpGroup = QStringLiteral("LuarPlayExperimental");
const QString kEnabledKey = QStringLiteral("ideCompanionEnabled");
const QString kPinLegacyKey = QStringLiteral("idePairingPin");
const QString kPinDpapiKey = QStringLiteral("idePairingPinDpapi");
const QString kAllowLegacyKey = QStringLiteral("ideAllowLegacyPinAuth");

constexpr int kSocketTimeoutMs = 3000;
constexpr int kMaxFailedAttempts = 5;
constexpr qint64 kLockoutDurationMs = 60000;
constexpr qint64 kRateWindowMs = 60000;
constexpr int kMaxRequestsPerWindow = 45;
constexpr int kMaxChallengesPerWindow = 12;
constexpr int kMaxPendingChallenges = 32;
constexpr int kMaxSeenNonces = 512;

#ifdef Q_OS_WIN
int categoryRank(const QString& category)
{
    if (category == QLatin1String("ide")) {
        return 0;
    }
    if (category == QLatin1String("terminal")) {
        return 1;
    }
    if (category == QLatin1String("browser")) {
        return 2;
    }
    return 3;
}

struct MonitorEnumState
{
    QList<HMONITOR> monitors;
};

BOOL CALLBACK enumMonitorsProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam)
{
    auto* state = reinterpret_cast<MonitorEnumState*>(lParam);
    if (state) {
        state->monitors.append(hMonitor);
    }
    return TRUE;
}

bool isWindowDwmCloaked(HWND hwnd)
{
    using DwmGetAttrFn = HRESULT(WINAPI*)(HWND, DWORD, PVOID, DWORD);
    static DwmGetAttrFn s_fn = []() -> DwmGetAttrFn {
        HMODULE mod = GetModuleHandleW(L"dwmapi.dll");
        if (!mod) {
            mod = LoadLibraryW(L"dwmapi.dll");
        }
        if (!mod) {
            return nullptr;
        }
        FARPROC raw = GetProcAddress(mod, "DwmGetWindowAttribute");
        DwmGetAttrFn fn = nullptr;
        if (raw) {
            std::memcpy(&fn, &raw, sizeof(fn));
        }
        return fn;
    }();
    if (!s_fn) {
        return false;
    }
    DWORD cloaked = 0;
    constexpr DWORD kDwmwaCloaked = 14;
    if (SUCCEEDED(s_fn(hwnd, kDwmwaCloaked, &cloaked, sizeof(cloaked)))) {
        return cloaked != 0;
    }
    return false;
}

bool isProcessElevated(HANDLE processHandle)
{
    HANDLE token = nullptr;
    if (!OpenProcessToken(processHandle, TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elevation;
    ZeroMemory(&elevation, sizeof(elevation));
    DWORD size = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) != FALSE;
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

struct WindowEnumState
{
    QVariantList windows;
    QList<HMONITOR> monitors;
    HWND foregroundHwnd = nullptr;
    DWORD selfPid = 0;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam)
{
    auto* state = reinterpret_cast<WindowEnumState*>(lParam);
    if (!state || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }
    if (isWindowDwmCloaked(hwnd)) {
        return TRUE;
    }

    const int titleLen = GetWindowTextLengthW(hwnd);
    if (titleLen <= 0) {
        return TRUE;
    }
    QString rawTitle(titleLen + 1, Qt::Uninitialized);
    const int copied = GetWindowTextW(hwnd, reinterpret_cast<wchar_t*>(rawTitle.data()), titleLen + 1);
    if (copied <= 0) {
        return TRUE;
    }
    rawTitle.truncate(copied);
    const QString cleanTitle = LuarIdeUtils::sanitizeWindowTitle(rawTitle);
    if (cleanTitle.isEmpty() || cleanTitle == QLatin1String("Program Manager")) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    QString processName;
    if (pid != 0) {
        HANDLE procHandle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (procHandle != nullptr) {
            wchar_t pathBuf[MAX_PATH] = { 0 };
            DWORD pathLen = MAX_PATH;
            if (QueryFullProcessImageNameW(procHandle, 0, pathBuf, &pathLen) && pathLen > 0) {
                processName = QFileInfo(QString::fromWCharArray(pathBuf, static_cast<int>(pathLen))).fileName();
            }
            CloseHandle(procHandle);
        }
    }

    int monitorIndex = 1;
    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    const int foundMon = state->monitors.indexOf(hMon);
    if (foundMon >= 0) {
        monitorIndex = foundMon + 1;
    }

    const QString ideId = LuarIdeUtils::identifyIdeId(processName, cleanTitle);
    QVariantMap entry;
    entry.insert(QStringLiteral("hwnd"), QString::number(reinterpret_cast<quintptr>(hwnd)));
    entry.insert(QStringLiteral("pid"), static_cast<qulonglong>(pid));
    entry.insert(QStringLiteral("title"), cleanTitle);
    entry.insert(QStringLiteral("process"), processName);
    entry.insert(QStringLiteral("category"), LuarIdeUtils::classifyWindowCategory(processName, cleanTitle));
    entry.insert(QStringLiteral("ideId"), ideId);
    entry.insert(QStringLiteral("minimized"), IsIconic(hwnd) != FALSE);
    entry.insert(QStringLiteral("focused"), hwnd == state->foregroundHwnd);
    entry.insert(QStringLiteral("monitor"), monitorIndex);
    state->windows.append(entry);
    return TRUE;
}

void appendGlobbedFiles(QStringList& out, const QString& baseDir, const QString& relativeBinExe)
{
    if (baseDir.isEmpty()) {
        return;
    }
    QDir root(baseDir);
    if (!root.exists()) {
        return;
    }
    const QStringList subdirs = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& sub : subdirs) {
        const QString candidate = root.filePath(sub + QLatin1Char('/') + relativeBinExe);
        if (QFileInfo::exists(candidate) && QFileInfo(candidate).isFile()) {
            out.append(candidate);
        }
    }
}
#endif

} // namespace

IdeCompanion::IdeCompanion(QObject* parent)
    : QObject(parent)
    , m_statusText(tr("Desativado (experimental)."))
{
    loadOrCreatePin();

    QSettings settings;
    settings.beginGroup(kExpGroup);
    m_enabled = settings.value(kEnabledKey, false).toBool();
    m_allowLegacyPinAuth = settings.value(kAllowLegacyKey, false).toBool();
    settings.endGroup();

    if (m_enabled) {
        refreshAll();
        startServer();
    }
}

IdeCompanion::~IdeCompanion()
{
    stopServer();
#ifdef Q_OS_WIN
    if (!m_pairingPin.isEmpty()) {
        SecureZeroMemory(m_pairingPin.data(), static_cast<SIZE_T>(m_pairingPin.size()) * sizeof(QChar));
    }
#endif
}

quint16 IdeCompanion::serverPort() const
{
    return m_server ? m_server->serverPort() : 0;
}

void IdeCompanion::setOverrideSessionTtlSeconds(int seconds)
{
    m_sessionTtlSeconds = qBound(1, seconds, 86400);
}

void IdeCompanion::setOverrideChallengeTtlSeconds(int seconds)
{
    m_challengeTtlSeconds = qBound(1, seconds, 300);
}

void IdeCompanion::setPairingPinForTest(const QString& pin)
{
    if (LuarIdeUtils::isValidIdePin(pin)) {
        m_pairingPin = pin;
        revokeAllSessions();
    }
}

QString IdeCompanion::generateSixDigitPin() const
{
    const quint32 value = QRandomGenerator::system()->bounded(1000000U);
    return QString::number(value).rightJustified(6, QLatin1Char('0'));
}

QByteArray IdeCompanion::generateRandomHex(int numBytes) const
{
    QByteArray raw(numBytes, Qt::Uninitialized);
    QRandomGenerator* rng = QRandomGenerator::system();
    for (int i = 0; i < numBytes; ++i) {
        raw[i] = static_cast<char>(rng->bounded(256));
    }
    return raw.toHex();
}

void IdeCompanion::persistPin(const QString& pin)
{
    QSettings settings;
    settings.beginGroup(kExpGroup);
#ifdef Q_OS_WIN
    QByteArray plain = pin.toUtf8();
    DATA_BLOB inBlob;
    inBlob.cbData = static_cast<DWORD>(plain.size());
    inBlob.pbData = reinterpret_cast<BYTE*>(plain.data());
    DATA_BLOB outBlob;
    outBlob.cbData = 0;
    outBlob.pbData = nullptr;

    const bool ok = CryptProtectData(&inBlob, L"LuarPlay IDE Companion PIN",
                                     nullptr, nullptr, nullptr,
                                     CRYPTPROTECT_UI_FORBIDDEN, &outBlob) != FALSE;
    SecureZeroMemory(plain.data(), static_cast<SIZE_T>(plain.size()));
    if (ok) {
        const QByteArray cipher(reinterpret_cast<const char*>(outBlob.pbData),
                                static_cast<int>(outBlob.cbData));
        LocalFree(outBlob.pbData);
        settings.setValue(kPinDpapiKey, cipher.toBase64());
        settings.remove(kPinLegacyKey);
    } else {
        settings.setValue(kPinLegacyKey, pin);
    }
#else
    settings.setValue(kPinLegacyKey, pin);
#endif
    settings.endGroup();
    settings.sync();
}

void IdeCompanion::loadOrCreatePin()
{
    QSettings settings;
    settings.beginGroup(kExpGroup);
    QString loaded;

#ifdef Q_OS_WIN
    const QByteArray encoded = settings.value(kPinDpapiKey).toByteArray();
    if (!encoded.isEmpty()) {
        QByteArray cipher = QByteArray::fromBase64(encoded);
        DATA_BLOB inBlob;
        inBlob.cbData = static_cast<DWORD>(cipher.size());
        inBlob.pbData = reinterpret_cast<BYTE*>(cipher.data());
        DATA_BLOB outBlob;
        outBlob.cbData = 0;
        outBlob.pbData = nullptr;
        if (CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr,
                               CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
            loaded = QString::fromUtf8(reinterpret_cast<const char*>(outBlob.pbData),
                                       static_cast<int>(outBlob.cbData)).trimmed();
            SecureZeroMemory(outBlob.pbData, outBlob.cbData);
            LocalFree(outBlob.pbData);
        }
    }
    if (!LuarIdeUtils::isValidIdePin(loaded)) {
        const QString legacyPlain = settings.value(kPinLegacyKey).toString().trimmed();
        if (LuarIdeUtils::isValidIdePin(legacyPlain)) {
            loaded = legacyPlain;
            settings.endGroup();
            persistPin(loaded);
            m_pairingPin = loaded;
            return;
        }
    }
#else
    loaded = settings.value(kPinLegacyKey).toString().trimmed();
#endif
    settings.endGroup();

    if (LuarIdeUtils::isValidIdePin(loaded)) {
        m_pairingPin = loaded;
    } else {
        m_pairingPin = generateSixDigitPin();
        persistPin(m_pairingPin);
    }
}

void IdeCompanion::regeneratePin()
{
    m_pairingPin = generateSixDigitPin();
    m_challenges.clear();
    m_sessions.clear();
    m_seenNonces.clear();
    m_peerRates.clear();
    persistPin(m_pairingPin);
    emit stateChanged();
}

void IdeCompanion::revokeAllSessions()
{
    m_challenges.clear();
    m_sessions.clear();
    m_seenNonces.clear();
    emit stateChanged();
}

void IdeCompanion::setAllowLegacyPinAuth(bool allow)
{
    if (m_allowLegacyPinAuth == allow) {
        return;
    }
    m_allowLegacyPinAuth = allow;
    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.setValue(kAllowLegacyKey, m_allowLegacyPinAuth);
    settings.endGroup();
    settings.sync();
    emit stateChanged();
}

void IdeCompanion::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;

    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.setValue(kEnabledKey, m_enabled);
    settings.endGroup();
    settings.sync();

    if (m_enabled) {
        refreshAll();
        startServer();
    } else {
        stopServer();
        m_detectedIdes.clear();
        m_openWindows.clear();
        m_statusText = tr("Desativado (experimental).");
        emit dataChanged();
    }
    emit stateChanged();
}

void IdeCompanion::startServer()
{
    startServerOnPort(kIdeCompanionPort, QHostAddress::AnyIPv4);
}

bool IdeCompanion::startServerOnPort(quint16 port, const QHostAddress& bindAddress)
{
    if (m_server != nullptr) {
        return m_listening;
    }
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &IdeCompanion::handleNewConnection);

    if (m_server->listen(bindAddress, port)) {
        m_listening = true;
        m_statusText = tr("Ativo na porta TCP %1 · Protocolo v2 (HMAC-SHA256).")
                           .arg(m_server->serverPort());
    } else {
        m_listening = false;
        m_statusText = tr("Falha ao abrir porta TCP %1: %2")
                           .arg(port)
                           .arg(m_server->errorString());
        m_server->deleteLater();
        m_server = nullptr;
    }
    emit stateChanged();
    return m_listening;
}

void IdeCompanion::stopServer()
{
    const QList<QTcpSocket*> sockets = m_activeSockets.values();
    m_activeSockets.clear();
    for (QTcpSocket* socket : sockets) {
        if (socket) {
            socket->abort();
            socket->deleteLater();
        }
    }
    if (m_server != nullptr) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    m_challenges.clear();
    m_sessions.clear();
    m_seenNonces.clear();
    m_listening = false;
}

QString IdeCompanion::normalizePeerKey(const QHostAddress& addr) const
{
    bool ok = false;
    const quint32 v4 = addr.toIPv4Address(&ok);
    if (ok) {
        return QHostAddress(v4).toString();
    }
    return addr.toString();
}

void IdeCompanion::pruneSecurityState(qint64 nowMs)
{
    for (auto it = m_challenges.begin(); it != m_challenges.end();) {
        if (nowMs >= it.value().expiresAtMs) {
            it = m_challenges.erase(it);
        } else {
            ++it;
        }
    }
    const int beforeSessions = m_sessions.size();
    for (auto it = m_sessions.begin(); it != m_sessions.end();) {
        if (nowMs >= it.value().expiresAtMs) {
            it = m_sessions.erase(it);
        } else {
            ++it;
        }
    }
    if (m_sessions.size() != beforeSessions) {
        emit stateChanged();
    }
    for (auto it = m_seenNonces.begin(); it != m_seenNonces.end();) {
        if (nowMs >= it.value()) {
            it = m_seenNonces.erase(it);
        } else {
            ++it;
        }
    }
    for (auto it = m_peerRates.begin(); it != m_peerRates.end();) {
        const PeerRateState& st = it.value();
        if (nowMs > st.lockoutUntilMs && (nowMs - st.windowStartMs) > (kRateWindowMs * 2)) {
            it = m_peerRates.erase(it);
        } else {
            ++it;
        }
    }
}

bool IdeCompanion::checkAndRecordRequestRate(const QString& peerKey, qint64 nowMs, bool isChallenge)
{
    PeerRateState& st = m_peerRates[peerKey];
    if (nowMs < st.lockoutUntilMs) {
        return false;
    }
    if (st.windowStartMs == 0 || (nowMs - st.windowStartMs) >= kRateWindowMs) {
        st.windowStartMs = nowMs;
        st.requestCount = 0;
        st.challengeCount = 0;
    }
    ++st.requestCount;
    if (st.requestCount > kMaxRequestsPerWindow) {
        return false;
    }
    if (isChallenge) {
        ++st.challengeCount;
        if (st.challengeCount > kMaxChallengesPerWindow) {
            return false;
        }
    }
    return true;
}

void IdeCompanion::recordAuthFailure(const QString& peerKey, qint64 nowMs)
{
    PeerRateState& st = m_peerRates[peerKey];
    if (st.windowStartMs == 0) {
        st.windowStartMs = nowMs;
    }
    ++st.failedAuthCount;
    if (st.failedAuthCount >= kMaxFailedAttempts) {
        st.lockoutUntilMs = nowMs + kLockoutDurationMs;
        st.failedAuthCount = 0;
    }
}

void IdeCompanion::clearAuthFailures(const QString& peerKey)
{
    if (m_peerRates.contains(peerKey)) {
        m_peerRates[peerKey].failedAuthCount = 0;
    }
}

void IdeCompanion::handleNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        if (!socket) {
            continue;
        }
        if (m_activeSockets.size() >= LuarIdeUtils::kMaxConcurrentSockets) {
            sendJsonResponse(socket, 503, "Service Unavailable",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"too_many_connections\"}"));
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
            continue;
        }
        if (!LuarIdeUtils::isAllowedClientAddress(socket->peerAddress())) {
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"network_not_allowed\"}"));
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
            continue;
        }

        m_activeSockets.insert(socket);
        auto* buffer = new QByteArray();
        auto* timer = new QTimer(socket);
        timer->setSingleShot(true);

        connect(timer, &QTimer::timeout, socket, [socket]() {
            socket->abort();
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, timer]() {
            if (socket->property("handled").toBool()) {
                return;
            }
            buffer->append(socket->readAll());
            if (buffer->size() > LuarIdeUtils::kMaxHttpRequestBytes) {
                socket->setProperty("handled", true);
                timer->stop();
                sendJsonResponse(socket, 413, "Payload Too Large",
                                 QByteArrayLiteral("{\"ok\":false,\"error\":\"payload_too_large\"}"));
                return;
            }
            const int headerEnd = buffer->indexOf("\r\n\r\n");
            if (headerEnd < 0) {
                return;
            }
            int contentLength = 0;
            const QList<QByteArray> lines = buffer->left(headerEnd).split('\n');
            for (const QByteArray& line : lines) {
                const int colon = line.indexOf(':');
                if (colon > 0 && line.left(colon).trimmed().toLower() == "content-length") {
                    bool ok = false;
                    const int val = line.mid(colon + 1).trimmed().toInt(&ok);
                    if (!ok || val < 0 || val > LuarIdeUtils::kMaxHttpRequestBytes) {
                        socket->setProperty("handled", true);
                        timer->stop();
                        sendJsonResponse(socket, 400, "Bad Request",
                                         QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_content_length\"}"));
                        return;
                    }
                    contentLength = val;
                    break;
                }
            }
            if (buffer->size() < headerEnd + 4 + contentLength) {
                return;
            }
            socket->setProperty("handled", true);
            timer->stop();
            const QByteArray req = *buffer;
            processHttpRequest(socket, req);
        });
        connect(socket, &QTcpSocket::disconnected, this, [this, socket, buffer, timer]() {
            timer->stop();
            m_activeSockets.remove(socket);
            delete buffer;
            socket->deleteLater();
        });
        timer->start(kSocketTimeoutMs);
    }
}

void IdeCompanion::processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest)
{
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 nowSec = nowMs / 1000;
    pruneSecurityState(nowMs);

    const QString peerKey = normalizePeerKey(socket->peerAddress());
    if (m_peerRates.contains(peerKey) && nowMs < m_peerRates.value(peerKey).lockoutUntilMs) {
        sendJsonResponse(socket, 429, "Too Many Requests",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"locked_out\"}"));
        return;
    }

    LuarIdeUtils::ParsedHttpRequest req;
    if (!LuarIdeUtils::parseHttpRequest(rawRequest, req)) {
        sendJsonResponse(socket, 400, "Bad Request",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"malformed_request\"}"));
        return;
    }

    if (req.method != "GET" && req.method != "POST") {
        sendJsonResponse(socket, 405, "Method Not Allowed",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"method_not_allowed\"}"));
        return;
    }

    const bool isChallengeReq = (req.method == "GET" && req.path == "/challenge");
    if (!checkAndRecordRequestRate(peerKey, nowMs, isChallengeReq)) {
        sendJsonResponse(socket, 429, "Too Many Requests",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"rate_limited\"}"));
        return;
    }

    // 1. Protocol v2: Issue single-use random challenge
    if (isChallengeReq) {
        if (m_challenges.size() >= kMaxPendingChallenges) {
            m_challenges.erase(m_challenges.begin());
        }
        const QString challengeId = QString::fromLatin1(generateRandomHex(16));
        const QString nonce = QString::fromLatin1(generateRandomHex(16));
        PendingChallenge ch;
        ch.challengeId = challengeId;
        ch.nonce = nonce;
        ch.peerIp = peerKey;
        ch.expiresAtMs = nowMs + (static_cast<qint64>(m_challengeTtlSeconds) * 1000);
        m_challenges.insert(challengeId, ch);

        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("protocol"), LuarIdeUtils::kIdeProtocolVersion);
        root.insert(QStringLiteral("challengeId"), challengeId);
        root.insert(QStringLiteral("nonce"), nonce);
        root.insert(QStringLiteral("expiresIn"), m_challengeTtlSeconds);
        sendJsonResponse(socket, 200, "OK", QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    // 2. Protocol v2: Verify HMAC-SHA256 challenge-response and create expiring session
    if (req.method == "POST" && req.path == "/auth") {
        const QJsonDocument doc = QJsonDocument::fromJson(req.body);
        if (!doc.isObject()) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_json\"}"));
            return;
        }
        const QString challengeId = doc.object().value(QStringLiteral("challengeId")).toString().trimmed();
        const QByteArray proofHex = doc.object().value(QStringLiteral("proof")).toString().trimmed().toLower().toLatin1();
        if (!LuarIdeUtils::isValidHexToken(proofHex, 64, 64) || !m_challenges.contains(challengeId)) {
            recordAuthFailure(peerKey, nowMs);
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_challenge\"}"));
            return;
        }

        // Single-use: always consume the challenge immediately to prevent replay.
        const PendingChallenge ch = m_challenges.take(challengeId);
        if (nowMs >= ch.expiresAtMs || ch.peerIp != peerKey) {
            recordAuthFailure(peerKey, nowMs);
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"challenge_expired\"}"));
            return;
        }

        const QByteArray expectedProof = LuarIdeUtils::computeChallengeProofHex(m_pairingPin, ch.challengeId, ch.nonce);
        if (!LuarUtils::constantTimeEquals(proofHex, expectedProof)) {
            recordAuthFailure(peerKey, nowMs);
            const bool locked = nowMs < m_peerRates.value(peerKey).lockoutUntilMs;
            sendJsonResponse(socket, locked ? 429 : 403,
                             locked ? "Too Many Requests" : "Forbidden",
                             locked ? QByteArrayLiteral("{\"ok\":false,\"error\":\"locked_out\"}")
                                    : QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_pin\"}"));
            return;
        }

        clearAuthFailures(peerKey);
        if (m_sessions.size() >= LuarIdeUtils::kMaxActiveSessions) {
            QString oldestId;
            qint64 oldestTime = (std::numeric_limits<qint64>::max)();
            for (auto it = m_sessions.constBegin(); it != m_sessions.constEnd(); ++it) {
                if (it.value().createdAtMs < oldestTime) {
                    oldestTime = it.value().createdAtMs;
                    oldestId = it.key();
                }
            }
            if (!oldestId.isEmpty()) {
                m_sessions.remove(oldestId);
            }
        }

        AuthSession session;
        session.sessionId = QString::fromLatin1(generateRandomHex(16));
        session.sessionSecretHex = generateRandomHex(32);
        session.peerIp = peerKey;
        session.createdAtMs = nowMs;
        session.expiresAtMs = nowMs + (static_cast<qint64>(m_sessionTtlSeconds) * 1000);
        m_sessions.insert(session.sessionId, session);
        emit stateChanged();

        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("protocol"), LuarIdeUtils::kIdeProtocolVersion);
        root.insert(QStringLiteral("sessionId"), session.sessionId);
        root.insert(QStringLiteral("sessionSecret"), QString::fromLatin1(session.sessionSecretHex));
        root.insert(QStringLiteral("expiresIn"), m_sessionTtlSeconds);
        sendJsonResponse(socket, 200, "OK", QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    // 3. Authenticate protected routes (Protocol v2 HMAC session OR controlled legacy v1 PIN)
    bool authenticatedV1 = false;
    const bool hasV2Headers = req.headers.contains("x-luar-ide-session") ||
                              req.headers.value("x-luar-ide-protocol") == "2";
    if (hasV2Headers) {
        const QString sessionId = QString::fromLatin1(req.headers.value("x-luar-ide-session"));
        const QByteArray tsBytes = req.headers.value("x-luar-ide-timestamp");
        const QByteArray nonceBytes = req.headers.value("x-luar-ide-nonce").toLower();
        const QByteArray sigBytes = req.headers.value("x-luar-ide-signature").toLower();

        if (!m_sessions.contains(sessionId)) {
            sendJsonResponse(socket, 401, "Unauthorized",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"session_expired\"}"));
            return;
        }
        const AuthSession session = m_sessions.value(sessionId);
        if (nowMs >= session.expiresAtMs || session.peerIp != peerKey) {
            m_sessions.remove(sessionId);
            emit stateChanged();
            sendJsonResponse(socket, 401, "Unauthorized",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"session_expired\"}"));
            return;
        }
        bool tsOk = false;
        const qint64 reqSec = tsBytes.toLongLong(&tsOk);
        if (!tsOk || !LuarIdeUtils::isTimestampWithinWindow(reqSec, nowSec)) {
            sendJsonResponse(socket, 401, "Unauthorized",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"timestamp_out_of_range\"}"));
            return;
        }
        if (!LuarIdeUtils::isValidHexToken(nonceBytes, 16, 64)) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_nonce\"}"));
            return;
        }
        const QByteArray replayKey = sessionId.toLatin1() + ':' + nonceBytes;
        if (m_seenNonces.contains(replayKey)) {
            sendJsonResponse(socket, 401, "Unauthorized",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"replay_detected\"}"));
            return;
        }
        if (!LuarIdeUtils::isValidHexToken(sigBytes, 64, 64)) {
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_signature\"}"));
            return;
        }
        const QByteArray expectedSig = LuarIdeUtils::computeRequestSignatureHex(
            session.sessionSecretHex, req.method, req.path, tsBytes, nonceBytes, req.body);
        if (!LuarUtils::constantTimeEquals(sigBytes, expectedSig)) {
            recordAuthFailure(peerKey, nowMs);
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_signature\"}"));
            return;
        }
        if (m_seenNonces.size() >= kMaxSeenNonces) {
            pruneSecurityState(nowMs);
            if (m_seenNonces.size() >= kMaxSeenNonces) {
                m_seenNonces.erase(m_seenNonces.begin());
            }
        }
        m_seenNonces.insert(replayKey, nowMs + (static_cast<qint64>(LuarIdeUtils::kReplayWindowSeconds) * 1000));
        clearAuthFailures(peerKey);
    } else if (req.headers.contains("x-luar-ide-pin")) {
        if (!m_allowLegacyPinAuth) {
            sendJsonResponse(socket, 426, "Upgrade Required",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"protocol_upgrade_required\",\"minProtocol\":2}"));
            return;
        }
        const QByteArray pinHeader = req.headers.value("x-luar-ide-pin");
        if (!LuarUtils::constantTimeEquals(pinHeader, m_pairingPin.toUtf8())) {
            recordAuthFailure(peerKey, nowMs);
            const bool locked = nowMs < m_peerRates.value(peerKey).lockoutUntilMs;
            sendJsonResponse(socket, locked ? 429 : 403,
                             locked ? "Too Many Requests" : "Forbidden",
                             locked ? QByteArrayLiteral("{\"ok\":false,\"error\":\"locked_out\"}")
                                    : QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_pin\"}"));
            return;
        }
        clearAuthFailures(peerKey);
        authenticatedV1 = true;
    } else {
        sendJsonResponse(socket, 401, "Unauthorized",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"auth_required\",\"minProtocol\":2}"));
        return;
    }

    // 4. Route authenticated endpoints
    if (req.method == "GET" && req.path == "/status") {
        refreshAll();
        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("protocol"), authenticatedV1 ? 1 : LuarIdeUtils::kIdeProtocolVersion);
        if (authenticatedV1) {
            root.insert(QStringLiteral("upgradeRecommended"), true);
        }
        root.insert(QStringLiteral("ides"), QJsonArray::fromVariantList(m_detectedIdes));
        root.insert(QStringLiteral("windows"), QJsonArray::fromVariantList(m_openWindows));
        sendJsonResponse(socket, 200, "OK", QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    if (req.method == "POST" && req.path == "/focus") {
        const QJsonDocument doc = QJsonDocument::fromJson(req.body);
        if (!doc.isObject()) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_json\"}"));
            return;
        }
        const QString hwnd = doc.object().value(QStringLiteral("hwnd")).toString().trimmed();
        const FocusOutcome out = focusWindowWithOutcome(hwnd);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), out.ok);
        if (!out.ok) {
            root.insert(QStringLiteral("error"), out.errorCode);
        }
        const int code = out.ok ? 200 : (out.errorCode == QLatin1String("window_closed") ? 404 : 409);
        const QByteArray reason = out.ok ? QByteArrayLiteral("OK")
                                         : (code == 404 ? QByteArrayLiteral("Not Found")
                                                        : QByteArrayLiteral("Conflict"));
        sendJsonResponse(socket, code, reason, QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    if (req.method == "POST" && req.path == "/launch") {
        const QJsonDocument doc = QJsonDocument::fromJson(req.body);
        if (!doc.isObject()) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_json\"}"));
            return;
        }
        const QString ideId = doc.object().value(QStringLiteral("id")).toString().trimmed();
        if (!LuarIdeUtils::isKnownIdeId(ideId)) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_ide\"}"));
            return;
        }
        const LaunchOutcome out = launchIdeWithOutcome(ideId);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), out.ok);
        if (out.ok) {
            root.insert(QStringLiteral("action"), out.action);
            if (!out.hwnd.isEmpty()) {
                root.insert(QStringLiteral("hwnd"), out.hwnd);
            }
        } else {
            root.insert(QStringLiteral("error"), out.errorCode);
        }
        const int code = out.ok ? 200 : (out.errorCode == QLatin1String("ide_not_installed") ? 404 : 409);
        const QByteArray reason = out.ok ? QByteArrayLiteral("OK")
                                         : (code == 404 ? QByteArrayLiteral("Not Found")
                                                        : QByteArrayLiteral("Conflict"));
        sendJsonResponse(socket, code, reason, QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    sendJsonResponse(socket, 404, "Not Found", QByteArrayLiteral("{\"ok\":false,\"error\":\"not_found\"}"));
}

void IdeCompanion::sendJsonResponse(QTcpSocket* socket, int statusCode,
                                    const QByteArray& reason, const QByteArray& jsonBody)
{
    QByteArray response;
    response.append("HTTP/1.1 ");
    response.append(QByteArray::number(statusCode));
    response.append(' ');
    response.append(reason);
    response.append("\r\nContent-Type: application/json; charset=utf-8\r\n");
    response.append("X-Content-Type-Options: nosniff\r\n");
    response.append("Cache-Control: no-store\r\n");
    response.append("Content-Length: ");
    response.append(QByteArray::number(jsonBody.size()));
    response.append("\r\nConnection: close\r\n\r\n");
    response.append(jsonBody);
    socket->write(response);
    socket->disconnectFromHost();
}

void IdeCompanion::refreshAll()
{
    m_openWindows = scanOpenWindows();
    m_detectedIdes = scanInstalledIdes();
    emit dataChanged();
}

QVariantList IdeCompanion::scanInstalledIdes() const
{
    QSet<QString> runningIdeIds;
    for (const QVariant& w : m_openWindows) {
        const QString ideId = w.toMap().value(QStringLiteral("ideId")).toString();
        if (!ideId.isEmpty()) {
            runningIdeIds.insert(ideId);
        }
    }

    QVariantList found;
    const QList<LuarIdeUtils::IdeAdapterSpec> adapters = LuarIdeUtils::allIdeAdapters();
#ifdef Q_OS_WIN
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QString programFiles = qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"));
    const QString jetbrainsBase = programFiles + QStringLiteral("/JetBrains");
    const QString localPrograms = localAppData + QStringLiteral("/Programs");
    const QString toolboxScripts = localAppData + QStringLiteral("/JetBrains/Toolbox/scripts");
#endif

    for (const LuarIdeUtils::IdeAdapterSpec& spec : adapters) {
        const QString id = QString::fromLatin1(spec.id);
        QStringList candidates;
#ifdef Q_OS_WIN
        const QString winExe = QString::fromLatin1(spec.winExeName);
        if (id == QLatin1String("antigravity")) {
            candidates << (localPrograms + QStringLiteral("/Antigravity/Antigravity.exe"))
                       << (programFiles + QStringLiteral("/Antigravity/Antigravity.exe"));
        } else if (id == QLatin1String("vscode")) {
            candidates << (localPrograms + QStringLiteral("/Microsoft VS Code/Code.exe"))
                       << (programFiles + QStringLiteral("/Microsoft VS Code/Code.exe"));
        } else if (id == QLatin1String("vscode-insiders")) {
            candidates << (localPrograms + QStringLiteral("/Microsoft VS Code Insiders/Code - Insiders.exe"))
                       << (programFiles + QStringLiteral("/Microsoft VS Code Insiders/Code - Insiders.exe"));
        } else if (id == QLatin1String("cursor")) {
            candidates << (localPrograms + QStringLiteral("/cursor/Cursor.exe"))
                       << (programFiles + QStringLiteral("/Cursor/Cursor.exe"));
        } else if (id == QLatin1String("windsurf")) {
            candidates << (localPrograms + QStringLiteral("/Windsurf/Windsurf.exe"))
                       << (programFiles + QStringLiteral("/Windsurf/Windsurf.exe"));
        } else if (id == QLatin1String("visualstudio")) {
            for (const QString& year : { QStringLiteral("2022"), QStringLiteral("2019") }) {
                for (const QString& ed : { QStringLiteral("Community"), QStringLiteral("Professional"),
                                           QStringLiteral("Enterprise"), QStringLiteral("Preview") }) {
                    candidates.append(programFiles + QStringLiteral("/Microsoft Visual Studio/") + year +
                                      QLatin1Char('/') + ed + QStringLiteral("/Common7/IDE/devenv.exe"));
                }
            }
        } else if (id == QLatin1String("androidstudio")) {
            candidates << (programFiles + QStringLiteral("/Android/Android Studio/bin/studio64.exe"))
                       << (localPrograms + QStringLiteral("/Android Studio/bin/studio64.exe"));
        } else if (QLatin1String(spec.family) == QLatin1String("jetbrains")) {
            appendGlobbedFiles(candidates, jetbrainsBase, QStringLiteral("bin/") + winExe);
            appendGlobbedFiles(candidates, localPrograms, QStringLiteral("bin/") + winExe);
            const QString tbBase = winExe.left(winExe.indexOf(QLatin1String("64")));
            candidates.append(toolboxScripts + QLatin1Char('/') + tbBase + QStringLiteral(".cmd"));
        }
#endif
        QString resolved;
        for (const QString& path : candidates) {
            if (!path.isEmpty() && QFileInfo::exists(path) && QFileInfo(path).isFile()) {
                resolved = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
                break;
            }
        }
        if (resolved.isEmpty()) {
            const QString onPath = QStandardPaths::findExecutable(QString::fromLatin1(spec.unixExeName));
            if (!onPath.isEmpty()) {
                resolved = QDir::toNativeSeparators(onPath);
            }
        }
        if (!resolved.isEmpty()) {
            QVariantMap entry;
            entry.insert(QStringLiteral("id"), id);
            entry.insert(QStringLiteral("name"), QString::fromLatin1(spec.name));
            entry.insert(QStringLiteral("family"), QString::fromLatin1(spec.family));
            entry.insert(QStringLiteral("path"), resolved);
            entry.insert(QStringLiteral("running"), runningIdeIds.contains(id));
            found.append(entry);
        }
    }
    return found;
}

QVariantList IdeCompanion::scanOpenWindows() const
{
#ifdef Q_OS_WIN
    MonitorEnumState monState;
    EnumDisplayMonitors(nullptr, nullptr, enumMonitorsProc, reinterpret_cast<LPARAM>(&monState));

    WindowEnumState state;
    state.monitors = monState.monitors;
    state.foregroundHwnd = GetForegroundWindow();
    state.selfPid = GetCurrentProcessId();
    EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&state));

    std::sort(state.windows.begin(), state.windows.end(),
              [](const QVariant& a, const QVariant& b) {
                  const QVariantMap ma = a.toMap();
                  const QVariantMap mb = b.toMap();
                  const int ra = categoryRank(ma.value(QStringLiteral("category")).toString());
                  const int rb = categoryRank(mb.value(QStringLiteral("category")).toString());
                  if (ra != rb) {
                      return ra < rb;
                  }
                  const bool fa = ma.value(QStringLiteral("focused")).toBool();
                  const bool fb = mb.value(QStringLiteral("focused")).toBool();
                  if (fa != fb) {
                      return fa;
                  }
                  return QString::compare(ma.value(QStringLiteral("title")).toString(),
                                          mb.value(QStringLiteral("title")).toString(),
                                          Qt::CaseInsensitive) < 0;
              });
    return state.windows;
#else
    return QVariantList();
#endif
}

bool IdeCompanion::focusWindowByHandle(const QString& hwndDecimal)
{
    return focusWindowWithOutcome(hwndDecimal).ok;
}

IdeCompanion::FocusOutcome IdeCompanion::focusWindowWithOutcome(const QString& hwndDecimal)
{
    FocusOutcome out;
    if (hwndDecimal.isEmpty()) {
        out.errorCode = QStringLiteral("invalid_hwnd");
        return out;
    }
    bool ok = false;
    const quintptr rawVal = hwndDecimal.toULongLong(&ok);
    if (!ok || rawVal == 0) {
        out.errorCode = QStringLiteral("invalid_hwnd");
        return out;
    }

    // Re-enumerate live visible windows to never act on stale or fabricated HWNDs.
    m_openWindows = scanOpenWindows();
    bool verified = false;
    for (const QVariant& item : m_openWindows) {
        if (item.toMap().value(QStringLiteral("hwnd")).toString() == hwndDecimal) {
            verified = true;
            break;
        }
    }
    if (!verified) {
        out.errorCode = QStringLiteral("window_closed");
        return out;
    }

#ifdef Q_OS_WIN
    HWND target = reinterpret_cast<HWND>(rawVal);
    if (!IsWindow(target) || !IsWindowVisible(target)) {
        out.errorCode = QStringLiteral("window_closed");
        return out;
    }

    // Restore if minimized, while preserving multi-monitor / split-screen geometry otherwise.
    if (IsIconic(target)) {
        ShowWindow(target, SW_RESTORE);
    }

    bool targetLooksElevated = false;
    DWORD targetPid = 0;
    GetWindowThreadProcessId(target, &targetPid);
    if (targetPid != 0) {
        HANDLE targetProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, targetPid);
        if (targetProc != nullptr) {
            targetLooksElevated = isProcessElevated(targetProc) && !isProcessElevated(GetCurrentProcess());
            CloseHandle(targetProc);
        } else if (GetLastError() == ERROR_ACCESS_DENIED) {
            targetLooksElevated = true;
        }
    }

    AllowSetForegroundWindow(ASFW_ANY);
    HWND fg = GetForegroundWindow();
    const DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    const DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread != 0 && fgThread != curThread) {
        attached = AttachThreadInput(curThread, fgThread, TRUE) != FALSE;
    }
    BringWindowToTop(target);
    SetForegroundWindow(target);
    if (attached) {
        AttachThreadInput(curThread, fgThread, FALSE);
    }

    HWND nowFg = GetForegroundWindow();
    if (nowFg != target) {
        // Gentle topmost pulse fallback (still avoids resizing or moving across monitors).
        SetWindowPos(target, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetWindowPos(target, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
        SetForegroundWindow(target);
        nowFg = GetForegroundWindow();
    }

    if (nowFg == target || GetAncestor(nowFg, GA_ROOTOWNER) == target) {
        out.ok = true;
        return out;
    }
    out.ok = false;
    out.errorCode = targetLooksElevated
        ? QStringLiteral("elevated_window_requires_admin")
        : QStringLiteral("focus_blocked_by_os");
    return out;
#else
    out.errorCode = QStringLiteral("unsupported_platform");
    return out;
#endif
}

bool IdeCompanion::launchIdeById(const QString& ideId)
{
    return launchIdeWithOutcome(ideId).ok;
}

IdeCompanion::LaunchOutcome IdeCompanion::launchIdeWithOutcome(const QString& ideId)
{
    LaunchOutcome out;
    const QString lower = ideId.trimmed().toLower();
    if (!LuarIdeUtils::isKnownIdeId(lower)) {
        out.errorCode = QStringLiteral("invalid_ide");
        return out;
    }

    // Prefer focusing an already-running instance rather than spawning a duplicate window.
    m_openWindows = scanOpenWindows();
    for (const QVariant& item : m_openWindows) {
        const QVariantMap w = item.toMap();
        if (w.value(QStringLiteral("ideId")).toString() == lower) {
            const QString hwnd = w.value(QStringLiteral("hwnd")).toString();
            const FocusOutcome focus = focusWindowWithOutcome(hwnd);
            out.ok = focus.ok;
            out.action = QStringLiteral("focused_existing");
            out.hwnd = hwnd;
            out.errorCode = focus.errorCode;
            return out;
        }
    }

    m_detectedIdes = scanInstalledIdes();
    for (const QVariant& item : m_detectedIdes) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == lower) {
            const QString exePath = map.value(QStringLiteral("path")).toString();
            if (!exePath.isEmpty() && QFileInfo::exists(exePath)) {
                if (QProcess::startDetached(exePath, QStringList())) {
                    out.ok = true;
                    out.action = QStringLiteral("launched");
                } else {
                    out.errorCode = QStringLiteral("launch_failed");
                }
                return out;
            }
        }
    }
    out.errorCode = QStringLiteral("ide_not_installed");
    return out;
}
