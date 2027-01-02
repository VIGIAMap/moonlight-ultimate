#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QVersionNumber>
#include <QCryptographicHash>
#include <QSaveFile>

class QNetworkReply;

class AutoUpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit AutoUpdateChecker(QObject *parent = nullptr);

    // Checks the latest stable GitHub Release for this repository.
    // Safe to call more than once; concurrent requests are ignored.
    Q_INVOKABLE void start();
    Q_INVOKABLE void downloadPackage(const QString& url, const QString& expectedSha256, const QString& assetName);
    Q_INVOKABLE bool installDownloadedPackage(const QString& packagePath,
                                              const QString& expectedSha256,
                                              bool installSunshine = false,
                                              bool autoConfigSunshine = false,
                                              bool installTailscale = false);

signals:
    void onUpdateAvailable(QString newVersion, QString url);
    void onUpdateCheckFinished(bool updateAvailable, QString latestVersion, QString releaseUrl, QString error);
    void onUpdatePackageAvailable(QString version, QString assetName, QString downloadUrl, QString sha256);
    void onUpdateDownloadFinished(bool success, QString packagePath, QString error);
    void onUpdateInstallStarted();
    void onUpdateInstallFailed(QString error);

private slots:
    void handleUpdateCheckRequestFinished();
    void handlePackageReadyRead();
    void handlePackageDownloadFinished();

private:
    QVersionNumber m_CurrentVersion;
    QNetworkAccessManager* m_Nam;
    bool m_CheckInProgress = false;
    QNetworkReply* m_DownloadReply = nullptr;
    QSaveFile* m_DownloadFile = nullptr;
    QCryptographicHash* m_DownloadHash = nullptr;
    QString m_ExpectedSha256;
    QString m_DownloadPath;
    qint64 m_DownloadedBytes = 0;
};
