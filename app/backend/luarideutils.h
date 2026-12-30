#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QMessageAuthenticationCode>
#include <QString>
#include <QStringList>

namespace LuarIdeUtils {

constexpr int kIdeProtocolVersion = 2;
constexpr int kMaxHttpRequestBytes = 4096;
constexpr int kMaxConcurrentSockets = 16;
constexpr int kChallengeTtlSeconds = 30;
constexpr int kSessionTtlSeconds = 1800;
constexpr int kMaxActiveSessions = 8;
constexpr int kTimestampSkewSeconds = 60;
constexpr int kReplayWindowSeconds = 90;

struct IdeAdapterSpec
{
    const char* id;
    const char* name;
    const char* family;
    const char* winExeName;
    const char* unixExeName;
    const char* titleHint;
};

inline QList<IdeAdapterSpec> allIdeAdapters()
{
    static const QList<IdeAdapterSpec> kAdapters = {
        { "antigravity",     "Antigravity",          "electron",     "Antigravity.exe",     "antigravity",     "antigravity" },
        { "vscode",          "Visual Studio Code",   "electron",     "Code.exe",            "code",            "visual studio code" },
        { "vscode-insiders", "VS Code Insiders",     "electron",     "Code - Insiders.exe", "code-insiders",   "visual studio code - insiders" },
        { "cursor",          "Cursor",               "electron",     "Cursor.exe",          "cursor",          "cursor" },
        { "windsurf",        "Windsurf",             "electron",     "Windsurf.exe",        "windsurf",        "windsurf" },
        { "visualstudio",    "Visual Studio",        "visualstudio", "devenv.exe",          "devenv",          "microsoft visual studio" },
        { "androidstudio",   "Android Studio",       "jetbrains",    "studio64.exe",        "studio",          "android studio" },
        { "idea",            "IntelliJ IDEA",        "jetbrains",    "idea64.exe",          "idea",            "intellij idea" },
        { "pycharm",         "PyCharm",              "jetbrains",    "pycharm64.exe",       "pycharm",         "pycharm" },
        { "webstorm",        "WebStorm",             "jetbrains",    "webstorm64.exe",      "webstorm",        "webstorm" },
        { "clion",           "CLion",                "jetbrains",    "clion64.exe",         "clion",           "clion" },
        { "rider",           "JetBrains Rider",      "jetbrains",    "rider64.exe",         "rider",           "rider" },
        { "goland",          "GoLand",               "jetbrains",    "goland64.exe",        "goland",          "goland" },
        { "phpstorm",        "PhpStorm",             "jetbrains",    "phpstorm64.exe",      "phpstorm",        "phpstorm" }
    };
    return kAdapters;
}

inline bool isValidIdePin(const QString& pin)
{
    if (pin.size() != 6) {
        return false;
    }
    for (int i = 0; i < 6; ++i) {
        const ushort ch = pin.at(i).unicode();
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

inline bool isKnownIdeId(const QString& id)
{
    const QString lower = id.trimmed().toLower();
    if (lower.isEmpty()) {
        return false;
    }
    for (const IdeAdapterSpec& spec : allIdeAdapters()) {
        if (lower == QLatin1String(spec.id)) {
            return true;
        }
    }
    return false;
}

inline QString identifyIdeId(const QString& processName, const QString& title)
{
    const QString proc = processName.trimmed().toLower();
    const QString ttl = title.trimmed().toLower();

    // Check executable names first (most reliable signal).
    for (const IdeAdapterSpec& spec : allIdeAdapters()) {
        const QString winExe = QString::fromLatin1(spec.winExeName).toLower();
        const QString unixExe = QString::fromLatin1(spec.unixExeName).toLower();
        if (!proc.isEmpty() && (proc == winExe || proc == unixExe)) {
            return QString::fromLatin1(spec.id);
        }
    }
    // Check specific title hints second (ordered specific -> general to avoid
    // matching "visual studio code" as "visualstudio" or "vscode-insiders" as "vscode").
    if (ttl.contains(QLatin1String("visual studio code - insiders"))) {
        return QStringLiteral("vscode-insiders");
    }
    if (ttl.contains(QLatin1String("visual studio code"))) {
        return QStringLiteral("vscode");
    }
    for (const IdeAdapterSpec& spec : allIdeAdapters()) {
        const QString id = QString::fromLatin1(spec.id);
        if (id == QLatin1String("vscode") || id == QLatin1String("vscode-insiders")) {
            continue;
        }
        const QString hint = QString::fromLatin1(spec.titleHint);
        if (!hint.isEmpty() && ttl.contains(hint)) {
            return id;
        }
    }
    return QString();
}

inline QString classifyWindowCategory(const QString& processName, const QString& title)
{
    if (!identifyIdeId(processName, title).isEmpty()) {
        return QStringLiteral("ide");
    }

    const QString proc = processName.trimmed().toLower();
    static const QStringList terminalHints = {
        QStringLiteral("windowsterminal"),
        QStringLiteral("powershell"),
        QStringLiteral("pwsh"),
        QStringLiteral("alacritty"),
        QStringLiteral("wezterm"),
        QStringLiteral("bash")
    };
    if (proc == QLatin1String("wt") || proc == QLatin1String("wt.exe") ||
        proc == QLatin1String("cmd") || proc == QLatin1String("cmd.exe")) {
        return QStringLiteral("terminal");
    }
    for (const QString& hint : terminalHints) {
        if (proc.contains(hint)) {
            return QStringLiteral("terminal");
        }
    }

    static const QStringList browserHints = {
        QStringLiteral("chrome"),
        QStringLiteral("msedge"),
        QStringLiteral("firefox"),
        QStringLiteral("brave"),
        QStringLiteral("opera"),
        QStringLiteral("vivaldi")
    };
    for (const QString& hint : browserHints) {
        if (proc.contains(hint)) {
            return QStringLiteral("browser");
        }
    }

    return QStringLiteral("app");
}

inline QString sanitizeWindowTitle(const QString& raw)
{
    QString cleaned;
    cleaned.reserve(qMin(raw.size(), 96));
    for (int i = 0; i < raw.size() && cleaned.size() < 96; ++i) {
        const QChar ch = raw.at(i);
        if (ch.unicode() >= 0x20 && ch.unicode() != 0x7F) {
            cleaned.append(ch);
        }
    }
    return cleaned.trimmed();
}

inline bool isAllowedClientAddress(const QHostAddress& rawAddr)
{
    if (rawAddr.isNull()) {
        return false;
    }

    bool ok = false;
    const quint32 ipv4Mapped = rawAddr.toIPv4Address(&ok);
    if (ok) {
        const QHostAddress v4(ipv4Mapped);
        if (v4.isLoopback()) {
            return true;
        }
        // RFC 1918 private LAN ranges
        if ((ipv4Mapped & 0xFF000000U) == 0x0A000000U) { // 10.0.0.0/8
            return true;
        }
        if ((ipv4Mapped & 0xFFF00000U) == 0xAC100000U) { // 172.16.0.0/12
            return true;
        }
        if ((ipv4Mapped & 0xFFFF0000U) == 0xC0A80000U) { // 192.168.0.0/16
            return true;
        }
        // Tailscale / CGNAT VPN range (100.64.0.0/10)
        if ((ipv4Mapped & 0xFFC00000U) == 0x64400000U) {
            return true;
        }
        return false;
    }

    if (rawAddr.protocol() == QAbstractSocket::IPv6Protocol) {
        if (rawAddr.isLoopback()) {
            return true;
        }
        const Q_IPV6ADDR bytes = rawAddr.toIPv6Address();
        // fe80::/10 (link-local)
        if (bytes[0] == 0xFE && (bytes[1] & 0xC0) == 0x80) {
            return true;
        }
        // fc00::/7 (unique local address / private IPv6 / Tailscale IPv6 fd7a:...)
        if ((bytes[0] & 0xFE) == 0xFC) {
            return true;
        }
    }
    return false;
}

inline QByteArray sha256Hex(const QByteArray& data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

inline QByteArray derivePinKey(const QString& pin)
{
    return QCryptographicHash::hash((QStringLiteral("luar-ide-v2:") + pin).toUtf8(),
                                    QCryptographicHash::Sha256);
}

inline QByteArray computeChallengeProofHex(const QString& pin,
                                           const QString& challengeId,
                                           const QString& nonce)
{
    const QByteArray message = (challengeId + QLatin1Char(':') + nonce).toUtf8();
    return QMessageAuthenticationCode::hash(message, derivePinKey(pin), QCryptographicHash::Sha256).toHex();
}

inline QByteArray computeRequestSignatureHex(const QByteArray& sessionSecretHex,
                                             const QByteArray& method,
                                             const QByteArray& path,
                                             const QByteArray& timestampStr,
                                             const QByteArray& nonceStr,
                                             const QByteArray& body)
{
    QByteArray canonical;
    canonical.reserve(method.size() + path.size() + timestampStr.size() + nonceStr.size() + 72);
    canonical.append(method.toUpper());
    canonical.append('\n');
    canonical.append(path);
    canonical.append('\n');
    canonical.append(timestampStr);
    canonical.append('\n');
    canonical.append(nonceStr);
    canonical.append('\n');
    canonical.append(sha256Hex(body));
    return QMessageAuthenticationCode::hash(canonical, sessionSecretHex, QCryptographicHash::Sha256).toHex();
}

inline bool isTimestampWithinWindow(qint64 requestEpochSec, qint64 nowEpochSec)
{
    return qAbs(nowEpochSec - requestEpochSec) <= kTimestampSkewSeconds;
}

inline bool isValidHexToken(const QByteArray& token, int minLen, int maxLen)
{
    if (token.size() < minLen || token.size() > maxLen) {
        return false;
    }
    for (int i = 0; i < token.size(); ++i) {
        const char ch = token.at(i);
        const bool isDigit = (ch >= '0' && ch <= '9');
        const bool isLowerHex = (ch >= 'a' && ch <= 'f');
        const bool isUpperHex = (ch >= 'A' && ch <= 'F');
        if (!isDigit && !isLowerHex && !isUpperHex) {
            return false;
        }
    }
    return true;
}

struct ParsedHttpRequest
{
    QByteArray method;
    QByteArray path;
    QByteArray httpVersion;
    QMap<QByteArray, QByteArray> headers;
    QByteArray body;
};

inline bool isUniqueSecurityHeader(const QByteArray& lowerName)
{
    return lowerName == "x-luar-ide-pin" ||
           lowerName == "x-luar-ide-session" ||
           lowerName == "x-luar-ide-signature" ||
           lowerName == "x-luar-ide-timestamp" ||
           lowerName == "x-luar-ide-nonce" ||
           lowerName == "x-luar-ide-protocol" ||
           lowerName == "content-length";
}

inline bool parseHttpRequest(const QByteArray& rawRequest, ParsedHttpRequest& out)
{
    out.method.clear();
    out.path.clear();
    out.httpVersion.clear();
    out.headers.clear();
    out.body.clear();

    if (rawRequest.isEmpty() || rawRequest.size() > kMaxHttpRequestBytes) {
        return false;
    }
    const int headerEnd = rawRequest.indexOf("\r\n\r\n");
    if (headerEnd <= 0) {
        return false;
    }

    const QByteArray headerBlock = rawRequest.left(headerEnd);
    out.body = rawRequest.mid(headerEnd + 4);

    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        return false;
    }
    const QList<QByteArray> reqParts = lines.first().trimmed().split(' ');
    if (reqParts.size() < 3) {
        return false;
    }
    out.method = reqParts.at(0).trimmed().toUpper();
    out.path = reqParts.at(1).trimmed();
    out.httpVersion = reqParts.at(2).trimmed().toUpper();

    if (out.method.isEmpty() || !out.path.startsWith('/') ||
        out.path.contains("..") || !out.httpVersion.startsWith("HTTP/1.")) {
        return false;
    }
    for (int i = 0; i < out.path.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(out.path.at(i));
        if (c < 0x20 || c == 0x7F) {
            return false;
        }
    }

    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        if (line.isEmpty()) {
            continue;
        }
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            return false;
        }
        const QByteArray name = line.left(colon).trimmed().toLower();
        const QByteArray value = line.mid(colon + 1).trimmed();
        if (isUniqueSecurityHeader(name) && out.headers.contains(name)) {
            return false;
        }
        out.headers.insert(name, value);
    }

    if (out.headers.contains("content-length")) {
        bool lenOk = false;
        const int declaredLen = out.headers.value("content-length").toInt(&lenOk);
        if (!lenOk || declaredLen < 0 || declaredLen != out.body.size()) {
            return false;
        }
    }
    return true;
}

inline bool parseHttpRequestLine(const QByteArray& rawRequest,
                                 QByteArray& outMethod,
                                 QByteArray& outPath,
                                 QByteArray& outPinHeader,
                                 QByteArray& outBody)
{
    ParsedHttpRequest req;
    if (!parseHttpRequest(rawRequest, req)) {
        outMethod.clear();
        outPath.clear();
        outPinHeader.clear();
        outBody.clear();
        return false;
    }
    outMethod = req.method;
    outPath = req.path;
    outPinHeader = req.headers.value("x-luar-ide-pin");
    outBody = req.body;
    return true;
}

} // namespace LuarIdeUtils
