#pragma once

#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QSet>
#include <QString>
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
    };

    explicit IdeCompanion(QObject* parent = nullptr);
    ~IdeCompanion() override;

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isListening() const { return m_listening; }
    int port() const { return static_cast<int>(kIdeCompanionPort); }
    quint16 serverPort() const;
    int protocolVersion() const { return 2; }
    bool allowLegacyPinAuth() const { return m_allowLegacyPinAuth; }
    void setAllowLegacyPinAuth(bool allow);
    int activeSessionCount() const { return m_sessions.size(); }
    QString pairingPin() const { return m_pairingPin; }
    QString statusText() const { return m_statusText; }
    QVariantList detectedIdes() const { return m_detectedIdes; }
    QVariantList openWindows() const { return m_openWindows; }

    Q_INVOKABLE void regeneratePin();
    Q_INVOKABLE void revokeAllSessions();
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE bool focusWindowByHandle(const QString& hwndDecimal);
    Q_INVOKABLE bool launchIdeById(const QString& ideId);

    FocusOutcome focusWindowWithOutcome(const QString& hwndDecimal);
    LaunchOutcome launchIdeWithOutcome(const QString& ideId);

    // Explicit hooks for deterministic integration tests (never alter default behavior).
    bool startServerOnPort(quint16 port, const QHostAddress& bindAddress = QHostAddress::AnyIPv4);
    void stopServer();
    void setOverrideSessionTtlSeconds(int seconds);
    void setOverrideChallengeTtlSeconds(int seconds);
    void setPairingPinForTest(const QString& pin);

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
        qint64 lockoutUntilMs = 0;
    };

    void startServer();
    void handleNewConnection();
    void processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    void sendJsonResponse(QTcpSocket* socket, int statusCode,
                          const QByteArray& reason, const QByteArray& jsonBody);
    void loadOrCreatePin();
    void persistPin(const QString& pin);
    QString generateSixDigitPin() const;
    QByteArray generateRandomHex(int numBytes) const;
    QVariantList scanInstalledIdes() const;
    QVariantList scanOpenWindows() const;
    void pruneSecurityState(qint64 nowMs);
    QString normalizePeerKey(const QHostAddress& addr) const;
    bool checkAndRecordRequestRate(const QString& peerKey, qint64 nowMs, bool isChallenge);
    void recordAuthFailure(const QString& peerKey, qint64 nowMs);
    void clearAuthFailures(const QString& peerKey);

    bool m_enabled = false;
    bool m_listening = false;
    bool m_allowLegacyPinAuth = false;
    int m_sessionTtlSeconds = 1800;
    int m_challengeTtlSeconds = 30;
    QString m_pairingPin;
    QString m_statusText;
    QVariantList m_detectedIdes;
    QVariantList m_openWindows;

    QTcpServer* m_server = nullptr;
    QSet<QTcpSocket*> m_activeSockets;
    QHash<QString, PendingChallenge> m_challenges;
    QHash<QString, AuthSession> m_sessions;
    QHash<QByteArray, qint64> m_seenNonces;
    QHash<QString, PeerRateState> m_peerRates;
};
