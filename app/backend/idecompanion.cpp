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
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

namespace {

const QString kExpGroup = QStringLiteral("LuarPlayExperimental");
const QString kEnabledKey = QStringLiteral("ideCompanionEnabled");
const QString kPinKey = QStringLiteral("idePairingPin");
constexpr int kSocketTimeoutMs = 3000;
constexpr int kMaxFailedAttempts = 5;
constexpr qint64 kLockoutDurationMs = 60000;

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

#ifdef Q_OS_WIN
struct WindowEnumState
{
    QVariantList windows;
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

    QVariantMap entry;
    entry.insert(QStringLiteral("hwnd"), QString::number(reinterpret_cast<quintptr>(hwnd)));
    entry.insert(QStringLiteral("title"), cleanTitle);
    entry.insert(QStringLiteral("process"), processName);
    entry.insert(QStringLiteral("category"), LuarIdeUtils::classifyWindowCategory(processName, cleanTitle));
    state->windows.append(entry);
    return TRUE;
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
    settings.endGroup();

    if (m_enabled) {
        refreshAll();
        startServer();
    }
}

IdeCompanion::~IdeCompanion()
{
    stopServer();
}

QString IdeCompanion::generateSixDigitPin() const
{
    const quint32 value = QRandomGenerator::system()->bounded(1000000U);
    return QString::number(value).rightJustified(6, QLatin1Char('0'));
}

void IdeCompanion::loadOrCreatePin()
{
    QSettings settings;
    settings.beginGroup(kExpGroup);
    const QString stored = settings.value(kPinKey).toString().trimmed();
    if (LuarIdeUtils::isValidIdePin(stored)) {
        m_pairingPin = stored;
    } else {
        m_pairingPin = generateSixDigitPin();
        settings.setValue(kPinKey, m_pairingPin);
        settings.sync();
    }
    settings.endGroup();
}

void IdeCompanion::regeneratePin()
{
    m_pairingPin = generateSixDigitPin();
    m_failedAttempts = 0;
    m_lockoutUntilMs = 0;

    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.setValue(kPinKey, m_pairingPin);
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
    if (m_server != nullptr) {
        return;
    }
    m_server = new QTcpServer(this);
    connect(m_server, &QTcpServer::newConnection, this, &IdeCompanion::handleNewConnection);

    if (m_server->listen(QHostAddress::AnyIPv4, kIdeCompanionPort)) {
        m_listening = true;
        m_statusText = tr("Ativo na porta TCP %1 (aguarda PIN do app Android).")
                           .arg(kIdeCompanionPort);
    } else {
        m_listening = false;
        m_statusText = tr("Falha ao abrir porta TCP %1: %2")
                           .arg(kIdeCompanionPort)
                           .arg(m_server->errorString());
        m_server->deleteLater();
        m_server = nullptr;
    }
    emit stateChanged();
}

void IdeCompanion::stopServer()
{
    if (m_server != nullptr) {
        m_server->close();
        m_server->deleteLater();
        m_server = nullptr;
    }
    m_listening = false;
}

void IdeCompanion::handleNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        auto* buffer = new QByteArray();
        auto* timer = new QTimer(socket);
        timer->setSingleShot(true);

        connect(timer, &QTimer::timeout, socket, [socket]() {
            socket->abort();
        });
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer, timer]() {
            buffer->append(socket->readAll());
            if (buffer->size() > LuarIdeUtils::kMaxHttpRequestBytes) {
                timer->stop();
                sendJsonResponse(socket, 413, "Payload Too Large", QByteArrayLiteral("{\"ok\":false}"));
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
                    if (ok && val >= 0) {
                        contentLength = val;
                    }
                    break;
                }
            }
            if (buffer->size() < headerEnd + 4 + contentLength) {
                return;
            }
            timer->stop();
            const QByteArray req = *buffer;
            processHttpRequest(socket, req);
        });
        connect(socket, &QTcpSocket::disconnected, socket, [socket, buffer]() {
            delete buffer;
            socket->deleteLater();
        });
        timer->start(kSocketTimeoutMs);
    }
}

void IdeCompanion::processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest)
{
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs < m_lockoutUntilMs) {
        sendJsonResponse(socket, 429, "Too Many Requests",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"locked_out\"}"));
        return;
    }

    QByteArray method;
    QByteArray path;
    QByteArray pinHeader;
    QByteArray body;
    if (!LuarIdeUtils::parseHttpRequestLine(rawRequest, method, path, pinHeader, body)) {
        sendJsonResponse(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false}"));
        return;
    }

    if (!LuarUtils::constantTimeEquals(pinHeader, m_pairingPin.toUtf8())) {
        ++m_failedAttempts;
        if (m_failedAttempts >= kMaxFailedAttempts) {
            m_lockoutUntilMs = nowMs + kLockoutDurationMs;
            m_failedAttempts = 0;
        }
        sendJsonResponse(socket, 403, "Forbidden",
                         QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_pin\"}"));
        return;
    }
    m_failedAttempts = 0;

    if (method == "GET" && path == "/status") {
        refreshAll();
        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("ides"), QJsonArray::fromVariantList(m_detectedIdes));
        root.insert(QStringLiteral("windows"), QJsonArray::fromVariantList(m_openWindows));
        sendJsonResponse(socket, 200, "OK", QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    if (method == "POST" && path == "/focus") {
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        const QString hwnd = doc.isObject() ? doc.object().value(QStringLiteral("hwnd")).toString().trimmed() : QString();
        const bool ok = focusWindowByHandle(hwnd);
        sendJsonResponse(socket, ok ? 200 : 404, ok ? "OK" : "Not Found",
                         ok ? QByteArrayLiteral("{\"ok\":true}") : QByteArrayLiteral("{\"ok\":false}"));
        return;
    }

    if (method == "POST" && path == "/launch") {
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        const QString ideId = doc.isObject() ? doc.object().value(QStringLiteral("id")).toString().trimmed() : QString();
        if (!LuarIdeUtils::isKnownIdeId(ideId)) {
            sendJsonResponse(socket, 400, "Bad Request", QByteArrayLiteral("{\"ok\":false}"));
            return;
        }
        const bool ok = launchIdeById(ideId);
        sendJsonResponse(socket, ok ? 200 : 404, ok ? "OK" : "Not Found",
                         ok ? QByteArrayLiteral("{\"ok\":true}") : QByteArrayLiteral("{\"ok\":false}"));
        return;
    }

    sendJsonResponse(socket, 404, "Not Found", QByteArrayLiteral("{\"ok\":false}"));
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
    response.append("Content-Length: ");
    response.append(QByteArray::number(jsonBody.size()));
    response.append("\r\nConnection: close\r\n\r\n");
    response.append(jsonBody);
    socket->write(response);
    socket->disconnectFromHost();
}

void IdeCompanion::refreshAll()
{
    m_detectedIdes = scanInstalledIdes();
    m_openWindows = scanOpenWindows();
    emit dataChanged();
}

QVariantList IdeCompanion::scanInstalledIdes() const
{
    struct CandidateSpec
    {
        const char* id;
        const char* name;
        const char* exeName;
        QStringList knownPaths;
    };

    QList<CandidateSpec> specs;
#ifdef Q_OS_WIN
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    const QString programFiles = qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"));

    specs.append({ "antigravity", "Antigravity", "antigravity", {
        localAppData + QStringLiteral("/Programs/Antigravity/Antigravity.exe"),
        programFiles + QStringLiteral("/Antigravity/Antigravity.exe")
    }});
    specs.append({ "vscode", "Visual Studio Code", "code", {
        localAppData + QStringLiteral("/Programs/Microsoft VS Code/Code.exe"),
        programFiles + QStringLiteral("/Microsoft VS Code/Code.exe")
    }});
    specs.append({ "cursor", "Cursor", "cursor", {
        localAppData + QStringLiteral("/Programs/cursor/Cursor.exe"),
        programFiles + QStringLiteral("/Cursor/Cursor.exe")
    }});
    specs.append({ "windsurf", "Windsurf", "windsurf", {
        localAppData + QStringLiteral("/Programs/Windsurf/Windsurf.exe"),
        programFiles + QStringLiteral("/Windsurf/Windsurf.exe")
    }});
    QStringList vsPaths;
    for (const QString& ed : { QStringLiteral("Community"), QStringLiteral("Professional"), QStringLiteral("Enterprise") }) {
        vsPaths.append(programFiles + QStringLiteral("/Microsoft Visual Studio/2022/") + ed + QStringLiteral("/Common7/IDE/devenv.exe"));
    }
    specs.append({ "visualstudio", "Visual Studio", "devenv", vsPaths });
    specs.append({ "idea", "IntelliJ IDEA", "idea64", {} });
    specs.append({ "pycharm", "PyCharm", "pycharm64", {} });
    specs.append({ "webstorm", "WebStorm", "webstorm64", {} });
    specs.append({ "rider", "JetBrains Rider", "rider64", {} });
#else
    specs.append({ "antigravity", "Antigravity", "antigravity", {} });
    specs.append({ "vscode", "Visual Studio Code", "code", {} });
    specs.append({ "cursor", "Cursor", "cursor", {} });
    specs.append({ "windsurf", "Windsurf", "windsurf", {} });
    specs.append({ "idea", "IntelliJ IDEA", "idea", {} });
    specs.append({ "pycharm", "PyCharm", "pycharm", {} });
    specs.append({ "webstorm", "WebStorm", "webstorm", {} });
    specs.append({ "rider", "JetBrains Rider", "rider", {} });
#endif

    QVariantList found;
    for (const CandidateSpec& spec : specs) {
        QString resolved;
        for (const QString& path : spec.knownPaths) {
            if (!path.isEmpty() && QFileInfo::exists(path) && QFileInfo(path).isFile()) {
                resolved = QDir::toNativeSeparators(QFileInfo(path).absoluteFilePath());
                break;
            }
        }
        if (resolved.isEmpty()) {
            const QString onPath = QStandardPaths::findExecutable(QString::fromLatin1(spec.exeName));
            if (!onPath.isEmpty()) {
                resolved = QDir::toNativeSeparators(onPath);
            }
        }
        if (!resolved.isEmpty()) {
            QVariantMap entry;
            entry.insert(QStringLiteral("id"), QString::fromLatin1(spec.id));
            entry.insert(QStringLiteral("name"), QString::fromLatin1(spec.name));
            entry.insert(QStringLiteral("path"), resolved);
            found.append(entry);
        }
    }
    return found;
}

QVariantList IdeCompanion::scanOpenWindows() const
{
#ifdef Q_OS_WIN
    WindowEnumState state;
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
    if (hwndDecimal.isEmpty()) {
        return false;
    }
    bool ok = false;
    const quintptr rawVal = hwndDecimal.toULongLong(&ok);
    if (!ok || rawVal == 0) {
        return false;
    }

    // Always verify the requested handle against freshly enumerated top-level visible windows.
    m_openWindows = scanOpenWindows();
    bool verified = false;
    for (const QVariant& item : m_openWindows) {
        if (item.toMap().value(QStringLiteral("hwnd")).toString() == hwndDecimal) {
            verified = true;
            break;
        }
    }
    if (!verified) {
        return false;
    }

#ifdef Q_OS_WIN
    HWND target = reinterpret_cast<HWND>(rawVal);
    if (!IsWindow(target) || !IsWindowVisible(target)) {
        return false;
    }
    if (IsIconic(target)) {
        ShowWindow(target, SW_RESTORE);
    }
    ShowWindow(target, SW_MAXIMIZE);

    HWND fg = GetForegroundWindow();
    const DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    const DWORD curThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread != 0 && fgThread != curThread) {
        attached = AttachThreadInput(curThread, fgThread, TRUE) != FALSE;
    }
    BringWindowToTop(target);
    const bool focused = SetForegroundWindow(target) != FALSE;
    if (attached) {
        AttachThreadInput(curThread, fgThread, FALSE);
    }
    return focused || GetForegroundWindow() == target;
#else
    return false;
#endif
}

bool IdeCompanion::launchIdeById(const QString& ideId)
{
    const QString lower = ideId.trimmed().toLower();
    if (!LuarIdeUtils::isKnownIdeId(lower)) {
        return false;
    }
    m_detectedIdes = scanInstalledIdes();
    for (const QVariant& item : m_detectedIdes) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == lower) {
            const QString exePath = map.value(QStringLiteral("path")).toString();
            if (!exePath.isEmpty() && QFileInfo::exists(exePath)) {
                return QProcess::startDetached(exePath, QStringList());
            }
        }
    }
    return false;
}
