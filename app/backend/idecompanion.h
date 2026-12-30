#pragma once

#include <QObject>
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
    Q_PROPERTY(QString pairingPin READ pairingPin NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QVariantList detectedIdes READ detectedIdes NOTIFY dataChanged)
    Q_PROPERTY(QVariantList openWindows READ openWindows NOTIFY dataChanged)

public:
    static constexpr quint16 kIdeCompanionPort = 47996;

    explicit IdeCompanion(QObject* parent = nullptr);
    ~IdeCompanion() override;

    bool isEnabled() const { return m_enabled; }
    void setEnabled(bool enabled);
    bool isListening() const { return m_listening; }
    int port() const { return static_cast<int>(kIdeCompanionPort); }
    QString pairingPin() const { return m_pairingPin; }
    QString statusText() const { return m_statusText; }
    QVariantList detectedIdes() const { return m_detectedIdes; }
    QVariantList openWindows() const { return m_openWindows; }

    Q_INVOKABLE void regeneratePin();
    Q_INVOKABLE void refreshAll();
    Q_INVOKABLE bool focusWindowByHandle(const QString& hwndDecimal);
    Q_INVOKABLE bool launchIdeById(const QString& ideId);

signals:
    void stateChanged();
    void dataChanged();

private:
    void startServer();
    void stopServer();
    void handleNewConnection();
    void processHttpRequest(QTcpSocket* socket, const QByteArray& rawRequest);
    void sendJsonResponse(QTcpSocket* socket, int statusCode,
                          const QByteArray& reason, const QByteArray& jsonBody);
    void loadOrCreatePin();
    QVariantList scanInstalledIdes() const;
    QVariantList scanOpenWindows() const;
    QString generateSixDigitPin() const;

    bool m_enabled = false;
    bool m_listening = false;
    QString m_pairingPin;
    QString m_statusText;
    QVariantList m_detectedIdes;
    QVariantList m_openWindows;

    QTcpServer* m_server = nullptr;
    int m_failedAttempts = 0;
    qint64 m_lockoutUntilMs = 0;
};
