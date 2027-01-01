#include "localgameoverlay.h"

#include <QCoreApplication>
#include <QFile>
#include <QGuiApplication>
#include <QScreen>
#include <QSettings>
#include <QTimer>

#ifdef Q_OS_WIN
#include <Windows.h>
#endif

namespace {
const QString kOverlayGroup = QStringLiteral("LuarPlay");
const QString kAutoShowKey = QStringLiteral("overlayAutoShow");
const QString kCornerKey = QStringLiteral("overlayCorner");
const QString kCompactKey = QStringLiteral("overlayCompact");
const QString kOpacityKey = QStringLiteral("overlayOpacity");

#ifdef Q_OS_WIN
constexpr int kOverlayHotkeyId = 0x4C50; // "LP"
constexpr int kOverlayMenuHotkeyId = 0x4C51; // "LQ"

quint64 fileTimeToU64(const FILETIME& ft)
{
    return (static_cast<quint64>(ft.dwHighDateTime) << 32) | static_cast<quint64>(ft.dwLowDateTime);
}
#endif

QString normalizeCorner(const QString& raw)
{
    const QString lower = raw.trimmed().toLower();
    if (lower == QLatin1String("top-right") ||
        lower == QLatin1String("bottom-left") ||
        lower == QLatin1String("bottom-right")) {
        return lower;
    }
    return QStringLiteral("top-left");
}

} // namespace

LocalGameOverlay* LocalGameOverlay::s_instance = nullptr;

LocalGameOverlay* LocalGameOverlay::instance()
{
    return s_instance;
}

LocalGameOverlay::LocalGameOverlay(QObject* parent)
    : QObject(parent)
    , m_activeAppTitle(QStringLiteral("Desktop"))
    , m_sessionElapsed(QStringLiteral("00:00"))
    , m_pollTimer(new QTimer(this))
    , m_streamLinkQuality(QStringLiteral("unknown"))
{
    if (s_instance == nullptr) {
        s_instance = this;
    }
    QSettings settings;
    settings.beginGroup(kOverlayGroup);
    m_autoShowOnLaunch = settings.value(kAutoShowKey, true).toBool();
    m_corner = normalizeCorner(settings.value(kCornerKey, QStringLiteral("top-left")).toString());
    m_compactMode = settings.value(kCompactKey, false).toBool();
    m_opacity = qBound(0.45, settings.value(kOpacityKey, 0.88).toDouble(), 1.0);
    settings.endGroup();

    m_pollTimer->setInterval(1000);
    connect(m_pollTimer, &QTimer::timeout, this, &LocalGameOverlay::sampleMetrics);

#ifdef Q_OS_WIN
    if (QCoreApplication::instance() != nullptr) {
        QCoreApplication::instance()->installNativeEventFilter(this);
    }
    // Global Ctrl + Shift + O (HUD) and Ctrl + Shift + M (Quick Menu) hotkeys (no DLL injection).
    m_hotkeyRegistered = (RegisterHotKey(nullptr, kOverlayHotkeyId,
                                         MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'O') != FALSE);
    m_menuHotkeyRegistered = (RegisterHotKey(nullptr, kOverlayMenuHotkeyId,
                                             MOD_CONTROL | MOD_SHIFT | MOD_NOREPEAT, 'M') != FALSE);
#endif
}

LocalGameOverlay::~LocalGameOverlay()
{
    if (s_instance == this) {
        s_instance = nullptr;
    }
    m_pollTimer->stop();
#ifdef Q_OS_WIN
    if (m_hotkeyRegistered) {
        UnregisterHotKey(nullptr, kOverlayHotkeyId);
        m_hotkeyRegistered = false;
    }
    if (m_menuHotkeyRegistered) {
        UnregisterHotKey(nullptr, kOverlayMenuHotkeyId);
        m_menuHotkeyRegistered = false;
    }
    if (QCoreApplication::instance() != nullptr) {
        QCoreApplication::instance()->removeNativeEventFilter(this);
    }
#endif
}

QString LocalGameOverlay::hotkeyLabel() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("Ctrl + Shift + O");
#else
    return tr("Rodapé do Luar Play");
#endif
}

QString LocalGameOverlay::menuHotkeyLabel() const
{
#ifdef Q_OS_WIN
    return QStringLiteral("Ctrl + Shift + M");
#else
    return tr("Menu Rápido");
#endif
}

void LocalGameOverlay::setVisible(bool visible)
{
    if (m_visible == visible) {
        return;
    }
    m_visible = visible;
    if (m_visible) {
        if (!m_sessionStarted) {
            m_sessionTimer.start();
            m_sessionStarted = true;
        }
        sampleMetrics();
        m_pollTimer->start();
    } else {
        m_pollTimer->stop();
        if (m_quickMenuOpen) {
            m_quickMenuOpen = false;
            emit quickMenuChanged();
        }
    }
    emit visibleChanged();
}

void LocalGameOverlay::setAutoShowOnLaunch(bool enabled)
{
    if (m_autoShowOnLaunch == enabled) {
        return;
    }
    m_autoShowOnLaunch = enabled;
    QSettings settings;
    settings.beginGroup(kOverlayGroup);
    settings.setValue(kAutoShowKey, m_autoShowOnLaunch);
    settings.endGroup();
    settings.sync();
    emit settingsChanged();
}

void LocalGameOverlay::setCorner(const QString& corner)
{
    const QString normalized = normalizeCorner(corner);
    if (m_corner == normalized) {
        return;
    }
    m_corner = normalized;
    QSettings settings;
    settings.beginGroup(kOverlayGroup);
    settings.setValue(kCornerKey, m_corner);
    settings.endGroup();
    settings.sync();
    emit settingsChanged();
}

void LocalGameOverlay::setCompactMode(bool compact)
{
    if (m_compactMode == compact) {
        return;
    }
    m_compactMode = compact;
    QSettings settings;
    settings.beginGroup(kOverlayGroup);
    settings.setValue(kCompactKey, m_compactMode);
    settings.endGroup();
    settings.sync();
    emit settingsChanged();
}

void LocalGameOverlay::setOpacity(double value)
{
    const double clamped = qBound(0.45, value, 1.0);
    if (qAbs(m_opacity - clamped) < 0.005) {
        return;
    }
    m_opacity = clamped;
    QSettings settings;
    settings.beginGroup(kOverlayGroup);
    settings.setValue(kOpacityKey, m_opacity);
    settings.endGroup();
    settings.sync();
    emit settingsChanged();
}

void LocalGameOverlay::setQuickMenuOpen(bool open)
{
    if (open && !m_visible) {
        setVisible(true);
    }
    if (m_quickMenuOpen == open) {
        return;
    }
    m_quickMenuOpen = open;
    emit quickMenuChanged();
}

void LocalGameOverlay::toggle()
{
    setVisible(!m_visible);
}

void LocalGameOverlay::toggleQuickMenu()
{
    setQuickMenuOpen(!m_quickMenuOpen);
}

void LocalGameOverlay::notifyGameLaunched(const QString& gameName)
{
    m_lastLaunchedGame = gameName.trimmed();
    m_activeAppTitle = m_lastLaunchedGame.isEmpty() ? QStringLiteral("Jogo") : m_lastLaunchedGame;
    m_sessionTimer.restart();
    m_sessionStarted = true;
    m_sessionElapsed = QStringLiteral("00:00");
    emit metricsChanged();

    if (m_autoShowOnLaunch) {
        setVisible(true);
    }
}

void LocalGameOverlay::publishStreamTelemetry(bool statsAvailable,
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
                                              const QString& resolutionLabel)
{
    const QString nextQuality = linkQuality.isEmpty() ? QStringLiteral("unknown") : linkQuality;
    const auto differs = [](double a, double b) {
        return qAbs(a - b) > 0.0005;
    };

    if (!m_streamActive ||
        m_streamStatsAvailable != statsAvailable ||
        m_streamBandwidthAvailable != bandwidthAvailable ||
        differs(m_streamFps, fps) ||
        differs(m_streamBitrateMbps, bitrateMbps) ||
        differs(m_streamPeakBitrateMbps, peakBitrateMbps) ||
        m_streamRttMs != rttMs ||
        m_streamRttVarianceMs != rttVarianceMs ||
        differs(m_streamPacketLossPct, packetLossPct) ||
        differs(m_streamDecodeMs, decodeMs) ||
        differs(m_streamRenderMs, renderMs) ||
        m_streamLinkQuality != nextQuality ||
        differs(m_streamRecommendedBitrateMbps, recommendedBitrateMbps) ||
        m_streamCodecLabel != codecLabel ||
        m_streamResolutionLabel != resolutionLabel) {
        m_streamActive = true;
        m_streamStatsAvailable = statsAvailable;
        m_streamBandwidthAvailable = bandwidthAvailable;
        m_streamFps = fps;
        m_streamBitrateMbps = bitrateMbps;
        m_streamPeakBitrateMbps = peakBitrateMbps;
        m_streamRttMs = rttMs;
        m_streamRttVarianceMs = rttVarianceMs;
        m_streamPacketLossPct = packetLossPct;
        m_streamDecodeMs = decodeMs;
        m_streamRenderMs = renderMs;
        m_streamLinkQuality = nextQuality;
        m_streamRecommendedBitrateMbps = recommendedBitrateMbps;
        m_streamCodecLabel = codecLabel;
        m_streamResolutionLabel = resolutionLabel;
        emit streamTelemetryChanged();
    }
}

void LocalGameOverlay::clearStreamTelemetry()
{
    if (!m_streamActive &&
        !m_streamStatsAvailable &&
        !m_streamBandwidthAvailable &&
        m_streamLinkQuality == QLatin1String("unknown") &&
        m_streamCodecLabel.isEmpty() &&
        m_streamResolutionLabel.isEmpty()) {
        return;
    }

    m_streamActive = false;
    m_streamStatsAvailable = false;
    m_streamBandwidthAvailable = false;
    m_streamFps = -1.0;
    m_streamBitrateMbps = -1.0;
    m_streamPeakBitrateMbps = -1.0;
    m_streamRttMs = -1;
    m_streamRttVarianceMs = -1;
    m_streamPacketLossPct = -1.0;
    m_streamDecodeMs = -1.0;
    m_streamRenderMs = -1.0;
    m_streamLinkQuality = QStringLiteral("unknown");
    m_streamRecommendedBitrateMbps = -1.0;
    m_streamCodecLabel.clear();
    m_streamResolutionLabel.clear();
    emit streamTelemetryChanged();
}

#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
bool LocalGameOverlay::nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result)
#else
bool LocalGameOverlay::nativeEventFilter(const QByteArray& eventType, void* message, long* result)
#endif
{
    Q_UNUSED(result);
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" || eventType == "windows_dispatcher_MSG") {
        MSG* msg = static_cast<MSG*>(message);
        if (msg != nullptr && msg->message == WM_HOTKEY) {
            const int hotkeyId = static_cast<int>(msg->wParam);
            if (hotkeyId == kOverlayHotkeyId) {
                toggle();
                return true;
            }
            if (hotkeyId == kOverlayMenuHotkeyId) {
                toggleQuickMenu();
                return true;
            }
        }
    }
#else
    Q_UNUSED(eventType);
    Q_UNUSED(message);
#endif
    return false;
}

QString LocalGameOverlay::formatElapsed() const
{
    if (!m_sessionStarted) {
        return QStringLiteral("00:00");
    }
    const qint64 totalSec = m_sessionTimer.elapsed() / 1000;
    const qint64 hours = totalSec / 3600;
    const qint64 mins = (totalSec % 3600) / 60;
    const qint64 secs = totalSec % 60;
    if (hours > 0) {
        return QString::asprintf("%02lld:%02lld:%02lld",
                                 static_cast<long long>(hours),
                                 static_cast<long long>(mins),
                                 static_cast<long long>(secs));
    }
    return QString::asprintf("%02lld:%02lld",
                             static_cast<long long>(mins),
                             static_cast<long long>(secs));
}

void LocalGameOverlay::sampleMetrics()
{
    QScreen* activeScreen = QGuiApplication::primaryScreen();
#ifdef Q_OS_WIN
    HWND fgForScreen = GetForegroundWindow();
    if (fgForScreen != nullptr) {
        HMONITOR hMon = MonitorFromWindow(fgForScreen, MONITOR_DEFAULTTONEAREST);
        MONITORINFOEXW mi;
        ZeroMemory(&mi, sizeof(mi));
        mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(hMon, &mi)) {
            const QString devName = QString::fromWCharArray(mi.szDevice);
            for (QScreen* s : QGuiApplication::screens()) {
                if (s != nullptr && s->name().compare(devName, Qt::CaseInsensitive) == 0) {
                    activeScreen = s;
                    break;
                }
            }
        }
    }
#endif
    if (activeScreen != nullptr) {
        const int hz = qRound(activeScreen->refreshRate());
        if (hz > 0) {
            m_refreshHz = hz;
        }
    }

#ifdef Q_OS_WIN
    FILETIME idleTime, kernelTime, userTime;
    if (GetSystemTimes(&idleTime, &kernelTime, &userTime)) {
        const quint64 idle = fileTimeToU64(idleTime);
        const quint64 total = fileTimeToU64(kernelTime) + fileTimeToU64(userTime);
        if (m_hasCpuBaseline && total > m_prevTotal) {
            const quint64 totalDiff = total - m_prevTotal;
            const quint64 idleDiff = (idle >= m_prevIdle) ? (idle - m_prevIdle) : 0;
            const double busy = 100.0 * (1.0 - (static_cast<double>(idleDiff) / static_cast<double>(totalDiff)));
            m_cpuPercent = qBound(0, qRound(busy), 100);
        }
        m_prevIdle = idle;
        m_prevTotal = total;
        m_hasCpuBaseline = true;
    }

    MEMORYSTATUSEX mem;
    mem.dwLength = sizeof(mem);
    if (GlobalMemoryStatusEx(&mem)) {
        constexpr double kBytesPerGb = 1024.0 * 1024.0 * 1024.0;
        m_ramTotalGb = static_cast<double>(mem.ullTotalPhys) / kBytesPerGb;
        m_ramUsedGb = static_cast<double>(mem.ullTotalPhys - mem.ullAvailPhys) / kBytesPerGb;
    }

    HWND fg = GetForegroundWindow();
    if (fg != nullptr) {
        wchar_t titleBuf[160] = {};
        const int len = GetWindowTextW(fg, titleBuf, 159);
        if (len > 0) {
            const QString fgTitle = QString::fromWCharArray(titleBuf, len).trimmed();
            if (!fgTitle.isEmpty() && fgTitle != QLatin1String("Luar Play Overlay")) {
                m_activeAppTitle = fgTitle;
            }
        }
    }
#elif defined(Q_OS_LINUX)
    QFile statFile(QStringLiteral("/proc/stat"));
    if (statFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString line = QString::fromLatin1(statFile.readLine()).trimmed();
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() >= 5 && parts.first() == QLatin1String("cpu")) {
            const quint64 user = parts.at(1).toULongLong();
            const quint64 nice = parts.at(2).toULongLong();
            const quint64 sys = parts.at(3).toULongLong();
            const quint64 idle = parts.at(4).toULongLong();
            const quint64 total = user + nice + sys + idle;
            if (m_hasCpuBaseline && total > m_prevTotal) {
                const quint64 totalDiff = total - m_prevTotal;
                const quint64 idleDiff = (idle >= m_prevIdle) ? (idle - m_prevIdle) : 0;
                const double busy = 100.0 * (1.0 - (static_cast<double>(idleDiff) / static_cast<double>(totalDiff)));
                m_cpuPercent = qBound(0, qRound(busy), 100);
            }
            m_prevIdle = idle;
            m_prevTotal = total;
            m_hasCpuBaseline = true;
        }
    }

    QFile memFile(QStringLiteral("/proc/meminfo"));
    if (memFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        quint64 memTotalKb = 0;
        quint64 memAvailKb = 0;
        while (!memFile.atEnd()) {
            const QString line = QString::fromLatin1(memFile.readLine());
            if (line.startsWith(QLatin1String("MemTotal:"))) {
                memTotalKb = line.mid(9).trimmed().section(QLatin1Char(' '), 0, 0).toULongLong();
            } else if (line.startsWith(QLatin1String("MemAvailable:"))) {
                memAvailKb = line.mid(13).trimmed().section(QLatin1Char(' '), 0, 0).toULongLong();
            }
        }
        if (memTotalKb > 0) {
            constexpr double kKbPerGb = 1024.0 * 1024.0;
            m_ramTotalGb = static_cast<double>(memTotalKb) / kKbPerGb;
            m_ramUsedGb = static_cast<double>(memTotalKb - memAvailKb) / kKbPerGb;
        }
    }
#endif

    if (m_activeAppTitle.isEmpty() && !m_lastLaunchedGame.isEmpty()) {
        m_activeAppTitle = m_lastLaunchedGame;
    }
    m_sessionElapsed = formatElapsed();
    emit metricsChanged();
}
