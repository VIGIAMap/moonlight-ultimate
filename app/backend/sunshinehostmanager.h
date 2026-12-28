#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class SunshineHostManager : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool installed READ isInstalled NOTIFY installedChanged)
    Q_PROPERTY(bool running READ isRunning NOTIFY runningChanged)
    Q_PROPERTY(bool webUiReachable READ isWebUiReachable NOTIFY webUiReachableChanged)
    Q_PROPERTY(bool busy READ isBusy NOTIFY busyChanged)
    Q_PROPERTY(QString executablePath READ executablePath NOTIFY executablePathChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(QString localIp READ localIp NOTIFY localIpChanged)
    Q_PROPERTY(QStringList localIps READ localIps NOTIFY localIpsChanged)
    Q_PROPERTY(QString tailscaleIp READ tailscaleIp NOTIFY tailscaleIpChanged)

public:
    explicit SunshineHostManager(QObject* parent = nullptr);

    bool isInstalled() const { return m_installed; }
    bool isRunning() const { return m_running; }
    bool isWebUiReachable() const { return m_webUiReachable; }
    bool isBusy() const { return m_busy; }
    QString executablePath() const { return m_executablePath; }
    QString statusText() const { return m_statusText; }
    QString localIp() const { return m_localIp; }
    QStringList localIps() const { return m_localIps; }
    QString tailscaleIp() const { return m_tailscaleIp; }

    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void startHost();
    Q_INVOKABLE void stopHost();
    Q_INVOKABLE void openWebUi();
    Q_INVOKABLE void openInstallPage();
    Q_INVOKABLE void openTailscalePage();
    Q_INVOKABLE void openSupportPage();
    Q_INVOKABLE void copyText(const QString& text);

signals:
    void installedChanged();
    void runningChanged();
    void webUiReachableChanged();
    void busyChanged();
    void executablePathChanged();
    void statusTextChanged();
    void localIpChanged();
    void localIpsChanged();
    void tailscaleIpChanged();

private:
    QString detectExecutable() const;
    void refreshNetworkAddresses();
    void probeLocalPorts();
    void finalizeProbeIfReady();
    void setStatusText(const QString& text);
    void setBusy(bool busy);

    bool m_installed = false;
    bool m_running = false;
    bool m_webUiReachable = false;
    bool m_busy = false;
    QString m_executablePath;
    QString m_statusText;
    QString m_localIp;
    QStringList m_localIps;
    QString m_tailscaleIp;

    bool m_probeHostDone = true;
    bool m_probeWebDone = true;
    bool m_probeHostOk = false;
    bool m_probeWebOk = false;
    int m_probeGeneration = 0;
};
