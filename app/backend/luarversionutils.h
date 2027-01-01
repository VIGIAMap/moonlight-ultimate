#pragma once

#include <QRegularExpression>
#include <QString>
#include <QUrl>
#include <QVersionNumber>

namespace LuarVersionUtils {

// Normalizes release tags ("v6.2.0", "v6.2.0-ultimate.1", "6.2.0-luar.2+build")
// to the numeric version quad before parsing, mirroring upstream's QVersionNumber usage.
inline QVersionNumber parseVersionNumber(QString string)
{
    string = string.trimmed();
    if (string.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        string.remove(0, 1);
    const QString numeric = string.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('+'), 0, 0);
    return QVersionNumber::fromString(numeric);
}

inline int extractBuildSuffix(QString string)
{
    string = string.trimmed();
    static const QRegularExpression re(QStringLiteral("-(?:ultimate|luar)\\.(\\d+)"),
                                       QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(string);
    if (match.hasMatch())
        return match.captured(1).toInt();
    return 0;
}

inline bool isKnownDesktopWindowsAsset(const QString& assetName)
{
    return assetName == QStringLiteral("LuarPlay-win-x64.zip") ||
           assetName == QStringLiteral("LuarPlay-win-arm64.zip") ||
           assetName == QStringLiteral("MoonlightUltimate-win-x64.zip") ||
           assetName == QStringLiteral("MoonlightUltimate-win-arm64.zip");
}

inline bool isNewerRelease(const QVersionNumber& currentBase, int currentSuffix,
                           const QVersionNumber& latestBase, int latestSuffix)
{
    const int baseCmp = QVersionNumber::compare(currentBase.normalized(),
                                                latestBase.normalized());
    if (baseCmp < 0)
        return true;
    if (baseCmp > 0)
        return false;
    return currentSuffix < latestSuffix;
}

inline bool isValidSha256Hex(const QString& value)
{
    static const QRegularExpression digestPattern(QStringLiteral("^[A-Fa-f0-9]{64}$"));
    return digestPattern.match(value).hasMatch();
}

inline bool isDesktopReleaseTag(const QString& tag)
{
    const QString trimmed = tag.trimmed();
    return !trimmed.isEmpty() && !trimmed.startsWith(QLatin1String("android-"), Qt::CaseInsensitive);
}

inline bool isAllowedGitHubUpdateUrl(const QUrl& url)
{
    if (!url.isValid() || url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) != 0) {
        return false;
    }
    const QString host = url.host().toLower();
    return host == QLatin1String("github.com") ||
           host == QLatin1String("objects.githubusercontent.com") ||
           host == QLatin1String("release-assets.githubusercontent.com") ||
           host == QLatin1String("codeload.github.com");
}

} // namespace LuarVersionUtils
