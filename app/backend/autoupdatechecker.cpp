#include "autoupdatechecker.h"
#include "luarversionutils.h"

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
#include <QStringList>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

#ifdef Q_OS_WIN
bool isDirectoryWritable(const QString& dirPath)
{
    const QString probePath = QDir(dirPath).filePath(
        QStringLiteral(".luarplay-write-test-%1.tmp").arg(QCoreApplication::applicationPid()));
    QFile probe(probePath);
    if (!probe.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        return false;
    }
    const bool wrote = (probe.write("1", 1) == 1);
    probe.close();
    QFile::remove(probePath);
    return wrote;
}

QString quoteWindowsArgument(const QString& arg)
{
    if (!arg.isEmpty() && !arg.contains(QLatin1Char(' ')) &&
        !arg.contains(QLatin1Char('\t')) && !arg.contains(QLatin1Char('"'))) {
        return arg;
    }
    QString out;
    out.reserve(arg.size() + 8);
    out.append(QLatin1Char('"'));
    int backslashes = 0;
    for (int i = 0; i < arg.size(); ++i) {
        const QChar ch = arg.at(i);
        if (ch == QLatin1Char('\\')) {
            ++backslashes;
        } else if (ch == QLatin1Char('"')) {
            out.append(QString(backslashes * 2 + 1, QLatin1Char('\\')));
            out.append(QLatin1Char('"'));
            backslashes = 0;
        } else {
            if (backslashes > 0) {
                out.append(QString(backslashes, QLatin1Char('\\')));
                backslashes = 0;
            }
            out.append(ch);
        }
    }
    if (backslashes > 0) {
        out.append(QString(backslashes * 2, QLatin1Char('\\')));
    }
    out.append(QLatin1Char('"'));
    return out;
}

QString resolvePowerShellPath()
{
    const QString systemRoot = qEnvironmentVariable("SystemRoot");
    if (!systemRoot.isEmpty()) {
        const QString full = QDir::toNativeSeparators(
            QDir::cleanPath(systemRoot + QStringLiteral("/System32/WindowsPowerShell/v1.0/powershell.exe")));
        if (QFileInfo::exists(full)) {
            return full;
        }
    }
    return QStringLiteral("powershell.exe");
}
#endif

} // namespace

AutoUpdateChecker::AutoUpdateChecker(QObject *parent) :
    QObject(parent),
    m_CurrentVersion(LuarVersionUtils::parseVersionNumber(QStringLiteral(VERSION_STR))),
    m_Nam(new QNetworkAccessManager(this))
{
    m_Nam->setStrictTransportSecurityEnabled(true);
    m_Nam->setRedirectPolicy(QNetworkRequest::NoLessSafeRedirectPolicy);

    // Should at least have a 1.0-style version number
    Q_ASSERT(m_CurrentVersion.segmentCount() > 1);
}

void AutoUpdateChecker::start()
{
    if (m_CheckInProgress)
        return;

    m_CheckInProgress = true;
    // Fetch recent releases and ignore Android tags (android-*) so Desktop
    // Luar Play only compares against Desktop releases.
    const QUrl url(QStringLiteral("https://api.github.com/repos/VIGIAMap/moonlight-ultimate/releases?per_page=50"));
    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/vnd.github+json");
    request.setRawHeader("X-GitHub-Api-Version", "2022-11-28");
    request.setRawHeader("User-Agent", "LuarPlay-UpdateChecker");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(15000);
#endif
    QNetworkReply* reply = m_Nam->get(request);
    connect(reply, &QNetworkReply::finished, this, &AutoUpdateChecker::handleUpdateCheckRequestFinished);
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
    if (parseError.error != QJsonParseError::NoError || !document.isArray()) {
        emit onUpdateCheckFinished(false, QString(), QString(), QStringLiteral("Invalid GitHub API response."));
        return;
    }

    const QString currentVersionRaw = QStringLiteral(VERSION_STR);
    const int currentSuffix = LuarVersionUtils::extractBuildSuffix(currentVersionRaw);

    QJsonObject selectedRelease;
    QString latestVersion;
    QString releaseUrl;
    QVersionNumber latestVersionNumber;
    int latestSuffix = 0;

    const QJsonArray releases = document.array();
    for (const QJsonValue& item : releases) {
        if (!item.isObject())
            continue;
        const QJsonObject rel = item.toObject();
        if (rel.value(QStringLiteral("draft")).toBool() ||
            rel.value(QStringLiteral("prerelease")).toBool()) {
            continue;
        }
        const QString tag = rel.value(QStringLiteral("tag_name")).toString().trimmed();
        if (!LuarVersionUtils::isDesktopReleaseTag(tag)) {
            continue;
        }
        const QVersionNumber parsed = LuarVersionUtils::parseVersionNumber(tag);
        const QUrl pageUrl(rel.value(QStringLiteral("html_url")).toString());
        if (parsed.isNull() || !LuarVersionUtils::isAllowedGitHubUpdateUrl(pageUrl)) {
            continue;
        }
        const int suffix = LuarVersionUtils::extractBuildSuffix(tag);

        if (selectedRelease.isEmpty() ||
            LuarVersionUtils::isNewerRelease(latestVersionNumber, latestSuffix, parsed, suffix)) {
            selectedRelease = rel;
            latestVersion = tag;
            releaseUrl = pageUrl.toString();
            latestVersionNumber = parsed;
            latestSuffix = suffix;
        }
    }

    if (selectedRelease.isEmpty()) {
        emit onUpdateCheckFinished(false, QString(), QString(), QString());
        return;
    }

    const bool available = LuarVersionUtils::isNewerRelease(m_CurrentVersion, currentSuffix,
                                                            latestVersionNumber, latestSuffix);
    emit onUpdateCheckFinished(available, latestVersion, releaseUrl, QString());
    if (!available)
        return;
    emit onUpdateAvailable(latestVersion, releaseUrl);

    QStringList candidateAssetNames;
    const QString architecture = QSysInfo::buildCpuArchitecture().toLower();
    if (architecture == QStringLiteral("x86_64") || architecture == QStringLiteral("amd64")) {
        candidateAssetNames << QStringLiteral("LuarPlay-win-x64.zip")
                            << QStringLiteral("MoonlightUltimate-win-x64.zip");
    } else if (architecture == QStringLiteral("arm64") || architecture == QStringLiteral("aarch64")) {
        candidateAssetNames << QStringLiteral("LuarPlay-win-arm64.zip")
                            << QStringLiteral("MoonlightUltimate-win-arm64.zip");
    }

    const QJsonArray assets = selectedRelease.value(QStringLiteral("assets")).toArray();
    for (const QString& candidateName : candidateAssetNames) {
        bool found = false;
        for (const QJsonValue& value : assets) {
            if (!value.isObject())
                continue;
            const QJsonObject asset = value.toObject();
            if (asset.value(QStringLiteral("name")).toString() != candidateName)
                continue;
            const QString downloadUrl = asset.value(QStringLiteral("browser_download_url")).toString();
            QString digest = asset.value(QStringLiteral("digest")).toString();
            if (digest.startsWith(QStringLiteral("sha256:"), Qt::CaseInsensitive))
                digest.remove(0, 7);
            const QUrl assetUrl(downloadUrl);
            if (LuarVersionUtils::isValidSha256Hex(digest) &&
                LuarVersionUtils::isAllowedGitHubUpdateUrl(assetUrl)) {
                emit onUpdatePackageAvailable(latestVersion, candidateName, downloadUrl, digest.toLower());
                found = true;
            }
            break;
        }
        if (found)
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
    const bool knownAsset = LuarVersionUtils::isKnownDesktopWindowsAsset(assetName);
    if (!LuarVersionUtils::isAllowedGitHubUpdateUrl(downloadUrl) ||
        !LuarVersionUtils::isValidSha256Hex(expectedSha256) || !knownAsset) {
        emit onUpdateDownloadFinished(false, QString(), QStringLiteral("Invalid update package metadata."));
        return;
    }

    const QString tempDirectory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (tempDirectory.isEmpty()) {
        emit onUpdateDownloadFinished(false, QString(), QStringLiteral("Temporary directory unavailable."));
        return;
    }
    m_DownloadPath = QDir(tempDirectory).filePath(QStringLiteral("LuarPlay-") + assetName);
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
    request.setRawHeader("User-Agent", "LuarPlay-Updater");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(120000);
#endif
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
                                                  const QString& expectedSha256,
                                                  bool installSunshine,
                                                  bool autoConfigSunshine,
                                                  bool installTailscale)
{
#ifndef Q_OS_WIN
    Q_UNUSED(packagePath);
    Q_UNUSED(expectedSha256);
    Q_UNUSED(installSunshine);
    Q_UNUSED(autoConfigSunshine);
    Q_UNUSED(installTailscale);
    emit onUpdateInstallFailed(QStringLiteral("Automatic installation is currently supported only on Windows."));
    return false;
#else
    if (!LuarVersionUtils::isValidSha256Hex(expectedSha256) ||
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
        .filePath(QStringLiteral("LuarPlay-update-%1.ps1").arg(QCoreApplication::applicationPid()));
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

    const bool wantsCompanions = installSunshine || autoConfigSunshine || installTailscale;
    QString companionPath;
    if (wantsCompanions) {
        QFile companionRes(QStringLiteral(":/scripts/setup-companions.ps1"));
        if (!companionRes.open(QIODevice::ReadOnly)) {
            QFile::remove(helperPath);
            emit onUpdateInstallFailed(QStringLiteral("Companion setup script is missing from application resources."));
            return false;
        }
        companionPath = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
            .filePath(QStringLiteral("LuarPlay-companions-%1.ps1").arg(QCoreApplication::applicationPid()));
        QSaveFile companionFile(companionPath);
        const QByteArray companionData = companionRes.readAll();
        if (!companionFile.open(QIODevice::WriteOnly) ||
            companionFile.write(companionData) != companionData.size() ||
            !companionFile.commit()) {
            QFile::remove(helperPath);
            emit onUpdateInstallFailed(QStringLiteral("Could not stage the Sunshine/Tailscale setup helper."));
            return false;
        }
    }

    const QString installDirectory = QDir::toNativeSeparators(QDir::cleanPath(QCoreApplication::applicationDirPath()));
    const QString nativePackagePath = QDir::toNativeSeparators(QFileInfo(packagePath).absoluteFilePath());
    const QString nativeHelperPath = QDir::toNativeSeparators(QFileInfo(helperPath).absoluteFilePath());
    const QString nativeTempDir = QDir::toNativeSeparators(QDir::cleanPath(QDir::tempPath()));
    const QString processId = QString::number(QCoreApplication::applicationPid());
    const QString psExe = resolvePowerShellPath();
    QStringList arguments = {
        QStringLiteral("-NoProfile"),
        QStringLiteral("-NonInteractive"),
        QStringLiteral("-WindowStyle"),
        QStringLiteral("Hidden"),
        QStringLiteral("-ExecutionPolicy"),
        QStringLiteral("Bypass"),
        QStringLiteral("-File"),
        nativeHelperPath,
        QStringLiteral("-PackagePath"),
        nativePackagePath,
        QStringLiteral("-ExpectedSha256"),
        expectedSha256,
        QStringLiteral("-InstallDirectory"),
        installDirectory,
        QStringLiteral("-ProcessId"),
        processId
    };
    if (wantsCompanions) {
        arguments << QStringLiteral("-CompanionScriptPath")
                  << QDir::toNativeSeparators(QFileInfo(companionPath).absoluteFilePath());
        if (installSunshine) {
            arguments << QStringLiteral("-InstallSunshine");
        }
        if (autoConfigSunshine) {
            arguments << QStringLiteral("-AutoConfigSunshine");
        }
        if (installTailscale) {
            arguments << QStringLiteral("-InstallTailscale");
        }
    }

    const bool needsElevation = wantsCompanions || !isDirectoryWritable(installDirectory);
    if (!needsElevation) {
        qint64 helperProcessId = 0;
        const bool started = QProcess::startDetached(psExe, arguments, nativeTempDir, &helperProcessId);
        if (!started) {
            QFile::remove(helperPath);
            if (!companionPath.isEmpty()) {
                QFile::remove(companionPath);
            }
            emit onUpdateInstallFailed(tr("Não foi possível iniciar o atualizador do Windows."));
            return false;
        }
    } else {
        QStringList quotedArgs;
        quotedArgs.reserve(arguments.size());
        for (const QString& arg : arguments) {
            quotedArgs.append(quoteWindowsArgument(arg));
        }
        const QString params = quotedArgs.join(QLatin1Char(' '));
        const std::wstring psExeW = psExe.toStdWString();
        const std::wstring paramsW = params.toStdWString();
        const std::wstring tempDirW = nativeTempDir.toStdWString();

        SHELLEXECUTEINFOW sei;
        ZeroMemory(&sei, sizeof(sei));
        sei.cbSize = sizeof(sei);
        sei.fMask = SEE_MASK_NOCLOSEPROCESS;
        sei.hwnd = nullptr;
        sei.lpVerb = L"runas";
        sei.lpFile = psExeW.c_str();
        sei.lpParameters = paramsW.c_str();
        sei.lpDirectory = tempDirW.c_str();
        sei.nShow = SW_HIDE;

        if (!ShellExecuteExW(&sei)) {
            const DWORD err = GetLastError();
            QFile::remove(helperPath);
            if (!companionPath.isEmpty()) {
                QFile::remove(companionPath);
            }
            if (err == ERROR_CANCELLED) {
                emit onUpdateInstallFailed(
                    tr("Atualização cancelada: é necessária permissão de Administrador para atualizar."));
            } else {
                emit onUpdateInstallFailed(
                    tr("Não foi possível iniciar o atualizador com privilégios de Administrador (erro %1).").arg(err));
            }
            return false;
        }
        if (sei.hProcess) {
            CloseHandle(sei.hProcess);
        }
    }

    emit onUpdateInstallStarted();
    QCoreApplication::quit();
    return true;
#endif
}
