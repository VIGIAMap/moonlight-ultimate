#pragma once

#include <QMetaObject>
#include <QObject>
#include <QPointer>
#include <QSharedPointer>
#include <QString>
#include <QStringList>
#include <QVariantList>

class ComputerManager;
class NvComputer;
class QNetworkAccessManager;
class QNetworkReply;
class QNetworkRequest;
class QTcpServer;
class QTcpSocket;
class QTimer;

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
    Q_PROPERTY(QString vpnIp READ vpnIp NOTIFY vpnIpChanged)
    Q_PROPERTY(QString publicIp READ publicIp NOTIFY publicIpChanged)
    Q_PROPERTY(bool publicIpBusy READ isPublicIpBusy NOTIFY publicIpBusyChanged)
    Q_PROPERTY(QString customExternalHost READ customExternalHost WRITE setCustomExternalHost NOTIFY customExternalHostChanged)
    Q_PROPERTY(bool includeExternalInInvite READ includeExternalInInvite WRITE setIncludeExternalInInvite NOTIFY includeExternalInInviteChanged)

    Q_PROPERTY(QString pinFeedback READ pinFeedback NOTIFY pinFeedbackChanged)
    Q_PROPERTY(bool pinBusy READ isPinBusy NOTIFY pinBusyChanged)
    Q_PROPERTY(QVariantList hostApps READ hostApps NOTIFY hostAppsChanged)
    Q_PROPERTY(QString appsFeedback READ appsFeedback NOTIFY appsFeedbackChanged)
    Q_PROPERTY(bool appsBusy READ isAppsBusy NOTIFY appsBusyChanged)
    Q_PROPERTY(QString syncFeedback READ syncFeedback NOTIFY syncFeedbackChanged)
    Q_PROPERTY(bool syncBusy READ isSyncBusy NOTIFY syncBusyChanged)

    // Secure local credentials (Windows DPAPI persistent, RAM-only elsewhere)
    Q_PROPERTY(bool hasSavedCredentials READ hasSavedCredentials NOTIFY savedCredentialsChanged)
    Q_PROPERTY(bool savedCredentialsPersistent READ savedCredentialsPersistent CONSTANT)
    Q_PROPERTY(QString savedUsername READ savedUsername NOTIFY savedCredentialsChanged)

    // Parsec-style 1-click invite server (Host side)
    Q_PROPERTY(bool inviteActive READ isInviteActive NOTIFY inviteChanged)
    Q_PROPERTY(QString inviteCode READ inviteCode NOTIFY inviteChanged)
    Q_PROPERTY(int inviteRemainingSeconds READ inviteRemainingSeconds NOTIFY inviteChanged)
    Q_PROPERTY(bool inviteHasTailscale READ inviteHasTailscale NOTIFY inviteChanged)
    Q_PROPERTY(QString inviteScopeSummary READ inviteScopeSummary NOTIFY inviteChanged)
    Q_PROPERTY(QString inviteFeedback READ inviteFeedback NOTIFY inviteFeedbackChanged)

    Q_PROPERTY(bool hasPendingPairRequest READ hasPendingPairRequest NOTIFY pendingPairChanged)
    Q_PROPERTY(QString pendingPairClientName READ pendingPairClientName NOTIFY pendingPairChanged)
    Q_PROPERTY(QString pendingPairFeedback READ pendingPairFeedback NOTIFY pendingPairChanged)
    Q_PROPERTY(bool pendingPairBusy READ isPendingPairBusy NOTIFY pendingPairChanged)

    // Parsec-style 1-click join invite (Client side)
    Q_PROPERTY(bool joinBusy READ isJoinBusy NOTIFY joinStateChanged)
    Q_PROPERTY(QString joinStatusText READ joinStatusText NOTIFY joinStateChanged)
    Q_PROPERTY(bool joinSucceeded READ joinSucceeded NOTIFY joinStateChanged)

    // Unified 14-token design system, What's New, and safe diagnostics
    Q_PROPERTY(QString themeId READ themeId WRITE setThemeId NOTIFY themeIdChanged)
    Q_PROPERTY(bool hasUnseenWhatsNew READ hasUnseenWhatsNew NOTIFY whatsNewChanged)
    Q_PROPERTY(QString profileFeedback READ profileFeedback NOTIFY profileFeedbackChanged)

    // Network & Firewall diagnostics + clean Host recovery
    Q_PROPERTY(QString firewallStatusText READ firewallStatusText NOTIFY firewallStateChanged)
    Q_PROPERTY(bool firewallReady READ isFirewallReady NOTIFY firewallStateChanged)
    Q_PROPERTY(bool firewallBusy READ isFirewallBusy NOTIFY firewallStateChanged)
    Q_PROPERTY(QString internetAdviceText READ internetAdviceText NOTIFY firewallStateChanged)
    Q_PROPERTY(QString hostActionFeedback READ hostActionFeedback NOTIFY hostActionFeedbackChanged)

    // Optional Sunshine / Tailscale installer & auto-config assistant (always latest version)
    Q_PROPERTY(bool tailscaleInstalled READ isTailscaleInstalled NOTIFY companionStateChanged)
    Q_PROPERTY(bool companionBusy READ isCompanionBusy NOTIFY companionStateChanged)
    Q_PROPERTY(QString companionStatusText READ companionStatusText NOTIFY companionStateChanged)

public:
    explicit SunshineHostManager(QObject* parent = nullptr);
    ~SunshineHostManager() override;

    bool isInstalled() const { return m_installed; }
    bool isRunning() const { return m_running; }
    bool isWebUiReachable() const { return m_webUiReachable; }
    bool isBusy() const { return m_busy; }
    QString executablePath() const { return m_executablePath; }
    QString statusText() const { return m_statusText; }
    QString localIp() const { return m_localIp; }
    QStringList localIps() const { return m_localIps; }
    QString tailscaleIp() const { return m_tailscaleIp; }
    QString vpnIp() const { return m_vpnIp; }
    QString publicIp() const { return m_publicIp; }
    bool isPublicIpBusy() const { return m_publicIpBusy; }
    QString customExternalHost() const { return m_customExternalHost; }
    void setCustomExternalHost(const QString& host);
    bool includeExternalInInvite() const { return m_includeExternalInInvite; }
    void setIncludeExternalInInvite(bool include);

    QString pinFeedback() const { return m_pinFeedback; }
    bool isPinBusy() const { return m_pinBusy; }
    QVariantList hostApps() const { return m_hostApps; }
    QString appsFeedback() const { return m_appsFeedback; }
    bool isAppsBusy() const { return m_appsBusy; }
    QString syncFeedback() const { return m_syncFeedback; }
    bool isSyncBusy() const { return m_syncBusy; }

    bool hasSavedCredentials() const { return !m_savedUsername.isEmpty() && !m_savedPassword.isEmpty(); }
    bool savedCredentialsPersistent() const;
    QString savedUsername() const { return m_savedUsername; }

    bool isInviteActive() const { return m_inviteActive; }
    QString inviteCode() const { return m_inviteCode; }
    int inviteRemainingSeconds() const { return m_inviteRemainingSeconds; }
    bool inviteHasTailscale() const { return m_inviteHasTailscale; }
    QString inviteScopeSummary() const { return m_inviteScopeSummary; }
    QString inviteFeedback() const { return m_inviteFeedback; }

    bool hasPendingPairRequest() const { return m_hasPendingPairRequest; }
    QString pendingPairClientName() const { return m_pendingPairClientName; }
    QString pendingPairFeedback() const { return m_pendingPairFeedback; }
    bool isPendingPairBusy() const { return m_pendingPairBusy; }

    bool isJoinBusy() const { return m_joinBusy; }
    QString joinStatusText() const { return m_joinStatusText; }
    bool joinSucceeded() const { return m_joinSucceeded; }

    QString themeId() const { return m_themeId; }
    void setThemeId(const QString& themeId);
    bool hasUnseenWhatsNew() const { return m_hasUnseenWhatsNew; }
    QString profileFeedback() const { return m_profileFeedback; }

    QString firewallStatusText() const { return m_firewallStatusText; }
    bool isFirewallReady() const { return m_firewallReady; }
    bool isFirewallBusy() const { return m_firewallBusy; }
    QString internetAdviceText() const { return m_internetAdviceText; }
    QString hostActionFeedback() const { return m_hostActionFeedback; }

    bool isTailscaleInstalled() const { return m_tailscaleInstalled; }
    bool isCompanionBusy() const { return m_companionBusy; }
    QString companionStatusText() const { return m_companionStatusText; }

    Q_INVOKABLE void markWhatsNewSeen();
    Q_INVOKABLE QString buildDiagnosticsReport() const;
    Q_INVOKABLE QString pickCoverImageFile();
    Q_INVOKABLE void setCustomAppCover(const QString& appName, const QString& imageFilePath);
    Q_INVOKABLE bool exportProfileBackup();
    Q_INVOKABLE bool importProfileBackup();

    Q_INVOKABLE void refreshStatus();
    Q_INVOKABLE void startHost();
    Q_INVOKABLE void stopHost();
    Q_INVOKABLE void restartHostClean();
    Q_INVOKABLE void terminateCurrentHostSession(const QString& username = QString(),
                                                 const QString& password = QString());
    Q_INVOKABLE void checkNetworkAndFirewall();
    Q_INVOKABLE void configureWindowsFirewall();
    Q_INVOKABLE void runCompanionSetup(bool installSunshine,
                                       bool autoConfigSunshine,
                                       bool installTailscale);
    Q_INVOKABLE bool saveCredentials(const QString& username, const QString& password);
    Q_INVOKABLE void clearSavedCredentials();
    Q_INVOKABLE void submitPin(const QString& pin, const QString& deviceName,
                               const QString& username, const QString& password);
    Q_INVOKABLE void fetchSunshineApps(const QString& username, const QString& password);
    Q_INVOKABLE void addSunshineApp(const QString& name, const QString& launchTarget,
                                    const QString& coverPath = QString(),
                                    const QString& source = QString());
    Q_INVOKABLE void syncGamesToSunshine(const QVariantList& games);
    Q_INVOKABLE void createInvite();
    Q_INVOKABLE void cancelInvite();
    Q_INVOKABLE void detectPublicIp();
    Q_INVOKABLE void approvePendingPair(const QString& username = QString(),
                                        const QString& password = QString(),
                                        bool rememberCredentials = false);
    Q_INVOKABLE void rejectPendingPair();
    Q_INVOKABLE void joinInvite(const QString& inviteCode, QObject* computerManagerObj);
    Q_INVOKABLE void cancelJoin();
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
    void vpnIpChanged();
    void publicIpChanged();
    void publicIpBusyChanged();
    void customExternalHostChanged();
    void includeExternalInInviteChanged();

    void pinFeedbackChanged();
    void pinBusyChanged();
    void hostAppsChanged();
    void appsFeedbackChanged();
    void appsBusyChanged();
    void syncFeedbackChanged();
    void syncBusyChanged();

    void savedCredentialsChanged();
    void inviteChanged();
    void inviteFeedbackChanged();
    void pendingPairChanged();
    void incomingPairRequest(const QString& clientName);
    void joinStateChanged();
    void themeIdChanged();
    void whatsNewChanged();
    void profileFeedbackChanged();
    void firewallStateChanged();
    void hostActionFeedbackChanged();
    void companionStateChanged();

private:
    QString detectExecutable() const;
    void refreshNetworkAddresses();
    void probeLocalPorts();
    void finalizeProbeIfReady();
    void setStatusText(const QString& text);
    void setBusy(bool busy);
    void setPinFeedback(const QString& text);
    void setPinBusy(bool busy);
    void setAppsFeedback(const QString& text);
    void setAppsBusy(bool busy);
    void setSyncFeedback(const QString& text);
    void setSyncBusy(bool busy);
    void setProfileFeedback(const QString& text);
    void setHostActionFeedback(const QString& text);
    void updateInternetAdvice();
    void postNextSunshineApp(const QVariantList& queue, int addedCount, int updatedCount, int skippedCount,
                             const QString& username, const QString& password);
    void setInviteFeedback(const QString& text);
    void setJoinState(bool busy, bool succeeded, const QString& statusText);

    void loadSavedCredentials();
    bool resolveCredentials(const QString& inputUser, const QString& inputPass,
                            QString& outUser, QString& outPass) const;

    void handleNewInviteConnection();
    void processInviteHttpData(QTcpSocket* socket, QByteArray& buffer);
    void sendHttpJsonResponse(QTcpSocket* socket, int statusCode,
                              const QByteArray& reason, const QByteArray& jsonBody);

    void startJoinWithTarget(const QString& targetHost, int generation);
    void beginJoinPairing(const QSharedPointer<NvComputer>& computer, int generation);
    void sendJoinPairRequest(const QString& targetHost, const QString& pin, int generation);
    void cleanupJoinSession();
    void fetchPublicIpFromUrl(const QUrl& url, const QUrl& fallbackUrl);

    QNetworkRequest createLocalApiRequest(const QString& path,
                                          const QString& username,
                                          const QString& password) const;
    void attachLocalSelfSignedSslHandler(QNetworkReply* reply);

    QNetworkAccessManager* m_nam = nullptr;
    bool m_installed = false;
    bool m_running = false;
    bool m_webUiReachable = false;
    bool m_busy = false;
    QString m_executablePath;
    QString m_statusText;
    QString m_localIp;
    QStringList m_localIps;
    QString m_tailscaleIp;
    QString m_vpnIp;
    QString m_publicIp;
    bool m_publicIpBusy = false;
    QString m_customExternalHost;
    bool m_includeExternalInInvite = false;

    QString m_pinFeedback;
    bool m_pinBusy = false;
    QVariantList m_hostApps;
    QString m_appsFeedback;
    bool m_appsBusy = false;
    QString m_syncFeedback;
    bool m_syncBusy = false;

    QString m_savedUsername;
    QString m_savedPassword;

    QTcpServer* m_inviteServer = nullptr;
    QTimer* m_inviteTimer = nullptr;
    bool m_inviteActive = false;
    QString m_inviteCode;
    QByteArray m_inviteToken;
    int m_inviteRemainingSeconds = 0;
    bool m_inviteHasTailscale = false;
    QString m_inviteScopeSummary;
    QString m_inviteFeedback;
    int m_inviteFailedAttempts = 0;

    bool m_hasPendingPairRequest = false;
    QString m_pendingPairPin;
    QString m_pendingPairClientName;
    QString m_pendingPairFeedback;
    bool m_pendingPairBusy = false;

    bool m_joinBusy = false;
    QString m_joinStatusText;
    bool m_joinSucceeded = false;
    QString m_themeId;
    bool m_hasUnseenWhatsNew = false;
    QString m_profileFeedback;
    QString m_firewallStatusText;
    bool m_firewallReady = false;
    bool m_firewallBusy = false;
    QString m_internetAdviceText;
    QString m_hostActionFeedback;
    bool m_tailscaleInstalled = false;
    bool m_companionBusy = false;
    QString m_companionStatusText;
    int m_joinGeneration = 0;
    QPointer<ComputerManager> m_joinCm;
    QString m_joinTargetHost;
    QString m_joinHostName;
    QString m_joinToken;
    quint16 m_joinInvitePort = 0;
    QString m_joinTargetUuid;
    QTimer* m_joinTimeoutTimer = nullptr;
    QMetaObject::Connection m_joinStateConn;
    QMetaObject::Connection m_joinAddConn;
    QMetaObject::Connection m_joinPairConn;

    bool m_probeHostDone = true;
    bool m_probeWebDone = true;
    bool m_probeHostOk = false;
    bool m_probeWebOk = false;
    int m_probeGeneration = 0;
};
