#include "autoupdatechecker.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QSysInfo>
#include <QRegularExpression>
#include <QUrl>
#include <QStandardPaths>
#include <QDir>
#include <QFileInfo>
#include <QDebug>
#include <QFile>
#include <QProcess>
#include <QCoreApplication>

AutoUpdateChecker::AutoUpdateChecker(QObject *parent) :
    QObject(parent),
    m_CurrentVersion(QStringLiteral(VERSION_STR)),
    m_Nam(new QNetworkAccessManager(this))
{
    m_Nam->setStrictTransportSecurityEnabled(true);
    m_Nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);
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
    request.setTransferTimeout(15000);
    QNetworkReply* reply = m_Nam->get(request);
    connect(reply, &QNetworkReply::finished, this, &AutoUpdateChecker::handleUpdateCheckRequestFinished);
}

void AutoUpdateChecker::parseStringToVersionQuad(QString string, QVector<int>& version)
{
    version.clear();
    string = string.trimmed();
    if (string.startsWith(QLatin1Char("v"), Qt::CaseInsensitive))
        string.remove(0, 1);
    const QString numeric = string.section(QLatin1Char("-"), 0, 0).section(QLatin1Char("+"), 0, 0);
    const QStringList parts = numeric.split(QLatin1Char("."), Qt::SkipEmptyParts);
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

void AutoUpdateChecker::handleUpdateCheckRequestFinished()
{
    QNetworkReply* reply = qobject_cast<QNetworkReply*>(sender());
    if (!reply)
        return;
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
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("Invalid GitHub API response."));
        return;
    }

    const QJsonObject release = document.object();
    if (release.value(QStringLiteral("draft")).toBool() || release.value(QStringLiteral("prerelease")).toBool()) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("GitHub did not return a stable release."));
        return;
    }

    const QString latestVersion = release.value(QStringLiteral("tag_name")).toString();
    const QString releaseUrl = release.value(QStringLiteral("html_url")).toString();
    QVector<int> latestVersionQuad;
    parseStringToVersionQuad(latestVersion, latestVersionQuad);
    const QUrl releasePage(releaseUrl);
    if (latestVersionQuad.isEmpty() || !releasePage.isValid() || releasePage.scheme() != QStringLiteral("https")) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("Release version or HTTPS URL is invalid."));
        return;
    }

    const bool available = compareVersion(m_CurrentVersionQuad, latestVersionQuad) < 0;
    emit onUpdateCheckFinished(available, latestVersion, releaseUrl, QString());
    if (!available)
        return;
    emit onUpdateAvailable(latestVersion, releaseUrl);

    QString assetName;
    const QString architecture = QSysInfo::buildCpuArchitecture().toLower();
    if (architecture == QStringLiteral("x86_64") || architecture == QStringLiteral("amd64"))
        assetName = QStringLiteral("MoonlightUltimate-win-x64.zip");
    else if (architecture == QStringLiteral("arm64") || architecture == QStringLiteral("aarch64"))
        assetName = QStringLiteral("MoonlightUltimate-win-arm64.zip");

    const QJsonArray assets = release.value(QStringLiteral("assets")).toArray();
    for (const QJsonValue& value : assets) {
        if (!value.isObject())
            continue;
        const QJsonObject asset = value.toObject();
        if (asset.value(QStringLiteral("name")).toString() != assetName || assetName.isEmpty())
            continue;
        const QString downloadUrl = asset.value(QStringLiteral("browser_download_url")).toString();
        QString digest = asset.value(QStringLiteral("digest")).toString();
        if (digest.startsWith(QStringLiteral("sha256:"), Qt::CaseInsensitive))
            digest.remove(0, 7);
        const QUrl assetUrl(downloadUrl);
        if (QRegularExpression(QStringLiteral("^[A-Fa-f0-9]{64}$")).match(digest).hasMatch() &&
            assetUrl.isValid() && assetUrl.scheme() == QStringLiteral("https")) {
            emit onUpdatePackageAvailable(latestVersion, assetName, downloadUrl, digest.toLower());
        }
        break;
    }
}

void AutoUpdateChecker::downloadPackage(const QString& url, const QString& expectedSha256, const QString& assetName)
{
    if (m_DownloadReply || m_DownloadFile || m_DownloadHash) {
        emit onUpdateDownloadFinished(false, QString(), QStringLiteral("A download is already in progress."));
        return;
    }
    const QUrl downloadUrl(url);
    const QRegularExpression digestPattern(QStringLiteral("^[A-Fa-f0-9]{64}$"));
    const bool knownAsset = assetName == QStringLiteral("MoonlightUltimate-win-x64.zip") ||
                            assetName == QStringLiteral("MoonlightUltimate-win-arm64.zip");
    if (!downloadUrl.isValid() || downloadUrl.scheme() != QStringLiteral("https") ||
        !digestPattern.match(expectedSha256).hasMatch() || !knownAsset) {
        emit onUpdateDownloadFinished(false, QString(), QStringLiteral("Invalid update package metadata."));
        return;
    }

    const QString tempDirectory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (tempDirectory.isEmpty()) {
        emit onUpdateDownloadFinished(false, QString(), QStringLiteral("Temporary directory unavailable."));
        return;
    }
    m_DownloadPath = QDir(tempDirectory).filePath(QStringLiteral("MoonlightUltimate-") + assetName);
    m_DownloadFile = new QSaveFile(m_DownloadPath, this);
    if (!m_DownloadFile->open(QIODevice::WriteOnly)) {
        const QString error = m_DownloadFile->errorString();
        delete m_DownloadFile;
        m_DownloadFile = nullptr;
        emit onUpdateDownloadFinished(false, QString(), error);
        return;
    }
    m_ExpectedSha256 = expectedSha256.toLower();
    m_DownloadHash = new QCryptographicHash(QCryptographicHash::Sha256);
    m_DownloadedBytes = 0;

    QNetworkRequest request(downloadUrl);
    request.setRawHeader("User-Agent", "Moonlight-Ultimate-Updater");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(120000);
    m_DownloadReply = m_Nam->get(request);
    connect(m_DownloadReply, &QNetworkReply::readyRead, this, &AutoUpdateChecker::handlePackageReadyRead);
    connect(m_DownloadReply, &QNetworkReply::finished, this, &AutoUpdateChecker::handlePackageDownloadFinished);
}

void AutoUpdateChecker::handlePackageReadyRead()
{
    if (!m_DownloadReply || !m_DownloadFile || !m_DownloadHash)
        return;
    const QByteArray data = m_DownloadReply->readAll();
    constexpr qint64 maximumPackageSize = 1024LL * 1024LL * 1024LL;
    if (data.size() > maximumPackageSize - m_DownloadedBytes) {
        m_DownloadReply->abort();
        return;
    }
    if (m_DownloadFile->write(data) != data.size()) {
        m_DownloadReply->abort();
        return;
    }
    m_DownloadHash->addData(data);
    m_DownloadedBytes += data.size();
}

void AutoUpdateChecker::handlePackageDownloadFinished()
{
    if (!m_DownloadReply)
        return;
    QNetworkReply* reply = m_DownloadReply;
    handlePackageReadyRead();
    const QString networkError = reply->error() == QNetworkReply::NoError ? QString() : reply->errorString();
    const QByteArray actualDigest = m_DownloadHash ? m_DownloadHash->result().toHex() : QByteArray();
    bool success = networkError.isEmpty() && m_DownloadFile && m_DownloadHash &&
                   actualDigest == m_ExpectedSha256.toLatin1() && m_DownloadedBytes > 0;
    QString error = networkError;
    if (error.isEmpty() && actualDigest != m_ExpectedSha256.toLatin1())
        error = QStringLiteral("SHA-256 verification failed. Package rejected.");
    if (error.isEmpty() && m_DownloadedBytes == 0)
        error = QStringLiteral("Downloaded package is empty.");
    if (success && !m_DownloadFile->commit()) {
        success = false;
        error = m_DownloadFile->errorString();
    }
    if (!success && m_DownloadFile)
        m_DownloadFile->cancelWriting();
    const QString path = success ? m_DownloadPath : QString();
    delete m_DownloadFile;
    m_DownloadFile = nullptr;
    delete m_DownloadHash;
    m_DownloadHash = nullptr;
    m_DownloadReply = nullptr;
    reply->deleteLater();
    emit onUpdateDownloadFinished(success, path, error);
}


bool AutoUpdateChecker::installDownloadedPackage(const QString& packagePath,
                                                  const QString& expectedSha256)
{
#ifndef Q_OS_WIN
    Q_UNUSED(packagePath);
    Q_UNUSED(expectedSha256);
    emit onUpdateInstallFailed(QStringLiteral("Automatic installation is currently supported only on Windows."));
    return false;
#else
    const QRegularExpression digestPattern(QStringLiteral("^[A-Fa-f0-9]{64}$"));
    if (!digestPattern.match(expectedSha256).hasMatch() ||
        !QFile::exists(packagePath) ||
        !QFileInfo(packagePath).isFile()) {
        emit onUpdateInstallFailed(QStringLiteral("Verified update package is missing or its digest is invalid."));
        return false;
    }

    QFile helperResource(QStringLiteral(":/scripts/update-windows.ps1"));
    if (!helperResource.open(QIODevice::ReadOnly)) {
        emit onUpdateInstallFailed(QStringLiteral("Windows update helper is missing from application resources."));
        return false;
    }

    const QString helperPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
        .filePath(QStringLiteral("MoonlightUltimate-update-%1.ps1").arg(QCoreApplication::applicationPid()));
    QSaveFile helperFile(helperPath);
    if (!helperFile.open(QIODevice::WriteOnly)) {
        emit onUpdateInstallFailed(helperFile.errorString());
        return false;
    }
    const QByteArray helperData = helperResource.readAll();
    if (helperFile.write(helperData) != helperData.size() || !helperFile.commit()) {
        emit onUpdateInstallFailed(QStringLiteral("Could not stage the Windows update helper."));
        return false;
    }

    const QString installDirectory = QCoreApplication::applicationDirPath();
    const QString processId = QString::number(QCoreApplication::applicationPid());
    const QStringList arguments = {
        QStringLiteral("-NoProfile"),
        QStringLiteral("-NonInteractive"),
        QStringLiteral("-ExecutionPolicy"),
        QStringLiteral("Bypass"),
        QStringLiteral("-File"),
        helperPath,
        QStringLiteral("-PackagePath"),
        QFileInfo(packagePath).absoluteFilePath(),
        QStringLiteral("-ExpectedSha256"),
        expectedSha256,
        QStringLiteral("-InstallDirectory"),
        installDirectory,
        QStringLiteral("-ProcessId"),
        processId
    };

    qint64 helperProcessId = 0;
    const bool started = QProcess::startDetached(
        QStringLiteral("powershell.exe"), arguments, QDir::tempPath(), &helperProcessId);
    if (!started) {
        QFile::remove(helperPath);
        emit onUpdateInstallFailed(QStringLiteral("Could not start the Windows update helper."));
        return false;
    }

    emit onUpdateInstallStarted();
    QCoreApplication::quit();
    return true;
#endif
}
