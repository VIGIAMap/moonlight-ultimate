#pragma once

#include <QObject>
#include <QNetworkAccessManager>
#include <QVector>

class QNetworkReply;

class AutoUpdateChecker : public QObject
{
    Q_OBJECT
public:
    explicit AutoUpdateChecker(QObject *parent = nullptr);

    // Checks the latest stable GitHub Release for this repository.
    // Safe to call more than once; concurrent requests are ignored.
    Q_INVOKABLE void start();

signals:
    void onUpdateAvailable(QString newVersion, QString url);
    void onUpdateCheckFinished(bool updateAvailable, QString latestVersion, QString releaseUrl, QString error);
    void onUpdatePackageAvailable(QString version, QString assetName, QString downloadUrl, QString sha256);

private slots:
    void handleUpdateCheckRequestFinished(QNetworkReply* reply);

private:
    void parseStringToVersionQuad(QString string, QVector<int>& version);
    int compareVersion(const QVector<int>& version1, const QVector<int>& version2) const;

    QVector<int> m_CurrentVersionQuad;
    QString m_CurrentVersion;
    QNetworkAccessManager* m_Nam;
    bool m_CheckInProgress = false;
};
