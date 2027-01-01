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

    // Real streaming telemetry bridged from Session (unavailable sentinels: -1 / -1.0 / false / "unknown" / "").
    Q_PROPERTY(bool streamActive READ isStreamActive NOTIFY streamTelemetryChanged)
    Q_PROPERTY(bool streamStatsAvailable READ isStreamStatsAvailable NOTIFY streamTelemetryChanged)
    Q_PROPERTY(bool streamBandwidthAvailable READ isStreamBandwidthAvailable NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamFps READ streamFps NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamBitrateMbps READ streamBitrateMbps NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamPeakBitrateMbps READ streamPeakBitrateMbps NOTIFY streamTelemetryChanged)
    Q_PROPERTY(int streamRttMs READ streamRttMs NOTIFY streamTelemetryChanged)
    Q_PROPERTY(int streamRttVarianceMs READ streamRttVarianceMs NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamPacketLossPct READ streamPacketLossPct NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamDecodeMs READ streamDecodeMs NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamRenderMs READ streamRenderMs NOTIFY streamTelemetryChanged)
    Q_PROPERTY(QString streamLinkQuality READ streamLinkQuality NOTIFY streamTelemetryChanged)
    Q_PROPERTY(double streamRecommendedBitrateMbps READ streamRecommendedBitrateMbps NOTIFY streamTelemetryChanged)
    Q_PROPERTY(bool streamInBandAbrSupported READ isStreamInBandAbrSupported CONSTANT)
    Q_PROPERTY(QString streamCodecLabel READ streamCodecLabel NOTIFY streamTelemetryChanged)
    Q_PROPERTY(QString streamResolutionLabel READ streamResolutionLabel NOTIFY streamTelemetryChanged)

public:
    explicit LocalGameOverlay(QObject* parent = nullptr);
    ~LocalGameOverlay() override;

    static LocalGameOverlay* instance();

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

    bool isStreamActive() const { return m_streamActive; }
    bool isStreamStatsAvailable() const { return m_streamStatsAvailable; }
    bool isStreamBandwidthAvailable() const { return m_streamBandwidthAvailable; }
    double streamFps() const { return m_streamFps; }
    double streamBitrateMbps() const { return m_streamBitrateMbps; }
    double streamPeakBitrateMbps() const { return m_streamPeakBitrateMbps; }
    int streamRttMs() const { return m_streamRttMs; }
    int streamRttVarianceMs() const { return m_streamRttVarianceMs; }
    double streamPacketLossPct() const { return m_streamPacketLossPct; }
    double streamDecodeMs() const { return m_streamDecodeMs; }
    double streamRenderMs() const { return m_streamRenderMs; }
    QString streamLinkQuality() const { return m_streamLinkQuality; }
    double streamRecommendedBitrateMbps() const { return m_streamRecommendedBitrateMbps; }
    bool isStreamInBandAbrSupported() const { return false; }
    QString streamCodecLabel() const { return m_streamCodecLabel; }
    QString streamResolutionLabel() const { return m_streamResolutionLabel; }

    void publishStreamTelemetry(bool statsAvailable,
                                bool bandwidthAvailable,
                                double fps,
                                double bitrateMbps,
                                double peakBitrateMbps,
                                int rttMs,
                                int rttVarianceMs,
                                double packetLossPct,
                                double decodeMs,
                                double renderMs,
                                const QString& linkQuality,
                                double recommendedBitrateMbps,
                                const QString& codecLabel,
                                const QString& resolutionLabel);
    void clearStreamTelemetry();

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
    void streamTelemetryChanged();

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

    bool m_streamActive = false;
    bool m_streamStatsAvailable = false;
    bool m_streamBandwidthAvailable = false;
    double m_streamFps = -1.0;
    double m_streamBitrateMbps = -1.0;
    double m_streamPeakBitrateMbps = -1.0;
    int m_streamRttMs = -1;
    int m_streamRttVarianceMs = -1;
    double m_streamPacketLossPct = -1.0;
    double m_streamDecodeMs = -1.0;
    double m_streamRenderMs = -1.0;
    QString m_streamLinkQuality;
    double m_streamRecommendedBitrateMbps = -1.0;
    QString m_streamCodecLabel;
    QString m_streamResolutionLabel;

    static LocalGameOverlay* s_instance;
};
