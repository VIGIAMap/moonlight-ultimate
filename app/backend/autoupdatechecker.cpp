#include "autoupdatechecker.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSysInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QDebug>

AutoUpdateChecker::AutoUpdateChecker(QObject *parent) :
    QObject(parent),
    m_CurrentVersion(QStringLiteral(VERSION_STR)),
    m_Nam(new QNetworkAccessManager(this))
{
    m_Nam->setStrictTransportSecurityEnabled(true);
    m_Nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
    connect(m_Nam, &QNetworkAccessManager::finished,
            this, &AutoUpdateChecker::handleUpdateCheckRequestFinished);
    parseStringToVersionQuad(m_CurrentVersion, m_CurrentVersionQuad);
}

void AutoUpdateChecker::start()
{
    if (m_CheckInProgress)
        return;

    m_CheckInProgress = true;
    const QUrl url(QStringLiteral("https://api.github.com/repos/VIGIAMap/moonlight-ultimate/releases/latest"));
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setRawHeader("User-Agent", "Moonlight-Ultimate-UpdateChecker");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setAttribute(QNetworkRequest::Http2AllowedAttribute, true);
#else
    request.setAttribute(QNetworkRequest::HTTP2AllowedAttribute, true);
#endif
    request.setTransferTimeout(15000);
    m_Nam->get(request);
}

void AutoUpdateChecker::parseStringToVersionQuad(QString string, QVector<int>& version)
{
    string = string.trimmed();
    if (string.startsWith(QLatin1Char('v'), Qt::CaseInsensitive))
        string.remove(0, 1);
    const QString numeric = string.section(QLatin1Char('-'), 0, 0).section(QLatin1Char('+'), 0, 0);
    const QStringList parts = numeric.split(QLatin1Char('.'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        bool ok = false;
        const int value = part.toInt(&ok);
        if (!ok) {
            version.clear();
            return;
        }
        version.append(value);
    }
}

int AutoUpdateChecker::compareVersion(const QVector<int>& version1, const QVector<int>& version2) const
{
    const int count = qMax(version1.count(), version2.count());
    for (int i = 0; i < count; ++i) {
        const int left = i < version1.count() ? version1[i] : 0;
        const int right = i < version2.count() ? version2[i] : 0;
        if (left < right) return -1;
        if (left > right) return 1;
    }
    return 0;
}

void AutoUpdateChecker::handleUpdateCheckRequestFinished(QNetworkReply* reply)
{
    m_CheckInProgress = false;
    const QNetworkReply::NetworkError networkError = reply->error();
    const QString networkErrorText = reply->errorString();

    if (networkError != QNetworkReply::NoError) {
        emit onUpdateCheckFinished(false, QString(), QString(), networkErrorText);
        reply->deleteLater();
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
    reply->deleteLater();

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("Resposta inválida da API do GitHub."));
        return;
    }

    const QJsonObject release = document.object();
    if (release.value(QStringLiteral("draft")).toBool() ||
        release.value(QStringLiteral("prerelease")).toBool()) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("A API não devolveu uma release estável."));
        return;
    }

    const QString latestVersion = release.value(QStringLiteral("tag_name")).toString();
    const QString releaseUrl = release.value(QStringLiteral("html_url")).toString();
    QVector<int> latestVersionQuad;
    parseStringToVersionQuad(latestVersion, latestVersionQuad);

    if (latestVersionQuad.isEmpty() || !QUrl(releaseUrl).isValid() ||
        QUrl(releaseUrl).scheme() != QStringLiteral("https")) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("Release sem versão ou endereço HTTPS válido."));
        return;
    }

    const bool available = compareVersion(m_CurrentVersionQuad, latestVersionQuad) < 0;
    emit onUpdateCheckFinished(available, latestVersion, releaseUrl, QString());
    if (available) {
        emit onUpdateAvailable(latestVersion, releaseUrl);

        // Only advertise a package when the release contains the exact
        // architecture-specific asset and GitHub provides a SHA-256 digest.
        QString architecture = QSysInfo::buildCpuArchitecture().toLower();
        QString assetName;
        if (architecture == QStringLiteral("x86_64") ||
            architecture == QStringLiteral("amd64")) {
            assetName = QStringLiteral("MoonlightUltimate-win-x64.zip");
        } else if (architecture == QStringLiteral("arm64") ||
                   architecture == QStringLiteral("aarch64")) {
            assetName = QStringLiteral("MoonlightUltimate-win-arm64.zip");
        }

        const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
        for (const QJsonValue& value : assets) {
            if (!value.isObject())
                continue;
            const QJsonObject asset = value.toObject();
            if (asset.value(QStringLiteral("name")).toString() != assetName)
                continue;

            const QString downloadUrl = asset.value(QStringLiteral("browser_download_url")).toString();
            QString digest = asset.value(QStringLiteral("digest")).toString();
            if (digest.startsWith(QStringLiteral("sha256:"), Qt::CaseInsensitive))
                digest.remove(0, 7);

            const QUrl assetUrl(downloadUrl);
            if (!assetName.isEmpty() && digest.size() == 64 &&
                QRegularExpression(QStringLiteral("^[A-Fa-f0-9]{64}$")).match(digest).hasMatch() &&
                assetUrl.isValid() && assetUrl.scheme() == QStringLiteral("https")) {
                emit onUpdatePackageAvailable(latestVersion, assetName, downloadUrl, digest.toLower());
            }
            break;
        }
    }
}
