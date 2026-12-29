#pragma once

#include <QAbstractNativeEventFilter>
#include <QElapsedTimer>
#include <QObject>
#include <QString>

class QTimer;

class LocalGameOverlay : public QObject, public QAbstractNativeEventFilter
{
    Q_OBJECT

    Q_PROPERTY(bool visible READ isVisible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(bool autoShowOnLaunch READ autoShowOnLaunch WRITE setAutoShowOnLaunch NOTIFY settingsChanged)
    Q_PROPERTY(QString corner READ corner WRITE setCorner NOTIFY settingsChanged)
    Q_PROPERTY(bool compactMode READ isCompactMode WRITE setCompactMode NOTIFY settingsChanged)
    Q_PROPERTY(double opacity READ opacity WRITE setOpacity NOTIFY settingsChanged)
    Q_PROPERTY(bool quickMenuOpen READ isQuickMenuOpen WRITE setQuickMenuOpen NOTIFY quickMenuChanged)
    Q_PROPERTY(QString hotkeyLabel READ hotkeyLabel CONSTANT)
    Q_PROPERTY(QString menuHotkeyLabel READ menuHotkeyLabel CONSTANT)
    Q_PROPERTY(bool globalHotkeyRegistered READ isGlobalHotkeyRegistered NOTIFY hotkeyChanged)

    Q_PROPERTY(int cpuPercent READ cpuPercent NOTIFY metricsChanged)
    Q_PROPERTY(double ramUsedGb READ ramUsedGb NOTIFY metricsChanged)
    Q_PROPERTY(double ramTotalGb READ ramTotalGb NOTIFY metricsChanged)
    Q_PROPERTY(int refreshHz READ refreshHz NOTIFY metricsChanged)
    Q_PROPERTY(QString activeAppTitle READ activeAppTitle NOTIFY metricsChanged)
    Q_PROPERTY(QString sessionElapsed READ sessionElapsed NOTIFY metricsChanged)

public:
    explicit LocalGameOverlay(QObject* parent = nullptr);
    ~LocalGameOverlay() override;

    bool isVisible() const { return m_visible; }
    void setVisible(bool visible);

    bool autoShowOnLaunch() const { return m_autoShowOnLaunch; }
    void setAutoShowOnLaunch(bool enabled);

    QString corner() const { return m_corner; }
    void setCorner(const QString& corner);

    bool isCompactMode() const { return m_compactMode; }
    void setCompactMode(bool compact);

    double opacity() const { return m_opacity; }
    void setOpacity(double value);

    bool isQuickMenuOpen() const { return m_quickMenuOpen; }
    void setQuickMenuOpen(bool open);

    QString hotkeyLabel() const;
    QString menuHotkeyLabel() const;
    bool isGlobalHotkeyRegistered() const { return m_hotkeyRegistered; }

    int cpuPercent() const { return m_cpuPercent; }
    double ramUsedGb() const { return m_ramUsedGb; }
    double ramTotalGb() const { return m_ramTotalGb; }
    int refreshHz() const { return m_refreshHz; }
    QString activeAppTitle() const { return m_activeAppTitle; }
    QString sessionElapsed() const { return m_sessionElapsed; }

    Q_INVOKABLE void toggle();
    Q_INVOKABLE void toggleQuickMenu();
    Q_INVOKABLE void notifyGameLaunched(const QString& gameName);

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;
#else
    bool nativeEventFilter(const QByteArray& eventType, void* message, long* result) override;
#endif

signals:
    void visibleChanged();
    void settingsChanged();
    void quickMenuChanged();
    void hotkeyChanged();
    void metricsChanged();

private:
    void sampleMetrics();
    QString formatElapsed() const;

    bool m_visible = false;
    bool m_autoShowOnLaunch = true;
    QString m_corner;
    bool m_compactMode = false;
    double m_opacity = 0.88;
    bool m_quickMenuOpen = false;
    bool m_hotkeyRegistered = false;
    bool m_menuHotkeyRegistered = false;

    int m_cpuPercent = 0;
    double m_ramUsedGb = 0.0;
    double m_ramTotalGb = 0.0;
    int m_refreshHz = 60;
    QString m_lastLaunchedGame;
    QString m_activeAppTitle;
    QString m_sessionElapsed;
    bool m_sessionStarted = false;
    QElapsedTimer m_sessionTimer;
    QTimer* m_pollTimer = nullptr;

    quint64 m_prevIdle = 0;
    quint64 m_prevTotal = 0;
    bool m_hasCpuBaseline = false;
};
