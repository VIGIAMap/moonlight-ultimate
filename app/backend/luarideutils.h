#pragma once

#include <QByteArray>
#include <QCryptographicHash>
#include <QHostAddress>
#include <QList>
#include <QMap>
#include <QMessageAuthenticationCode>
#include <QString>
#include <QStringList>

#include <openssl/crypto.h>
#include <openssl/evp.h>

namespace LuarIdeUtils {

constexpr int kIdeProtocolVersion = 2;
constexpr int kMaxHttpRequestBytes = 4096;
constexpr int kMaxConcurrentSockets = 16;
constexpr int kMaxSocketsPerPeer = 6;
constexpr int kChallengeTtlSeconds = 30;
constexpr int kSessionTtlSeconds = 1800;
constexpr int kMaxActiveSessions = 8;
constexpr int kTimestampSkewSeconds = 60;
constexpr int kReplayWindowSeconds = 90;
constexpr int kPbkdf2Iterations = 100000;
constexpr int kPbkdf2KeyBytes = 32;
constexpr int kCertFingerprintHexLen = 64;
constexpr int kMaxProjectPathLen = 512;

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

inline bool isValidSha256Hex(const QByteArray& hex)
{
    if (hex.size() != kCertFingerprintHexLen) {
        return false;
    }
    for (int i = 0; i < hex.size(); ++i) {
        const char ch = hex.at(i);
        const bool isDigit = (ch >= '0' && ch <= '9');
        const bool isLowerHex = (ch >= 'a' && ch <= 'f');
        const bool isUpperHex = (ch >= 'A' && ch <= 'F');
        if (!isDigit && !isLowerHex && !isUpperHex) {
            return false;
        }
    }
    return true;
}

inline QString formatFingerprintShort(const QString& sha256Hex)
{
    const QString upper = sha256Hex.trimmed().toUpper();
    if (upper.size() < 16) {
        return upper;
    }
    QStringList pairs;
    pairs.reserve(8);
    for (int i = 0; i < 16; i += 2) {
        pairs.append(upper.mid(i, 2));
    }
    return pairs.join(QLatin1Char(':'));
}

inline bool isSafeProjectPath(const QString& rawPath)
{
    if (rawPath.isEmpty() || rawPath.size() > kMaxProjectPathLen) {
        return false;
    }
    if (rawPath.startsWith(QLatin1Char('-'))) {
        return false;
    }
    for (int i = 0; i < rawPath.size(); ++i) {
        const ushort ch = rawPath.at(i).unicode();
        if (ch < 0x20 || ch == 0x7F) {
            return false;
        }
    }
    return true;
}

inline QString classifyClientAddress(const QHostAddress& rawAddr)
{
    if (rawAddr.isNull()) {
        return QStringLiteral("blocked");
    }

    bool ok = false;
    const quint32 ipv4Mapped = rawAddr.toIPv4Address(&ok);
    if (ok) {
        // Reject unspecified (0.0.0.0/8), broadcast, multicast (224.0.0.0/4),
        // APIPA link-local (169.254.0.0/16), and RFC 5737 documentation ranges.
        if ((ipv4Mapped & 0xFF000000U) == 0x00000000U) { // 0.0.0.0/8
            return QStringLiteral("blocked");
        }
        if (ipv4Mapped == 0xFFFFFFFFU) { // 255.255.255.255
            return QStringLiteral("blocked");
        }
        if ((ipv4Mapped & 0xF0000000U) == 0xE0000000U) { // 224.0.0.0/4 multicast
            return QStringLiteral("blocked");
        }
        if ((ipv4Mapped & 0xFFFF0000U) == 0xA9FE0000U) { // 169.254.0.0/16 APIPA
            return QStringLiteral("blocked");
        }
        if ((ipv4Mapped & 0xFFFFFF00U) == 0xC0000200U || // 192.0.2.0/24 TEST-NET-1
            (ipv4Mapped & 0xFFFFFF00U) == 0xC6336400U || // 198.51.100.0/24 TEST-NET-2
            (ipv4Mapped & 0xFFFFFF00U) == 0xCB007100U) { // 203.0.113.0/24 TEST-NET-3
            return QStringLiteral("blocked");
        }

        if ((ipv4Mapped & 0xFF000000U) == 0x7F000000U) { // 127.0.0.0/8
            return QStringLiteral("loopback");
        }
        // RFC 1918 private LAN ranges
        if ((ipv4Mapped & 0xFF000000U) == 0x0A000000U || // 10.0.0.0/8
            (ipv4Mapped & 0xFFF00000U) == 0xAC100000U || // 172.16.0.0/12
            (ipv4Mapped & 0xFFFF0000U) == 0xC0A80000U) { // 192.168.0.0/16
            return QStringLiteral("lan_ipv4");
        }
        // Tailscale / CGNAT VPN range (100.64.0.0/10)
        if ((ipv4Mapped & 0xFFC00000U) == 0x64400000U) {
            return QStringLiteral("tailscale_ipv4");
        }
        return QStringLiteral("blocked");
    }

    if (rawAddr.protocol() == QAbstractSocket::IPv6Protocol) {
        const Q_IPV6ADDR bytes = rawAddr.toIPv6Address();
        // Reject unspecified (::)
        bool allZero = true;
        for (int i = 0; i < 16; ++i) {
            if (bytes[i] != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero) {
            return QStringLiteral("blocked");
        }
        // Reject multicast (ff00::/8)
        if (bytes[0] == 0xFF) {
            return QStringLiteral("blocked");
        }
        if (rawAddr.isLoopback()) {
            return QStringLiteral("loopback");
        }
        // fe80::/10 (link-local)
        if (bytes[0] == 0xFE && (bytes[1] & 0xC0) == 0x80) {
            return QStringLiteral("ipv6_link_local");
        }
        // fc00::/7 (unique local address / private IPv6 / Tailscale IPv6 fd7a:...)
        if ((bytes[0] & 0xFE) == 0xFC) {
            return QStringLiteral("ipv6_ula");
        }
    }
    return QStringLiteral("blocked");
}

inline bool isAllowedClientAddress(const QHostAddress& rawAddr, bool loopbackOnly = false)
{
    const QString cls = classifyClientAddress(rawAddr);
    if (cls == QLatin1String("blocked")) {
        return false;
    }
    if (loopbackOnly) {
        return cls == QLatin1String("loopback");
    }
    return true;
}

inline QByteArray sha256Hex(const QByteArray& data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha256).toHex();
}

// Legacy single-round SHA-256 key derivation (kept only for compatibility tests).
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

// Hardened PBKDF2-HMAC-SHA256 + TLS channel-bound challenge proof.
// Uses OpenSSL PKCS5_PBKDF2_HMAC directly for portability across Qt 5.14 (Steam Link) and Qt 6.
inline QByteArray derivePinKeyPbkdf2(const QString& pin,
                                     const QByteArray& saltHex,
                                     int iterations = kPbkdf2Iterations)
{
    QByteArray pinBytes = pin.toUtf8();
    const QByteArray saltBytes = QByteArrayLiteral("luar-ide-v2:") + saltHex.toLower();
    const int safeIter = iterations < 1000 ? 1000 : iterations;
    QByteArray out(kPbkdf2KeyBytes, Qt::Uninitialized);
    const int rc = PKCS5_PBKDF2_HMAC(
        pinBytes.constData(),
        pinBytes.size(),
        reinterpret_cast<const unsigned char*>(saltBytes.constData()),
        saltBytes.size(),
        safeIter,
        EVP_sha256(),
        out.size(),
        reinterpret_cast<unsigned char*>(out.data()));
    if (!pinBytes.isEmpty()) {
        OPENSSL_cleanse(pinBytes.data(), static_cast<size_t>(pinBytes.size()));
    }
    if (rc != 1) {
        if (!out.isEmpty()) {
            OPENSSL_cleanse(out.data(), static_cast<size_t>(out.size()));
        }
        return QByteArray();
    }
    return out;
}

inline QByteArray computeChallengeProofV2Hex(const QString& pin,
                                             const QByteArray& saltHex,
                                             int iterations,
                                             const QString& challengeId,
                                             const QString& nonce,
                                             const QString& certFingerprintHex)
{
    const QByteArray message = (challengeId + QLatin1Char(':') + nonce + QLatin1Char(':') +
                                certFingerprintHex.trimmed().toLower()).toUtf8();
    const QByteArray derivedKey = derivePinKeyPbkdf2(pin, saltHex, iterations);
    return QMessageAuthenticationCode::hash(message, derivedKey, QCryptographicHash::Sha256).toHex();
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
           lowerName == "x-luar-ide-cert-fp" ||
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

    if (out.headers.contains("origin") ||
        out.headers.contains("x-forwarded-for") ||
        out.headers.contains("forwarded")) {
        // Block browser CSRF/DNS-rebinding and proxy IP spoofing headers.
        return false;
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
