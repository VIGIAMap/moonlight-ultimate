#pragma once

#include <QByteArray>
#include <QCoreApplication>
#include <QHostAddress>
#include <QRegularExpression>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>

namespace LuarUtils {

inline QString normalizeOverlayCorner(const QString& raw)
{
    const QString lower = raw.trimmed().toLower();
    if (lower == QLatin1String("top-right") ||
        lower == QLatin1String("bottom-left") ||
        lower == QLatin1String("bottom-right")) {
        return lower;
    }
    return QStringLiteral("top-left");
}

inline QString normalizeThemeId(const QString& raw)
{
    const QString lower = raw.trimmed().toLower();
    if (lower == QLatin1String("crimson") ||
        lower == QLatin1String("luar") ||
        lower == QLatin1String("obsidian") ||
        lower == QLatin1String("ember") ||
        lower == QLatin1String("paper")) {
        return lower;
    }
    return QStringLiteral("sunset");
}

inline bool constantTimeEquals(const QByteArray& a, const QByteArray& b)
{
    if (a.size() != b.size()) {
        return false;
    }
    unsigned char diff = 0;
    for (int i = 0; i < a.size(); ++i) {
        diff |= static_cast<unsigned char>(a.at(i) ^ b.at(i));
    }
    return diff == 0;
}

inline bool isValidFourDigitPin(const QString& pin)
{
    if (pin.size() != 4) {
        return false;
    }
    for (int i = 0; i < 4; ++i) {
        const ushort ch = pin.at(i).unicode();
        if (ch < '0' || ch > '9') {
            return false;
        }
    }
    return true;
}

inline QString sanitizeDeviceName(const QString& raw)
{
    QString cleaned;
    cleaned.reserve(qMin(raw.size(), 48));
    for (int i = 0; i < raw.size() && cleaned.size() < 48; ++i) {
        const QChar ch = raw.at(i);
        if (ch.unicode() >= 0x20 && ch.unicode() != 0x7F) {
            cleaned.append(ch);
        }
    }
    cleaned = cleaned.trimmed();
    return cleaned.isEmpty() ? QStringLiteral("Dispositivo Luar Play") : cleaned;
}

struct ParsedInvite
{
    bool valid = false;
    QString lanIp;
    QString tailscaleIp;
    QString vpnIp;
    QString wanHost;
    quint16 port = 0;
    QString token;
    QString name;
    QString error;
};

inline QString stripIpv6Brackets(const QString& value)
{
    QString trimmed = value.trimmed();
    if (trimmed.startsWith(QLatin1Char('[')) && trimmed.endsWith(QLatin1Char(']')) && trimmed.size() > 2) {
        return trimmed.mid(1, trimmed.size() - 2);
    }
    return trimmed;
}

inline bool isValidIpLiteral(const QString& value)
{
    const QString cleaned = stripIpv6Brackets(value);
    return !cleaned.isEmpty() && !QHostAddress(cleaned).isNull();
}

inline bool isValidHostname(const QString& value)
{
    const QString trimmed = value.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 253 || !trimmed.contains(QLatin1Char('.'))) {
        return false;
    }
    const QStringList labels = trimmed.split(QLatin1Char('.'));
    if (labels.size() < 2) {
        return false;
    }
    static const QRegularExpression labelPattern(QStringLiteral("^[A-Za-z0-9](?:[A-Za-z0-9-]{0,61}[A-Za-z0-9])?$"));
    static const QRegularExpression numericTldPattern(QStringLiteral("^\\d+$"));
    for (const QString& label : labels) {
        if (!labelPattern.match(label).hasMatch()) {
            return false;
        }
    }
    return !numericTldPattern.match(labels.last()).hasMatch();
}

inline bool isValidExternalEndpoint(const QString& value)
{
    return isValidIpLiteral(value) || isValidHostname(value);
}

inline bool isSafeLaunchUri(const QString& uri)
{
    if (uri.isEmpty() || uri.size() > 1024) {
        return false;
    }
    for (int i = 0; i < uri.size(); ++i) {
        const ushort ch = uri.at(i).unicode();
        if (ch < 0x20 || ch == 0x7F ||
            ch == '"' || ch == '\'' || ch == '%' || ch == '^' || ch == '!' ||
            ch == '|' || ch == '<' || ch == '>' || ch == ';' || ch == '&' ||
            ch == '$' || ch == '`' || ch == '(' || ch == ')' || ch == '\\') {
            return false;
        }
    }
    return true;
}

inline bool isAllowedInvitePeerAddress(const QHostAddress& rawAddr, bool allowExternal)
{
    if (rawAddr.isNull()) {
        return false;
    }
    if (allowExternal) {
        return true;
    }

    bool ok = false;
    const quint32 ipv4Mapped = rawAddr.toIPv4Address(&ok);
    if (ok) {
        if ((ipv4Mapped & 0xFF000000U) == 0x00000000U || // 0.0.0.0/8
            ipv4Mapped == 0xFFFFFFFFU ||                 // broadcast
            (ipv4Mapped & 0xF0000000U) == 0xE0000000U || // 224.0.0.0/4 multicast
            (ipv4Mapped & 0xFFFF0000U) == 0xA9FE0000U || // 169.254.0.0/16 APIPA
            (ipv4Mapped & 0xFFFFFF00U) == 0xC0000200U || // TEST-NET-1
            (ipv4Mapped & 0xFFFFFF00U) == 0xC6336400U || // TEST-NET-2
            (ipv4Mapped & 0xFFFFFF00U) == 0xCB007100U) { // TEST-NET-3
            return false;
        }
        return (ipv4Mapped & 0xFF000000U) == 0x7F000000U || // 127.0.0.0/8 loopback
               (ipv4Mapped & 0xFF000000U) == 0x0A000000U || // 10.0.0.0/8
               (ipv4Mapped & 0xFFF00000U) == 0xAC100000U || // 172.16.0.0/12
               (ipv4Mapped & 0xFFFF0000U) == 0xC0A80000U || // 192.168.0.0/16
               (ipv4Mapped & 0xFFC00000U) == 0x64400000U;   // 100.64.0.0/10 Tailscale/CGNAT
    }

    if (rawAddr.protocol() == QAbstractSocket::IPv6Protocol) {
        const Q_IPV6ADDR bytes = rawAddr.toIPv6Address();
        bool allZero = true;
        for (int i = 0; i < 16; ++i) {
            if (bytes[i] != 0) {
                allZero = false;
                break;
            }
        }
        if (allZero || bytes[0] == 0xFF) {
            return false;
        }
        if (rawAddr.isLoopback()) {
            return true;
        }
        if (bytes[0] == 0xFE && (bytes[1] & 0xC0) == 0x80) { // fe80::/10
            return true;
        }
        if ((bytes[0] & 0xFE) == 0xFC) { // fc00::/7
            return true;
        }
    }
    return false;
}

inline ParsedInvite parseInviteUrl(const QString& rawInput)
{
    ParsedInvite result;
    const QString trimmed = rawInput.trimmed();
    const QUrl url(trimmed);
    if (!url.isValid() ||
        url.scheme().compare(QLatin1String("luar"), Qt::CaseInsensitive) != 0 ||
        url.host().compare(QLatin1String("pair"), Qt::CaseInsensitive) != 0) {
        result.error = QCoreApplication::translate(
            "SunshineHostManager",
            "Código de convite inválido. Deve começar por luar://pair?…");
        return result;
    }

    const QUrlQuery query(url);
    const QString token = query.queryItemValue(QStringLiteral("token"), QUrl::FullyDecoded).trimmed();
    static const QRegularExpression tokenPattern(QStringLiteral("^[A-Fa-f0-9]{16,64}$"));
    if (!tokenPattern.match(token).hasMatch()) {
        result.error = QCoreApplication::translate(
            "SunshineHostManager",
            "O token de segurança do convite é inválido.");
        return result;
    }

    bool portOk = false;
    const int portVal = query.queryItemValue(QStringLiteral("port"), QUrl::FullyDecoded).toInt(&portOk);
    if (!portOk || portVal < 1 || portVal > 65535) {
        result.error = QCoreApplication::translate(
            "SunshineHostManager",
            "A porta do convite é inválida.");
        return result;
    }

    const QString lan = stripIpv6Brackets(query.queryItemValue(QStringLiteral("lan"), QUrl::FullyDecoded));
    const QString ts = stripIpv6Brackets(query.queryItemValue(QStringLiteral("ts"), QUrl::FullyDecoded));
    const QString vpn = stripIpv6Brackets(query.queryItemValue(QStringLiteral("vpn"), QUrl::FullyDecoded));
    const QString wan = stripIpv6Brackets(query.queryItemValue(QStringLiteral("wan"), QUrl::FullyDecoded));
    const bool lanOk = isValidIpLiteral(lan);
    const bool tsOk = isValidIpLiteral(ts);
    const bool vpnOk = isValidIpLiteral(vpn);
    const bool wanOk = isValidExternalEndpoint(wan);
    if (!lanOk && !tsOk && !vpnOk && !wanOk) {
        result.error = QCoreApplication::translate(
            "SunshineHostManager",
            "O convite não contém nenhum endereço IP ou DDNS válido.");
        return result;
    }

    result.valid = true;
    result.lanIp = lanOk ? lan : QString();
    result.tailscaleIp = tsOk ? ts : QString();
    result.vpnIp = vpnOk ? vpn : QString();
    result.wanHost = wanOk ? wan : QString();
    result.port = static_cast<quint16>(portVal);
    result.token = token.toLower();
    result.name = sanitizeDeviceName(query.queryItemValue(QStringLiteral("name"), QUrl::FullyDecoded));
    return result;
}

} // namespace LuarUtils
