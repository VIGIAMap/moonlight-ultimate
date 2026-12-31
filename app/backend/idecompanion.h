#pragma once

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QSet>
#include <QSslCertificate>
#include <QSslKey>
#include <QString>
#include <QStringList>
#include <QVariantList>

class QTcpServer;
class QTcpSocket;

class IdeCompanion : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY stateChanged)
    Q_PROPERTY(bool listening READ isListening NOTIFY stateChanged)
    Q_PROPERTY(int port READ port CONSTANT)
    Q_PROPERTY(int protocolVersion READ protocolVersion CONSTANT)
    Q_PROPERTY(bool tlsEnabled READ isTlsEnabled NOTIFY stateChanged)
    Q_PROPERTY(QString certFingerprint READ certFingerprint NOTIFY stateChanged)
    Q_PROPERTY(QString certFingerprintShort READ certFingerprintShort NOTIFY stateChanged)
    Q_PROPERTY(bool pinStoredSecurely READ isPinStoredSecurely NOTIFY stateChanged)
    Q_PROPERTY(QString networkScope READ networkScope WRITE setNetworkScope NOTIFY stateChanged)
    Q_PROPERTY(bool allowLegacyPinAuth READ allowLegacyPinAuth WRITE setAllowLegacyPinAuth NOTIFY stateChanged)
    Q_PROPERTY(int activeSessionCount READ activeSessionCount NOTIFY stateChanged)
    Q_PROPERTY(QString pairingPin READ pairingPin NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QVariantList detectedIdes READ detectedIdes NOTIFY dataChanged)
    Q_PROPERTY(QVariantList openWindows READ openWindows NOTIFY dataChanged)

public:
    static constexpr quint16 kIdeCompanionPort = 47996;

    struct FocusOutcome
    {
        bool ok = false;
        QString errorCode;
    };

    struct LaunchOutcome
    {
        bool ok = false;
        QString action;
        QString hwnd;
        QString errorCode;
        QVariantList matchingWindows;
    };

    // Injectable OS backend for deterministic unit/integration testing.
    class IdeSystemBackend
    {
    public:
        virtual ~IdeSystemBackend() = default;
        virtual QVariantList scanInstalledIdes(const QSet<QString>& runningIdeIds,
                                               const QHash<QString, QString>& customPaths) const = 0;
        virtual QVariantList scanOpenWindows() const = 0;
        virtual FocusOutcome focusWindow(const QString& hwndDecimal,
                                         const QVariantList& currentWindows) = 0;
        virtual bool launchExecutable(const QString& exePath,
                                      const QStringList& args) = 0;
    };

    explicit IdeCompanion(QObject* parent = nullptr);
    ~IdeCompanion() override;

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isListening() const { return m_listening; }
    int port() const { return static_cast<int>(kIdeCompanionPort); }
    quint16 serverPort() const;
    int protocolVersion() const { return 2; }
    bool isTlsEnabled() const { return m_tlsEnabled; }
    QString certFingerprint() const { return m_certFingerprint; }
    QString certFingerprintShort() const;
    bool isPinStoredSecurely() const { return m_pinStoredSecurely; }
    QString networkScope() const { return m_networkScope; }
    void setNetworkScope(const QString& scope);
    bool allowLegacyPinAuth() const { return m_allowLegacyPinAuth; }
    void setAllowLegacyPinAuth(bool allow);
    int activeSessionCount() const { return m_sessions.size(); }
    QString pairingPin() const { return m_pairingPin; }
    QString statusText() const { return m_statusText; }
    QVariantList detectedIdes() const { return m_detectedIdes; }
    QVariantList openWindows() const { return m_openWindows; }

    Q_INVOKABLE void regeneratePin();
    Q_INVOKABLE void regenerateTlsCertificate();
    Q_INVOKABLE void revokeAllSessions();
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE bool focusWindowByHandle(const QString& hwndDecimal);
    Q_INVOKABLE bool launchIdeById(const QString& ideId);
    Q_INVOKABLE bool setCustomIdePath(const QString& ideId, const QString& exePath);

    FocusOutcome focusWindowWithOutcome(const QString& hwndDecimal);
    LaunchOutcome launchIdeWithOutcome(const QString& ideId,
                                       const QString& projectPath = QString(),
                                       const QString& preferredHwnd = QString());

    // Explicit hooks for deterministic integration tests (never alter default behavior).
    bool startServerOnPort(quint16 port, const QHostAddress& bindAddress = QHostAddress::Any);
    void stopServer();
    void setOverrideSessionTtlSeconds(int seconds);
    void setOverrideChallengeTtlSeconds(int seconds);
    void setOverridePbkdf2IterationsForTest(int iterations);
    void setPairingPinForTest(const QString& pin);
    void setForceTlsIdentityFailureForTest(bool fail);
    void setSystemBackendForTest(IdeSystemBackend* backend);
    void setAllowLoopbackOnlyForTest(bool loopbackOnly);
    QByteArray pinSaltHexForTest() const { return m_pinSaltHex; }

signals:
    void stateChanged();
    void dataChanged();

private:
    struct PendingChallenge
    {
        QString challengeId;
        QString nonce;
        QString peerIp;
        qint64 expiresAtMs = 0;
    };

    struct AuthSession
    {
        QString sessionId;
        QByteArray sessionSecretHex;
        QString peerIp;
        qint64 createdAtMs = 0;
        qint64 expiresAtMs = 0;
    };

    struct PeerRateState
    {
        qint64 windowStartMs = 0;
        int requestCount = 0;
        int challengeCount = 0;
        int failedAuthCount = 0;
        int lockoutStage = 0;
        qint64 lockoutUntilMs = 0;
    };

    void startServer();
    void handleNewConnection();
    void attachReadyReadAndTimeout(QTcpSocket* socket);
    void processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    void sendJsonResponse(QTcpSocket* socket, int statusCode,
                          const QByteArray& reason, const QByteArray& jsonBody);
    void loadOrCreatePin();
    bool persistPin(const QString& pin, const QByteArray& saltHex);
    void loadOrCreateTlsIdentity(bool forceRegenerate = false);
    bool generateSelfSignedTlsIdentity(QByteArray& outCertPem, QByteArray& outKeyPem);
    void clearTlsIdentitySecrets();
    void loadCustomIdePaths();
    QString generateSixDigitPin() const;
    QByteArray generateRandomHex(int numBytes) const;
    QVariantList scanInstalledIdes() const;
    QVariantList scanOpenWindows() const;
    void pruneSecurityState(qint64 nowMs);
    QString normalizePeerKey(const QHostAddress& addr) const;
    bool checkAndRecordRequestRate(const QString& peerKey, qint64 nowMs, bool isChallenge);
    int recordAuthFailure(const QString& peerKey, qint64 nowMs);
    int remainingLockoutSeconds(const QString& peerKey, qint64 nowMs) const;
    void clearAuthFailures(const QString& peerKey);
    void cleanseSessionsAndChallenges();
    void cleanseQString(QString& value);

    bool m_enabled = false;
    bool m_listening = false;
    bool m_tlsEnabled = false;
    bool m_forceTlsIdentityFailureForTest = false;
    bool m_pinStoredSecurely = false;
    bool m_allowLegacyPinAuth = false;
    bool m_loopbackOnlyOverride = false;
    QString m_networkScope;
    int m_sessionTtlSeconds = 1800;
    int m_challengeTtlSeconds = 30;
    int m_pbkdf2Iterations = 100000;
    QString m_pairingPin;
    QByteArray m_pinSaltHex;
    QByteArray m_tlsCertPem;
    QByteArray m_tlsKeyPem;
    QSslCertificate m_tlsCert;
    QSslKey m_tlsKey;
    QString m_certFingerprint;
    QString m_statusText;
    QVariantList m_detectedIdes;
    QVariantList m_openWindows;
    QHash<QString, QString> m_customIdePaths;

    IdeSystemBackend* m_defaultBackend = nullptr;
    IdeSystemBackend* m_testBackend = nullptr;

    QTcpServer* m_server = nullptr;
    QSet<QTcpSocket*> m_activeSockets;
    QHash<QString, int> m_peerSocketCounts;
    QHash<QString, PendingChallenge> m_challenges;
    QHash<QString, AuthSession> m_sessions;
    QHash<QByteArray, qint64> m_seenNonces;
    QHash<QString, PeerRateState> m_peerRates;
};
