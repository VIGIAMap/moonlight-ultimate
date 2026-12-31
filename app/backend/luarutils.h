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
