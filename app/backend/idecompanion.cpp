#include "idecompanion.h"
#include "luarideutils.h"
#include "luarutils.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRandomGenerator>
#include <QSet>
#include <QSettings>
#include <QSharedPointer>
#include <QSslConfiguration>
#include <QSslSocket>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

#include <algorithm>
#include <cstring>
#include <limits>

#include <openssl/asn1.h>
#include <openssl/bio.h>
#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/opensslv.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509v3.h>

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
const QString kPinSaltKey = QStringLiteral("idePairingSalt");
const QString kTlsCertPemKey = QStringLiteral("ideTlsCertPem");
const QString kTlsKeyDpapiKey = QStringLiteral("ideTlsKeyDpapi");
const QString kNetworkScopeKey = QStringLiteral("ideNetworkScope");
const QString kAllowLegacyKey = QStringLiteral("ideAllowLegacyPinAuth");
const QString kCustomIdePathsGroup = QStringLiteral("ideCustomPaths");

const QString kScopeLanTailscale = QStringLiteral("lan_tailscale");
const QString kScopeLoopbackOnly = QStringLiteral("loopback_only");

constexpr int kSocketTimeoutMs = 3000;
constexpr int kCloseAbortTimeoutMs = 1500;
constexpr int kMaxFailedAttempts = 5;
constexpr qint64 kRateWindowMs = 60000;
constexpr int kMaxRequestsPerWindow = 45;
constexpr int kMaxChallengesPerWindow = 12;
constexpr int kMaxPendingChallenges = 32;
constexpr int kMaxSeenNonces = 512;

qint64 lockoutDurationForStageMs(int stage)
{
    if (stage <= 1) {
        return 60000;
    }
    if (stage == 2) {
        return 180000;
    }
    return 600000;
}

class IdeTlsServer final : public QTcpServer
{
public:
    IdeTlsServer(const QSslCertificate& cert, const QSslKey& key, QObject* parent = nullptr)
        : QTcpServer(parent)
        , m_cert(cert)
        , m_key(key)
    {
    }

protected:
    void incomingConnection(qintptr socketDescriptor) override
    {
        // Fail closed: never accept or enqueue a plaintext TCP socket.
        if (!QSslSocket::supportsSsl() || m_cert.isNull() || m_key.isNull()) {
            auto* dropSocket = new QTcpSocket(this);
            if (dropSocket->setSocketDescriptor(socketDescriptor)) {
                dropSocket->abort();
            }
            dropSocket->deleteLater();
            return;
        }

        auto* sslSocket = new QSslSocket(this);
        if (!sslSocket->setSocketDescriptor(socketDescriptor)) {
            sslSocket->deleteLater();
            return;
        }

        QSslConfiguration config = QSslConfiguration::defaultConfiguration();
        config.setProtocol(QSsl::TlsV1_2OrLater);
        config.setLocalCertificate(m_cert);
        config.setPrivateKey(m_key);
        config.setPeerVerifyMode(QSslSocket::VerifyNone);
        sslSocket->setSslConfiguration(config);

        connect(sslSocket, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
                sslSocket, [sslSocket](const QList<QSslError>&) {
            sslSocket->abort();
        });
        sslSocket->startServerEncryption();
        addPendingConnection(sslSocket);
    }

private:
    QSslCertificate m_cert;
    QSslKey m_key;
};

#ifdef Q_OS_WIN
bool dpapiProtect(const QByteArray& plain, const wchar_t* description, QByteArray& outBase64)
{
    outBase64.clear();
    if (plain.isEmpty()) {
        return false;
    }
    QByteArray copy = plain;
    DATA_BLOB inBlob;
    inBlob.cbData = static_cast<DWORD>(copy.size());
    inBlob.pbData = reinterpret_cast<BYTE*>(copy.data());
    DATA_BLOB outBlob;
    outBlob.cbData = 0;
    outBlob.pbData = nullptr;

    const bool ok = CryptProtectData(&inBlob, description, nullptr, nullptr, nullptr,
                                     CRYPTPROTECT_UI_FORBIDDEN, &outBlob) != FALSE;
    OPENSSL_cleanse(copy.data(), static_cast<size_t>(copy.size()));
    if (!ok || !outBlob.pbData || outBlob.cbData == 0) {
        return false;
    }
    outBase64 = QByteArray(reinterpret_cast<const char*>(outBlob.pbData),
                           static_cast<int>(outBlob.cbData)).toBase64();
    OPENSSL_cleanse(outBlob.pbData, static_cast<size_t>(outBlob.cbData));
    LocalFree(outBlob.pbData);
    return true;
}

bool dpapiUnprotect(const QByteArray& base64Cipher, QByteArray& outPlain)
{
    outPlain.clear();
    if (base64Cipher.isEmpty()) {
        return false;
    }
    QByteArray cipher = QByteArray::fromBase64(base64Cipher);
    if (cipher.isEmpty()) {
        return false;
    }
    DATA_BLOB inBlob;
    inBlob.cbData = static_cast<DWORD>(cipher.size());
    inBlob.pbData = reinterpret_cast<BYTE*>(cipher.data());
    DATA_BLOB outBlob;
    outBlob.cbData = 0;
    outBlob.pbData = nullptr;

    const bool ok = CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr,
                                       CRYPTPROTECT_UI_FORBIDDEN, &outBlob) != FALSE;
    if (!ok || !outBlob.pbData || outBlob.cbData == 0) {
        return false;
    }
    outPlain = QByteArray(reinterpret_cast<const char*>(outBlob.pbData),
                          static_cast<int>(outBlob.cbData));
    OPENSSL_cleanse(outBlob.pbData, static_cast<size_t>(outBlob.cbData));
    LocalFree(outBlob.pbData);
    return true;
}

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
    HMONITOR primaryMonitor = nullptr;
};

BOOL CALLBACK enumMonitorsProc(HMONITOR hMonitor, HDC, LPRECT, LPARAM lParam)
{
    auto* state = reinterpret_cast<MonitorEnumState*>(lParam);
    if (state) {
        state->monitors.append(hMonitor);
        MONITORINFO mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hMonitor, &mi) && (mi.dwFlags & MONITORINFOF_PRIMARY) != 0) {
            state->primaryMonitor = hMonitor;
        }
    }
    return TRUE;
}

UINT queryWindowDpi(HWND hwnd)
{
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static GetDpiForWindowFn s_fn = []() -> GetDpiForWindowFn {
        HMODULE mod = GetModuleHandleW(L"user32.dll");
        if (!mod) {
            return nullptr;
        }
        FARPROC raw = GetProcAddress(mod, "GetDpiForWindow");
        GetDpiForWindowFn fn = nullptr;
        if (raw) {
            std::memcpy(&fn, &raw, sizeof(fn));
        }
        return fn;
    }();
    if (s_fn) {
        const UINT dpi = s_fn(hwnd);
        if (dpi >= 48 && dpi <= 960) {
            return dpi;
        }
    }
    return 96U;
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
    HMONITOR primaryMonitor = nullptr;
    HWND foregroundHwnd = nullptr;
    DWORD selfPid = 0;
    bool selfElevated = false;
};

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam)
{
    auto* state = reinterpret_cast<WindowEnumState*>(lParam);
    if (!state || !IsWindowVisible(hwnd)) {
        return TRUE;
    }
    // Skip owned dialogs and splash screens (not real top-level app windows).
    if (GetWindow(hwnd, GW_OWNER) != nullptr) {
        return TRUE;
    }
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }
    if (isWindowDwmCloaked(hwnd)) {
        return TRUE;
    }

    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    // Exclude Luar Play itself from the remote window switcher.
    if (pid != 0 && pid == state->selfPid) {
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

    QString processName;
    bool elevated = false;
    if (pid != 0) {
        HANDLE procHandle = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
        if (procHandle != nullptr) {
            wchar_t pathBuf[MAX_PATH] = { 0 };
            DWORD pathLen = MAX_PATH;
            if (QueryFullProcessImageNameW(procHandle, 0, pathBuf, &pathLen) && pathLen > 0) {
                processName = QFileInfo(QString::fromWCharArray(pathBuf, static_cast<int>(pathLen))).fileName();
            }
            elevated = isProcessElevated(procHandle) && !state->selfElevated;
            CloseHandle(procHandle);
        } else if (GetLastError() == ERROR_ACCESS_DENIED) {
            elevated = true;
        }
    }

    int monitorIndex = 1;
    HMONITOR hMon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    const int foundMon = state->monitors.indexOf(hMon);
    if (foundMon >= 0) {
        monitorIndex = foundMon + 1;
    }
    const bool primaryMonitor = (hMon != nullptr && hMon == state->primaryMonitor);

    RECT rect;
    ZeroMemory(&rect, sizeof(rect));
    int width = 0;
    int height = 0;
    if (GetWindowRect(hwnd, &rect)) {
        width = qMax(0, static_cast<int>(rect.right - rect.left));
        height = qMax(0, static_cast<int>(rect.bottom - rect.top));
    }

    const UINT dpi = queryWindowDpi(hwnd);
    const int scalePercent = static_cast<int>((dpi * 100U + 48U) / 96U);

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
    entry.insert(QStringLiteral("primaryMonitor"), primaryMonitor);
    entry.insert(QStringLiteral("width"), width);
    entry.insert(QStringLiteral("height"), height);
    entry.insert(QStringLiteral("dpi"), static_cast<int>(dpi));
    entry.insert(QStringLiteral("scalePercent"), scalePercent);
    entry.insert(QStringLiteral("elevated"), elevated);
    state->windows.append(entry);
    return TRUE;
}

void findExeRecursiveBounded(QStringList& out, const QString& baseDir,
                             const QString& targetFileNameLower, int maxDepth, int currentDepth = 0)
{
    if (baseDir.isEmpty() || currentDepth > maxDepth) {
        return;
    }
    QDir dir(baseDir);
    if (!dir.exists()) {
        return;
    }
    const QFileInfoList files = dir.entryInfoList(QDir::Files | QDir::Readable);
    for (const QFileInfo& fi : files) {
        if (fi.fileName().compare(targetFileNameLower, Qt::CaseInsensitive) == 0) {
            out.append(fi.absoluteFilePath());
        }
    }
    if (currentDepth == maxDepth) {
        return;
    }
    const QStringList subdirs = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& sub : subdirs) {
        findExeRecursiveBounded(out, dir.filePath(sub), targetFileNameLower, maxDepth, currentDepth + 1);
    }
}

void queryVsWhereInstalls(QStringList& outExePaths, QHash<QString, QString>& outVersions)
{
    const QString pf86 = qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"));
    const QString vsWherePath = pf86 + QStringLiteral("/Microsoft Visual Studio/Installer/vswhere.exe");
    if (!QFileInfo::exists(vsWherePath)) {
        return;
    }
    QProcess proc;
    proc.start(vsWherePath, QStringList()
                                << QStringLiteral("-all")
                                << QStringLiteral("-products") << QStringLiteral("*")
                                << QStringLiteral("-format") << QStringLiteral("json"));
    if (!proc.waitForFinished(1500) || proc.exitStatus() != QProcess::NormalExit || proc.exitCode() != 0) {
        return;
    }
    const QJsonDocument doc = QJsonDocument::fromJson(proc.readAllStandardOutput());
    if (!doc.isArray()) {
        return;
    }
    const QJsonArray arr = doc.array();
    for (const QJsonValue& val : arr) {
        if (!val.isObject()) {
            continue;
        }
        const QJsonObject obj = val.toObject();
        const QString productPath = QDir::cleanPath(obj.value(QStringLiteral("productPath")).toString());
        const QString version = obj.value(QStringLiteral("installationVersion")).toString().trimmed();
        if (!productPath.isEmpty() && QFileInfo::exists(productPath) && QFileInfo(productPath).isFile()) {
            const QString nativePath = QDir::toNativeSeparators(QFileInfo(productPath).absoluteFilePath());
            outExePaths.append(nativePath);
            if (!version.isEmpty()) {
                outVersions.insert(nativePath.toLower(), version);
            }
        }
    }
}
#endif

QString detectIdeVersionFromPath(const QString& exePath)
{
    if (exePath.isEmpty()) {
        return QString();
    }
    const QFileInfo fi(exePath);
    const QDir exeDir = fi.dir();

    // JetBrains / Android Studio: <install>/bin/<ide>64.exe -> <install>/product-info.json
    const QString jbProductInfo = QDir(exeDir.filePath(QStringLiteral(".."))).filePath(QStringLiteral("product-info.json"));
    if (QFileInfo::exists(jbProductInfo)) {
        QFile f(jbProductInfo);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QString ver = doc.object().value(QStringLiteral("version")).toString().trimmed();
                if (!ver.isEmpty()) {
                    return ver;
                }
            }
        }
    }

    // Electron IDEs (VS Code, Insiders, Cursor, Windsurf, Antigravity): resources/app/package.json
    const QString electronPkg = exeDir.filePath(QStringLiteral("resources/app/package.json"));
    if (QFileInfo::exists(electronPkg)) {
        QFile f(electronPkg);
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
            if (doc.isObject()) {
                const QString ver = doc.object().value(QStringLiteral("version")).toString().trimmed();
                if (!ver.isEmpty()) {
                    return ver;
                }
            }
        }
    }
    return QString();
}

class DefaultIdeSystemBackend final : public IdeCompanion::IdeSystemBackend
{
public:
    QVariantList scanInstalledIdes(const QSet<QString>& runningIdeIds,
                                   const QHash<QString, QString>& customPaths) const override
    {
        QVariantList found;
        const QList<LuarIdeUtils::IdeAdapterSpec> adapters = LuarIdeUtils::allIdeAdapters();
#ifdef Q_OS_WIN
        const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
        const QString programFiles = qEnvironmentVariable("ProgramFiles", QStringLiteral("C:/Program Files"));
        const QString programFilesX86 = qEnvironmentVariable("ProgramFiles(x86)", QStringLiteral("C:/Program Files (x86)"));
        const QString jetbrainsBase = programFiles + QStringLiteral("/JetBrains");
        const QString localPrograms = localAppData + QStringLiteral("/Programs");
        const QString toolboxApps = localAppData + QStringLiteral("/JetBrains/Toolbox/apps");
        const QString toolboxScripts = localAppData + QStringLiteral("/JetBrains/Toolbox/scripts");

        QStringList vsWherePaths;
        QHash<QString, QString> vsVersions;
        queryVsWhereInstalls(vsWherePaths, vsVersions);
#endif

        for (const LuarIdeUtils::IdeAdapterSpec& spec : adapters) {
            const QString id = QString::fromLatin1(spec.id);
            QStringList candidates;
            QStringList fallbackCmds;

            // User-configured custom installation path always takes priority.
            if (customPaths.contains(id)) {
                candidates.append(customPaths.value(id));
            }

#ifdef Q_OS_WIN
            const QString winExe = QString::fromLatin1(spec.winExeName);
            const QString family = QString::fromLatin1(spec.family);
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
                candidates.append(vsWherePaths);
                for (const QString& root : { programFiles, programFilesX86 }) {
                    for (const QString& year : { QStringLiteral("2022"), QStringLiteral("2019") }) {
                        for (const QString& ed : { QStringLiteral("Community"), QStringLiteral("Professional"),
                                                   QStringLiteral("Enterprise"), QStringLiteral("Preview") }) {
                            candidates.append(root + QStringLiteral("/Microsoft Visual Studio/") + year +
                                              QLatin1Char('/') + ed + QStringLiteral("/Common7/IDE/devenv.exe"));
                        }
                    }
                }
            } else if (family == QLatin1String("jetbrains")) {
                if (id == QLatin1String("androidstudio")) {
                    candidates << (programFiles + QStringLiteral("/Android/Android Studio/bin/studio64.exe"))
                               << (localPrograms + QStringLiteral("/Android Studio/bin/studio64.exe"));
                }
                // Prefer real .exe executables over Toolbox .cmd wrappers (bounded depth 4 for Toolbox v1/v2).
                findExeRecursiveBounded(candidates, jetbrainsBase, winExe.toLower(), 2);
                findExeRecursiveBounded(candidates, localPrograms, winExe.toLower(), 2);
                findExeRecursiveBounded(candidates, toolboxApps, winExe.toLower(), 4);
                const QString tbBase = winExe.left(winExe.indexOf(QLatin1String("64")));
                if (!tbBase.isEmpty()) {
                    fallbackCmds.append(toolboxScripts + QLatin1Char('/') + tbBase + QStringLiteral(".cmd"));
                }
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
#ifdef Q_OS_WIN
                const QString onPathWin = QStandardPaths::findExecutable(QString::fromLatin1(spec.winExeName));
                if (!onPathWin.isEmpty()) {
                    resolved = QDir::toNativeSeparators(onPathWin);
                }
#endif
                if (resolved.isEmpty()) {
                    const QString onPath = QStandardPaths::findExecutable(QString::fromLatin1(spec.unixExeName));
                    if (!onPath.isEmpty()) {
                        resolved = QDir::toNativeSeparators(onPath);
                    }
                }
            }
            if (resolved.isEmpty()) {
                for (const QString& cmdPath : fallbackCmds) {
                    if (!cmdPath.isEmpty() && QFileInfo::exists(cmdPath) && QFileInfo(cmdPath).isFile()) {
                        resolved = QDir::toNativeSeparators(QFileInfo(cmdPath).absoluteFilePath());
                        break;
                    }
                }
            }

            if (!resolved.isEmpty()) {
                QString version = detectIdeVersionFromPath(resolved);
#ifdef Q_OS_WIN
                if (version.isEmpty() && id == QLatin1String("visualstudio")) {
                    version = vsVersions.value(resolved.toLower());
                }
#endif
                QVariantMap entry;
                entry.insert(QStringLiteral("id"), id);
                entry.insert(QStringLiteral("name"), QString::fromLatin1(spec.name));
                entry.insert(QStringLiteral("family"), QString::fromLatin1(spec.family));
                entry.insert(QStringLiteral("path"), resolved);
                entry.insert(QStringLiteral("version"), version);
                entry.insert(QStringLiteral("running"), runningIdeIds.contains(id));
                found.append(entry);
            }
        }
        return found;
    }

    QVariantList scanOpenWindows() const override
    {
#ifdef Q_OS_WIN
        MonitorEnumState monState;
        EnumDisplayMonitors(nullptr, nullptr, enumMonitorsProc, reinterpret_cast<LPARAM>(&monState));

        WindowEnumState state;
        state.monitors = monState.monitors;
        state.primaryMonitor = monState.primaryMonitor;
        state.foregroundHwnd = GetForegroundWindow();
        state.selfPid = GetCurrentProcessId();
        state.selfElevated = isProcessElevated(GetCurrentProcess());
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

    IdeCompanion::FocusOutcome focusWindow(const QString& hwndDecimal,
                                           const QVariantList& currentWindows) override
    {
        IdeCompanion::FocusOutcome out;
        bool ok = false;
        const quintptr rawVal = hwndDecimal.toULongLong(&ok);
        if (!ok || rawVal == 0) {
            out.errorCode = QStringLiteral("invalid_hwnd");
            return out;
        }
        bool verified = false;
        qulonglong expectedPid = 0;
        for (const QVariant& item : currentWindows) {
            const QVariantMap m = item.toMap();
            if (m.value(QStringLiteral("hwnd")).toString() == hwndDecimal) {
                verified = true;
                expectedPid = m.value(QStringLiteral("pid")).toULongLong();
                break;
            }
        }
        if (!verified) {
            out.errorCode = QStringLiteral("window_closed");
            return out;
        }
#ifndef Q_OS_WIN
        Q_UNUSED(expectedPid);
#endif

#ifdef Q_OS_WIN
        HWND target = reinterpret_cast<HWND>(rawVal);
        if (!IsWindow(target) || !IsWindowVisible(target)) {
            out.errorCode = QStringLiteral("window_closed");
            return out;
        }
        DWORD targetPid = 0;
        GetWindowThreadProcessId(target, &targetPid);
        if (expectedPid != 0 && targetPid != static_cast<DWORD>(expectedPid)) {
            // Guard against HWND recycling between /status and /focus.
            out.errorCode = QStringLiteral("window_closed");
            return out;
        }

        // Preserve maximized state when restoring a minimized window.
        if (IsIconic(target)) {
            WINDOWPLACEMENT wp;
            ZeroMemory(&wp, sizeof(wp));
            wp.length = sizeof(wp);
            if (GetWindowPlacement(target, &wp) && (wp.flags & WPF_RESTORETOMAXIMIZED) != 0) {
                ShowWindow(target, SW_SHOWMAXIMIZED);
            } else {
                ShowWindow(target, SW_RESTORE);
            }
        }

        bool targetLooksElevated = false;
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

        auto isTargetForeground = [target]() -> bool {
            HWND nowFg = GetForegroundWindow();
            return nowFg == target || GetAncestor(nowFg, GA_ROOTOWNER) == target;
        };

        // Brief confirmation polling for Electron / JetBrains windows that switch asynchronously.
        for (int i = 0; i < 4 && !isTargetForeground(); ++i) {
            QThread::msleep(30);
        }

        if (!isTargetForeground()) {
            // Gentle topmost pulse fallback (avoids resizing or moving across monitors).
            SetWindowPos(target, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetWindowPos(target, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
            SetForegroundWindow(target);
            for (int i = 0; i < 2 && !isTargetForeground(); ++i) {
                QThread::msleep(30);
            }
        }

        if (isTargetForeground()) {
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

    bool launchExecutable(const QString& exePath, const QStringList& args) override
    {
        return QProcess::startDetached(exePath, args);
    }
};

QByteArray bioToByteArray(BIO* bio)
{
    char* data = nullptr;
    const long len = BIO_get_mem_data(bio, &data);
    if (!data || len <= 0) {
        return QByteArray();
    }
    return QByteArray(data, static_cast<int>(len));
}

} // namespace

IdeCompanion::IdeCompanion(QObject* parent)
    : QObject(parent)
    , m_networkScope(kScopeLanTailscale)
    , m_statusText(tr("Desativado (experimental)."))
    , m_defaultBackend(new DefaultIdeSystemBackend())
{
    loadCustomIdePaths();
    loadOrCreatePin();
    loadOrCreateTlsIdentity(false);

    QSettings settings;
    settings.beginGroup(kExpGroup);
    m_enabled = settings.value(kEnabledKey, false).toBool();
    m_allowLegacyPinAuth = settings.value(kAllowLegacyKey, false).toBool();
    const QString savedScope = settings.value(kNetworkScopeKey, kScopeLanTailscale).toString();
    m_networkScope = (savedScope == kScopeLoopbackOnly) ? kScopeLoopbackOnly : kScopeLanTailscale;
    settings.endGroup();

    if (m_enabled) {
        refreshAll();
        startServer();
    }
}

IdeCompanion::~IdeCompanion()
{
    stopServer();
    cleanseQString(m_pairingPin);
    clearTlsIdentitySecrets();
    delete m_defaultBackend;
    m_defaultBackend = nullptr;
}

void IdeCompanion::cleanseQString(QString& value)
{
    if (!value.isEmpty()) {
        OPENSSL_cleanse(value.data(), static_cast<size_t>(value.size()) * sizeof(QChar));
        value.clear();
    }
}

void IdeCompanion::clearTlsIdentitySecrets()
{
    if (!m_tlsKeyPem.isEmpty()) {
        OPENSSL_cleanse(m_tlsKeyPem.data(), static_cast<size_t>(m_tlsKeyPem.size()));
        m_tlsKeyPem.clear();
    }
    m_tlsKey.clear();
}

void IdeCompanion::cleanseSessionsAndChallenges()
{
    for (auto it = m_sessions.begin(); it != m_sessions.end(); ++it) {
        QByteArray& sec = it.value().sessionSecretHex;
        if (!sec.isEmpty()) {
            OPENSSL_cleanse(sec.data(), static_cast<size_t>(sec.size()));
        }
    }
    m_sessions.clear();
    m_challenges.clear();
    m_seenNonces.clear();
}

quint16 IdeCompanion::serverPort() const
{
    return m_server ? m_server->serverPort() : 0;
}

QString IdeCompanion::certFingerprintShort() const
{
    return LuarIdeUtils::formatFingerprintShort(m_certFingerprint);
}

void IdeCompanion::setOverrideSessionTtlSeconds(int seconds)
{
    m_sessionTtlSeconds = qBound(1, seconds, 86400);
}

void IdeCompanion::setOverrideChallengeTtlSeconds(int seconds)
{
    m_challengeTtlSeconds = qBound(1, seconds, 300);
}

void IdeCompanion::setOverridePbkdf2IterationsForTest(int iterations)
{
    m_pbkdf2Iterations = qBound(1000, iterations, 500000);
}

void IdeCompanion::setPairingPinForTest(const QString& pin)
{
    if (LuarIdeUtils::isValidIdePin(pin)) {
        cleanseQString(m_pairingPin);
        m_pairingPin = pin;
        if (m_pinSaltHex.isEmpty()) {
            m_pinSaltHex = generateRandomHex(16);
        }
        revokeAllSessions();
    }
}

void IdeCompanion::setForceTlsIdentityFailureForTest(bool fail)
{
    m_forceTlsIdentityFailureForTest = fail;
}

void IdeCompanion::setSystemBackendForTest(IdeSystemBackend* backend)
{
    m_testBackend = backend;
}

void IdeCompanion::setAllowLoopbackOnlyForTest(bool loopbackOnly)
{
    m_loopbackOnlyOverride = loopbackOnly;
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
    const QByteArray hex = raw.toHex();
    OPENSSL_cleanse(raw.data(), static_cast<size_t>(raw.size()));
    return hex;
}

bool IdeCompanion::persistPin(const QString& pin, const QByteArray& saltHex)
{
    QSettings settings;
    settings.beginGroup(kExpGroup);
    // Always remove any legacy plaintext PIN key — never write plaintext PINs to disk.
    settings.remove(kPinLegacyKey);

    bool secured = false;
#ifdef Q_OS_WIN
    QByteArray encoded;
    if (dpapiProtect(pin.toUtf8(), L"LuarPlay IDE Companion PIN", encoded)) {
        settings.setValue(kPinDpapiKey, encoded);
        settings.setValue(kPinSaltKey, saltHex);
        secured = true;
    } else {
        settings.remove(kPinDpapiKey);
    }
#else
    Q_UNUSED(pin);
    Q_UNUSED(saltHex);
    settings.remove(kPinDpapiKey);
#endif
    settings.endGroup();
    settings.sync();
    m_pinStoredSecurely = secured;
    return secured;
}

void IdeCompanion::loadOrCreatePin()
{
    QSettings settings;
    settings.beginGroup(kExpGroup);
    QString loaded;
    QByteArray loadedSalt = settings.value(kPinSaltKey).toByteArray().trimmed().toLower();
    bool secured = false;

#ifdef Q_OS_WIN
    const QByteArray encoded = settings.value(kPinDpapiKey).toByteArray();
    if (!encoded.isEmpty()) {
        QByteArray plain;
        if (dpapiUnprotect(encoded, plain)) {
            loaded = QString::fromUtf8(plain).trimmed();
            OPENSSL_cleanse(plain.data(), static_cast<size_t>(plain.size()));
            if (LuarIdeUtils::isValidIdePin(loaded)) {
                secured = true;
            }
        }
    }
    // Migrate and permanently remove any legacy plaintext PIN.
    if (!LuarIdeUtils::isValidIdePin(loaded) && settings.contains(kPinLegacyKey)) {
        const QString legacyPlain = settings.value(kPinLegacyKey).toString().trimmed();
        settings.remove(kPinLegacyKey);
        if (LuarIdeUtils::isValidIdePin(legacyPlain)) {
            loaded = legacyPlain;
        }
    } else if (settings.contains(kPinLegacyKey)) {
        settings.remove(kPinLegacyKey);
    }
#else
    // Never keep plaintext PIN on disk on non-Windows platforms.
    if (settings.contains(kPinLegacyKey)) {
        settings.remove(kPinLegacyKey);
    }
#endif
    settings.endGroup();
    settings.sync();

    if (!LuarIdeUtils::isValidHexToken(loadedSalt, 32, 64)) {
        loadedSalt = generateRandomHex(16);
    }

    if (LuarIdeUtils::isValidIdePin(loaded)) {
        m_pairingPin = loaded;
        m_pinSaltHex = loadedSalt;
        if (!secured) {
            persistPin(m_pairingPin, m_pinSaltHex);
        } else {
            m_pinStoredSecurely = true;
        }
    } else {
        m_pairingPin = generateSixDigitPin();
        m_pinSaltHex = generateRandomHex(16);
        persistPin(m_pairingPin, m_pinSaltHex);
    }
}

bool IdeCompanion::generateSelfSignedTlsIdentity(QByteArray& outCertPem, QByteArray& outKeyPem)
{
    outCertPem.clear();
    outKeyPem.clear();
    if (m_forceTlsIdentityFailureForTest) {
        return false;
    }

    EVP_PKEY* pkey = nullptr;
    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_EC, nullptr);
    if (!pctx) {
        return false;
    }
    const bool keyOk =
        EVP_PKEY_keygen_init(pctx) == 1 &&
        EVP_PKEY_CTX_set_ec_paramgen_curve_nid(pctx, NID_X9_62_prime256v1) == 1 &&
        EVP_PKEY_keygen(pctx, &pkey) == 1;
    EVP_PKEY_CTX_free(pctx);
    if (!keyOk || !pkey) {
        return false;
    }

    X509* x509 = X509_new();
    if (!x509) {
        EVP_PKEY_free(pkey);
        return false;
    }

    X509_set_version(x509, 2); // X.509 v3
    const qint64 serialVal = static_cast<qint64>(QRandomGenerator::system()->generate64() & 0x7FFFFFFFFFFFFFFFULL);
#if OPENSSL_VERSION_NUMBER >= 0x10100000L
    ASN1_INTEGER_set_int64(X509_get_serialNumber(x509), serialVal > 0 ? serialVal : 1);
    X509_gmtime_adj(X509_getm_notBefore(x509), 0);
    X509_gmtime_adj(X509_getm_notAfter(x509), 60L * 60L * 24L * 365L * 10L);
#else
    const long legacySerial = static_cast<long>(serialVal & 0x7FFFFFFFL);
    ASN1_INTEGER_set(X509_get_serialNumber(x509), legacySerial > 0 ? legacySerial : 1L);
    X509_gmtime_adj(X509_get_notBefore(x509), 0);
    X509_gmtime_adj(X509_get_notAfter(x509), 60L * 60L * 24L * 365L * 10L);
#endif
    X509_set_pubkey(x509, pkey);

    X509_NAME* name = X509_get_subject_name(x509);
    X509_NAME_add_entry_by_txt(name, "CN", MBSTRING_ASC,
                               reinterpret_cast<const unsigned char*>("Luar Play IDE Companion"),
                               -1, -1, 0);
    X509_set_issuer_name(x509, name);

    auto addExt = [x509](int nid, const char* value) {
        X509V3_CTX extCtx;
        X509V3_set_ctx_nodb(&extCtx);
        X509V3_set_ctx(&extCtx, x509, x509, nullptr, nullptr, 0);
        QByteArray mutValue(value);
        X509_EXTENSION* ext = X509V3_EXT_conf_nid(nullptr, &extCtx, nid, mutValue.data());
        if (ext) {
            X509_add_ext(x509, ext, -1);
            X509_EXTENSION_free(ext);
        }
    };
    addExt(NID_basic_constraints, "critical,CA:FALSE");
    addExt(NID_key_usage, "critical,digitalSignature,keyEncipherment");
    addExt(NID_ext_key_usage, "serverAuth");
    addExt(NID_subject_alt_name, "DNS:localhost,IP:127.0.0.1,IP:::1");

    const bool signedOk = X509_sign(x509, pkey, EVP_sha256()) > 0;
    if (!signedOk) {
        X509_free(x509);
        EVP_PKEY_free(pkey);
        return false;
    }

    BIO* certBio = BIO_new(BIO_s_mem());
    BIO* keyBio = BIO_new(BIO_s_mem());
    bool exported = false;
    if (certBio && keyBio &&
        PEM_write_bio_X509(certBio, x509) == 1 &&
        PEM_write_bio_PrivateKey(keyBio, pkey, nullptr, nullptr, 0, nullptr, nullptr) == 1) {
        outCertPem = bioToByteArray(certBio);
        outKeyPem = bioToByteArray(keyBio);
        exported = !outCertPem.isEmpty() && !outKeyPem.isEmpty();
    }
    if (certBio) {
        BIO_free(certBio);
    }
    if (keyBio) {
        BIO_free(keyBio);
    }
    X509_free(x509);
    EVP_PKEY_free(pkey);
    return exported;
}

void IdeCompanion::loadOrCreateTlsIdentity(bool forceRegenerate)
{
    clearTlsIdentitySecrets();
    m_tlsCertPem.clear();
    m_tlsCert.clear();
    m_certFingerprint.clear();
    m_tlsEnabled = false;

    if (m_forceTlsIdentityFailureForTest) {
        return;
    }

    QSettings settings;
    settings.beginGroup(kExpGroup);

    if (!forceRegenerate) {
#ifdef Q_OS_WIN
        const QByteArray savedCertPem = settings.value(kTlsCertPemKey).toByteArray();
        const QByteArray savedKeyDpapi = settings.value(kTlsKeyDpapiKey).toByteArray();
        QByteArray savedKeyPem;
        if (!savedCertPem.isEmpty() && !savedKeyDpapi.isEmpty() && dpapiUnprotect(savedKeyDpapi, savedKeyPem)) {
            const QSslCertificate cert(savedCertPem, QSsl::Pem);
            const QSslKey key(savedKeyPem, QSsl::Ec, QSsl::Pem, QSsl::PrivateKey);
            if (!cert.isNull() && !key.isNull() && cert.expiryDate() > QDateTime::currentDateTimeUtc().addDays(30)) {
                m_tlsCertPem = savedCertPem;
                m_tlsKeyPem = savedKeyPem;
                m_tlsCert = cert;
                m_tlsKey = key;
                m_certFingerprint = QString::fromLatin1(
                    QCryptographicHash::hash(cert.toDer(), QCryptographicHash::Sha256).toHex());
                settings.endGroup();
                return;
            }
            if (!savedKeyPem.isEmpty()) {
                OPENSSL_cleanse(savedKeyPem.data(), static_cast<size_t>(savedKeyPem.size()));
            }
        }
#endif
    }

    QByteArray certPem;
    QByteArray keyPem;
    if (generateSelfSignedTlsIdentity(certPem, keyPem)) {
        const QSslCertificate cert(certPem, QSsl::Pem);
        const QSslKey key(keyPem, QSsl::Ec, QSsl::Pem, QSsl::PrivateKey);
        if (!cert.isNull() && !key.isNull()) {
            m_tlsCertPem = certPem;
            m_tlsKeyPem = keyPem;
            m_tlsCert = cert;
            m_tlsKey = key;
            m_tlsEnabled = true;
            m_certFingerprint = QString::fromLatin1(
                QCryptographicHash::hash(cert.toDer(), QCryptographicHash::Sha256).toHex());

#ifdef Q_OS_WIN
            QByteArray keyDpapi;
            if (dpapiProtect(m_tlsKeyPem, L"LuarPlay IDE Companion TLS Key", keyDpapi)) {
                settings.setValue(kTlsCertPemKey, m_tlsCertPem);
                settings.setValue(kTlsKeyDpapiKey, keyDpapi);
            } else {
                settings.remove(kTlsCertPemKey);
                settings.remove(kTlsKeyDpapiKey);
            }
#else
            // Non-Windows: keep TLS private key strictly in memory (never plaintext on disk).
            settings.remove(kTlsCertPemKey);
            settings.remove(kTlsKeyDpapiKey);
#endif
        } else if (!keyPem.isEmpty()) {
            OPENSSL_cleanse(keyPem.data(), static_cast<size_t>(keyPem.size()));
        }
    }
    settings.endGroup();
    settings.sync();
}

void IdeCompanion::regeneratePin()
{
    cleanseQString(m_pairingPin);
    m_pairingPin = generateSixDigitPin();
    m_pinSaltHex = generateRandomHex(16);
    cleanseSessionsAndChallenges();
    m_peerRates.clear();
    persistPin(m_pairingPin, m_pinSaltHex);
    emit stateChanged();
}

void IdeCompanion::regenerateTlsCertificate()
{
    const bool wasListening = m_listening;
    const quint16 oldPort = serverPort();
    stopServer();
    loadOrCreateTlsIdentity(true);
    m_pinSaltHex = generateRandomHex(16);
    persistPin(m_pairingPin, m_pinSaltHex);
    cleanseSessionsAndChallenges();
    if (m_tlsCert.isNull() || m_tlsKey.isNull() || m_certFingerprint.isEmpty()) {
        m_tlsEnabled = false;
        m_listening = false;
        m_statusText = tr("Erro TLS: falha ao renovar o certificado. O servidor permanece parado por segurança.");
        emit stateChanged();
        return;
    }
    if (wasListening && m_enabled) {
        startServerOnPort(oldPort > 0 ? oldPort : kIdeCompanionPort,
                          m_networkScope == kScopeLoopbackOnly ? QHostAddress::LocalHost : QHostAddress::Any);
    }
    emit stateChanged();
}

void IdeCompanion::revokeAllSessions()
{
    cleanseSessionsAndChallenges();
    emit stateChanged();
}

void IdeCompanion::setNetworkScope(const QString& scope)
{
    const QString normalized = (scope == kScopeLoopbackOnly) ? kScopeLoopbackOnly : kScopeLanTailscale;
    if (m_networkScope == normalized) {
        return;
    }
    m_networkScope = normalized;
    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.setValue(kNetworkScopeKey, m_networkScope);
    settings.endGroup();
    settings.sync();

    if (m_enabled) {
        stopServer();
        startServer();
    }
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

void IdeCompanion::loadCustomIdePaths()
{
    m_customIdePaths.clear();
    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.beginGroup(kCustomIdePathsGroup);
    const QStringList keys = settings.childKeys();
    for (const QString& k : keys) {
        const QString id = k.trimmed().toLower();
        const QString path = settings.value(k).toString().trimmed();
        if (LuarIdeUtils::isKnownIdeId(id) && LuarIdeUtils::isSafeProjectPath(path)) {
            m_customIdePaths.insert(id, path);
        }
    }
    settings.endGroup();
    settings.endGroup();
}

bool IdeCompanion::setCustomIdePath(const QString& ideId, const QString& exePath)
{
    const QString id = ideId.trimmed().toLower();
    if (!LuarIdeUtils::isKnownIdeId(id)) {
        return false;
    }
    const QString cleaned = exePath.trimmed();
    QSettings settings;
    settings.beginGroup(kExpGroup);
    settings.beginGroup(kCustomIdePathsGroup);
    if (cleaned.isEmpty()) {
        m_customIdePaths.remove(id);
        settings.remove(id);
    } else {
        if (!LuarIdeUtils::isSafeProjectPath(cleaned) || !QFileInfo::exists(cleaned) || !QFileInfo(cleaned).isFile()) {
            settings.endGroup();
            settings.endGroup();
            return false;
        }
        m_customIdePaths.insert(id, cleaned);
        settings.setValue(id, cleaned);
    }
    settings.endGroup();
    settings.endGroup();
    settings.sync();
    if (m_enabled) {
        refreshAll();
    }
    return true;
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
    const QHostAddress bindAddr = (m_networkScope == kScopeLoopbackOnly)
        ? QHostAddress::LocalHost
        : QHostAddress::Any;
    startServerOnPort(kIdeCompanionPort, bindAddr);
}

bool IdeCompanion::startServerOnPort(quint16 port, const QHostAddress& bindAddress)
{
    if (m_server != nullptr) {
        return m_listening;
    }
    if (!QSslSocket::supportsSsl()) {
        m_listening = false;
        m_tlsEnabled = false;
        m_statusText = tr("Erro TLS: suporte SSL/TLS indisponível. O servidor não foi iniciado em texto simples.");
        emit stateChanged();
        return false;
    }
    if (m_tlsCert.isNull() || m_tlsKey.isNull() || m_certFingerprint.isEmpty()) {
        loadOrCreateTlsIdentity(true);
    }
    if (m_tlsCert.isNull() || m_tlsKey.isNull() || m_certFingerprint.isEmpty()) {
        m_listening = false;
        m_tlsEnabled = false;
        m_statusText = tr("Erro TLS: falha ao gerar ou carregar certificado/chave privada. O servidor não foi iniciado em texto simples.");
        emit stateChanged();
        return false;
    }

    m_tlsEnabled = true;
    m_server = new IdeTlsServer(m_tlsCert, m_tlsKey, this);
    connect(m_server, &QTcpServer::newConnection, this, &IdeCompanion::handleNewConnection);

    if (m_server->listen(bindAddress, port)) {
        m_listening = true;
        const QString scopeLabel = (m_networkScope == kScopeLoopbackOnly || bindAddress.isLoopback())
            ? tr("Apenas local")
            : tr("LAN + Tailscale");
        m_statusText = tr("Ativo em TLS 1.2+ porta %1 · %2 · PBKDF2 + HMAC-SHA256.")
                           .arg(m_server->serverPort()).arg(scopeLabel);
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
    m_peerSocketCounts.clear();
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
    cleanseSessionsAndChallenges();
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
            QByteArray& sec = it.value().sessionSecretHex;
            if (!sec.isEmpty()) {
                OPENSSL_cleanse(sec.data(), static_cast<size_t>(sec.size()));
            }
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

int IdeCompanion::recordAuthFailure(const QString& peerKey, qint64 nowMs)
{
    PeerRateState& st = m_peerRates[peerKey];
    if (st.windowStartMs == 0) {
        st.windowStartMs = nowMs;
    }
    ++st.failedAuthCount;
    if (st.failedAuthCount >= kMaxFailedAttempts) {
        st.lockoutStage = qMin(st.lockoutStage + 1, 3);
        const qint64 durationMs = lockoutDurationForStageMs(st.lockoutStage);
        st.lockoutUntilMs = nowMs + durationMs;
        st.failedAuthCount = 0;
        return static_cast<int>((durationMs + 999) / 1000);
    }
    return 0;
}

int IdeCompanion::remainingLockoutSeconds(const QString& peerKey, qint64 nowMs) const
{
    if (!m_peerRates.contains(peerKey)) {
        return 0;
    }
    const qint64 remMs = m_peerRates.value(peerKey).lockoutUntilMs - nowMs;
    if (remMs <= 0) {
        return 0;
    }
    return static_cast<int>((remMs + 999) / 1000);
}

void IdeCompanion::clearAuthFailures(const QString& peerKey)
{
    if (m_peerRates.contains(peerKey)) {
        PeerRateState& st = m_peerRates[peerKey];
        st.failedAuthCount = 0;
        st.lockoutStage = 0;
    }
}

void IdeCompanion::handleNewConnection()
{
    while (m_server && m_server->hasPendingConnections()) {
        QTcpSocket* socket = m_server->nextPendingConnection();
        if (!socket) {
            continue;
        }
        // Defense in depth: refuse any non-TLS socket unconditionally.
        if (qobject_cast<QSslSocket*>(socket) == nullptr) {
            socket->abort();
            socket->deleteLater();
            continue;
        }

        const bool loopbackOnly = (m_networkScope == kScopeLoopbackOnly) || m_loopbackOnlyOverride;
        const QString peerKey = normalizePeerKey(socket->peerAddress());
        const int currentPeerSockets = m_peerSocketCounts.value(peerKey, 0);

        if (!LuarIdeUtils::isAllowedClientAddress(socket->peerAddress(), loopbackOnly)) {
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
            sendJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"network_not_allowed\"}"));
            continue;
        }
        if (m_activeSockets.size() >= LuarIdeUtils::kMaxConcurrentSockets ||
            currentPeerSockets >= LuarIdeUtils::kMaxSocketsPerPeer) {
            connect(socket, &QTcpSocket::disconnected, socket, &QTcpSocket::deleteLater);
            sendJsonResponse(socket, 503, "Service Unavailable",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"too_many_connections\"}"));
            continue;
        }

        m_activeSockets.insert(socket);
        m_peerSocketCounts.insert(peerKey, currentPeerSockets + 1);
        attachReadyReadAndTimeout(socket);
    }
}

void IdeCompanion::attachReadyReadAndTimeout(QTcpSocket* socket)
{
    const QString peerKey = normalizePeerKey(socket->peerAddress());
    auto buffer = QSharedPointer<QByteArray>::create();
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
    connect(socket, &QTcpSocket::disconnected, this, [this, socket, timer, peerKey]() {
        timer->stop();
        if (m_activeSockets.remove(socket)) {
            const int remaining = m_peerSocketCounts.value(peerKey, 1) - 1;
            if (remaining <= 0) {
                m_peerSocketCounts.remove(peerKey);
            } else {
                m_peerSocketCounts.insert(peerKey, remaining);
            }
        }
        socket->deleteLater();
    });
    timer->start(kSocketTimeoutMs);
}

void IdeCompanion::processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest)
{
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    const qint64 nowSec = nowMs / 1000;
    pruneSecurityState(nowMs);

    const QString peerKey = normalizePeerKey(socket->peerAddress());
    const int activeLockSec = remainingLockoutSeconds(peerKey, nowMs);
    if (activeLockSec > 0) {
        QJsonObject errObj;
        errObj.insert(QStringLiteral("ok"), false);
        errObj.insert(QStringLiteral("error"), QStringLiteral("locked_out"));
        errObj.insert(QStringLiteral("retryAfterSec"), activeLockSec);
        sendJsonResponse(socket, 429, "Too Many Requests",
                         QJsonDocument(errObj).toJson(QJsonDocument::Compact));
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

    auto respondAuthFailure = [this, socket, &peerKey, nowMs](const QString& errorCode) {
        const int lockSec = recordAuthFailure(peerKey, nowMs);
        QJsonObject obj;
        obj.insert(QStringLiteral("ok"), false);
        if (lockSec > 0) {
            obj.insert(QStringLiteral("error"), QStringLiteral("locked_out"));
            obj.insert(QStringLiteral("retryAfterSec"), lockSec);
            sendJsonResponse(socket, 429, "Too Many Requests",
                             QJsonDocument(obj).toJson(QJsonDocument::Compact));
        } else {
            obj.insert(QStringLiteral("error"), errorCode);
            sendJsonResponse(socket, 403, "Forbidden",
                             QJsonDocument(obj).toJson(QJsonDocument::Compact));
        }
    };

    // 1. Protocol v2: Issue single-use random challenge with KDF + cert fingerprint binding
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
        root.insert(QStringLiteral("tls"), m_tlsEnabled);
        root.insert(QStringLiteral("kdf"), QStringLiteral("pbkdf2-sha256"));
        root.insert(QStringLiteral("kdfIterations"), m_pbkdf2Iterations);
        root.insert(QStringLiteral("salt"), QString::fromLatin1(m_pinSaltHex));
        root.insert(QStringLiteral("certFingerprint"), m_certFingerprint);
        root.insert(QStringLiteral("challengeId"), challengeId);
        root.insert(QStringLiteral("nonce"), nonce);
        root.insert(QStringLiteral("expiresIn"), m_challengeTtlSeconds);
        sendJsonResponse(socket, 200, "OK", QJsonDocument(root).toJson(QJsonDocument::Compact));
        return;
    }

    // 2. Protocol v2: Verify PBKDF2 + TLS channel-bound HMAC-SHA256 challenge-response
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
            respondAuthFailure(QStringLiteral("invalid_challenge"));
            return;
        }

        // Single-use: always consume the challenge immediately to prevent replay.
        const PendingChallenge ch = m_challenges.take(challengeId);
        if (nowMs >= ch.expiresAtMs || ch.peerIp != peerKey) {
            respondAuthFailure(QStringLiteral("challenge_expired"));
            return;
        }

        const QByteArray expectedProof = LuarIdeUtils::computeChallengeProofV2Hex(
            m_pairingPin, m_pinSaltHex, m_pbkdf2Iterations,
            ch.challengeId, ch.nonce, m_certFingerprint);
        if (!LuarUtils::constantTimeEquals(proofHex, expectedProof)) {
            respondAuthFailure(QStringLiteral("invalid_pin"));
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
                QByteArray& oldSec = m_sessions[oldestId].sessionSecretHex;
                if (!oldSec.isEmpty()) {
                    OPENSSL_cleanse(oldSec.data(), static_cast<size_t>(oldSec.size()));
                }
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

    // 3. Authenticate protected routes (Protocol v2 HMAC session OR explicitly-enabled legacy v1 PIN)
    bool authenticatedV1 = false;
    QString currentSessionId;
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
            QByteArray& oldSec = m_sessions[sessionId].sessionSecretHex;
            if (!oldSec.isEmpty()) {
                OPENSSL_cleanse(oldSec.data(), static_cast<size_t>(oldSec.size()));
            }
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
            respondAuthFailure(QStringLiteral("invalid_signature"));
            return;
        }
        const QByteArray expectedSig = LuarIdeUtils::computeRequestSignatureHex(
            session.sessionSecretHex, req.method, req.path, tsBytes, nonceBytes, req.body);
        if (!LuarUtils::constantTimeEquals(sigBytes, expectedSig)) {
            respondAuthFailure(QStringLiteral("invalid_signature"));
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
        currentSessionId = sessionId;
    } else if (req.headers.contains("x-luar-ide-pin")) {
        if (!m_allowLegacyPinAuth) {
            sendJsonResponse(socket, 426, "Upgrade Required",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"protocol_upgrade_required\",\"minProtocol\":2}"));
            return;
        }
        const QByteArray pinHeader = req.headers.value("x-luar-ide-pin");
        if (!LuarUtils::constantTimeEquals(pinHeader, m_pairingPin.toUtf8())) {
            respondAuthFailure(QStringLiteral("invalid_pin"));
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
    if (req.method == "POST" && req.path == "/logout") {
        if (!currentSessionId.isEmpty() && m_sessions.contains(currentSessionId)) {
            QByteArray& oldSec = m_sessions[currentSessionId].sessionSecretHex;
            if (!oldSec.isEmpty()) {
                OPENSSL_cleanse(oldSec.data(), static_cast<size_t>(oldSec.size()));
            }
            m_sessions.remove(currentSessionId);
            emit stateChanged();
        }
        sendJsonResponse(socket, 200, "OK", QByteArrayLiteral("{\"ok\":true,\"revoked\":true}"));
        return;
    }

    if (req.method == "GET" && req.path == "/status") {
        refreshAll();
        QJsonObject root;
        root.insert(QStringLiteral("ok"), true);
        root.insert(QStringLiteral("protocol"), authenticatedV1 ? 1 : LuarIdeUtils::kIdeProtocolVersion);
        root.insert(QStringLiteral("tls"), m_tlsEnabled);
        root.insert(QStringLiteral("certFingerprint"), m_certFingerprint);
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
        const QJsonObject obj = doc.object();
        const QString ideId = obj.value(QStringLiteral("id")).toString().trimmed();
        const QString projectPath = obj.value(QStringLiteral("projectPath")).toString().trimmed();
        const QString preferredHwnd = obj.value(QStringLiteral("hwnd")).toString().trimmed();
        if (!LuarIdeUtils::isKnownIdeId(ideId)) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_ide\"}"));
            return;
        }
        if (!projectPath.isEmpty() && !LuarIdeUtils::isSafeProjectPath(projectPath)) {
            sendJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"ok\":false,\"error\":\"invalid_project_path\"}"));
            return;
        }
        const LaunchOutcome out = launchIdeWithOutcome(ideId, projectPath, preferredHwnd);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), out.ok);
        if (out.ok) {
            root.insert(QStringLiteral("action"), out.action);
            if (!out.hwnd.isEmpty()) {
                root.insert(QStringLiteral("hwnd"), out.hwnd);
            }
            if (!out.matchingWindows.isEmpty()) {
                root.insert(QStringLiteral("matchingWindows"),
                            QJsonArray::fromVariantList(out.matchingWindows));
            }
        } else {
            root.insert(QStringLiteral("error"), out.errorCode);
        }
        const int code = out.ok
            ? 200
            : (out.errorCode == QLatin1String("ide_not_installed") ? 404
               : (out.errorCode == QLatin1String("invalid_project_path") ? 400 : 409));
        const QByteArray reason = out.ok ? QByteArrayLiteral("OK")
                                         : (code == 404 ? QByteArrayLiteral("Not Found")
                                            : (code == 400 ? QByteArrayLiteral("Bad Request")
                                                           : QByteArrayLiteral("Conflict")));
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
    QTimer::singleShot(kCloseAbortTimeoutMs, socket, &QTcpSocket::abort);
}

void IdeCompanion::refreshAll()
{
    m_openWindows = scanOpenWindows();
    m_detectedIdes = scanInstalledIdes();
    emit dataChanged();
}

QVariantList IdeCompanion::scanInstalledIdes() const
{
    QHash<QString, int> runningCounts;
    QSet<QString> runningIdeIds;
    for (const QVariant& w : m_openWindows) {
        const QString ideId = w.toMap().value(QStringLiteral("ideId")).toString();
        if (!ideId.isEmpty()) {
            runningIdeIds.insert(ideId);
            runningCounts.insert(ideId, runningCounts.value(ideId, 0) + 1);
        }
    }

    IdeSystemBackend* backend = m_testBackend ? m_testBackend : m_defaultBackend;
    QVariantList ides = backend->scanInstalledIdes(runningIdeIds, m_customIdePaths);
    for (int i = 0; i < ides.size(); ++i) {
        QVariantMap map = ides.at(i).toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        const int count = runningCounts.value(id, 0);
        map.insert(QStringLiteral("running"), count > 0);
        map.insert(QStringLiteral("runningCount"), count);
        ides[i] = map;
    }
    return ides;
}

QVariantList IdeCompanion::scanOpenWindows() const
{
    IdeSystemBackend* backend = m_testBackend ? m_testBackend : m_defaultBackend;
    return backend->scanOpenWindows();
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
    IdeSystemBackend* backend = m_testBackend ? m_testBackend : m_defaultBackend;
    return backend->focusWindow(hwndDecimal, m_openWindows);
}

bool IdeCompanion::launchIdeById(const QString& ideId)
{
    return launchIdeWithOutcome(ideId).ok;
}

IdeCompanion::LaunchOutcome IdeCompanion::launchIdeWithOutcome(const QString& ideId,
                                                               const QString& projectPath,
                                                               const QString& preferredHwnd)
{
    LaunchOutcome out;
    const QString lower = ideId.trimmed().toLower();
    if (!LuarIdeUtils::isKnownIdeId(lower)) {
        out.errorCode = QStringLiteral("invalid_ide");
        return out;
    }

    if (!projectPath.isEmpty()) {
        if (!LuarIdeUtils::isSafeProjectPath(projectPath)) {
            out.errorCode = QStringLiteral("invalid_project_path");
            return out;
        }
        // Only check existence on disk when running real backend (not fake test backend).
        if (!m_testBackend && !QFileInfo::exists(projectPath)) {
            out.errorCode = QStringLiteral("invalid_project_path");
            return out;
        }
    }

    m_openWindows = scanOpenWindows();
    QVariantList matching;
    QString targetHwnd;
    for (const QVariant& item : m_openWindows) {
        const QVariantMap w = item.toMap();
        if (w.value(QStringLiteral("ideId")).toString() == lower) {
            matching.append(w);
            const QString hwnd = w.value(QStringLiteral("hwnd")).toString();
            if (targetHwnd.isEmpty() || (!preferredHwnd.isEmpty() && hwnd == preferredHwnd)) {
                targetHwnd = hwnd;
            }
        }
    }

    // When no specific projectPath is requested, reuse an already-running instance.
    if (projectPath.isEmpty() && !targetHwnd.isEmpty()) {
        const FocusOutcome focus = focusWindowWithOutcome(targetHwnd);
        out.ok = focus.ok;
        out.action = QStringLiteral("focused_existing");
        out.hwnd = targetHwnd;
        out.errorCode = focus.errorCode;
        if (matching.size() > 1) {
            out.matchingWindows = matching;
        }
        return out;
    }

    m_detectedIdes = scanInstalledIdes();
    IdeSystemBackend* backend = m_testBackend ? m_testBackend : m_defaultBackend;
    for (const QVariant& item : m_detectedIdes) {
        const QVariantMap map = item.toMap();
        if (map.value(QStringLiteral("id")).toString() == lower) {
            const QString exePath = map.value(QStringLiteral("path")).toString();
            const bool pathValid = m_testBackend ? !exePath.isEmpty() : (!exePath.isEmpty() && QFileInfo::exists(exePath));
            if (pathValid) {
                const QStringList args = projectPath.isEmpty() ? QStringList() : QStringList{ projectPath };
                if (backend->launchExecutable(exePath, args)) {
                    out.ok = true;
                    out.action = projectPath.isEmpty()
                        ? QStringLiteral("launched")
                        : QStringLiteral("launched_project");
                    if (matching.size() > 1) {
                        out.matchingWindows = matching;
                    }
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
