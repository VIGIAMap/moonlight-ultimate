#include "systemoptimizer.h"

#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QMetaObject>
#include <QNetworkInterface>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QRunnable>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QTcpSocket>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QVariantMap>

#ifdef Q_OS_WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <sys/sysctl.h>
#include <sys/types.h>
#endif

namespace {

const char* kGuidBalanced = "381b4222-f694-41f0-9685-ff5bb260df2e";
const char* kGuidHighPerf = "8c5e7fda-e8bf-4a96-9a85-a6e23a8c635c";
const char* kGuidPowerSaver = "a1841308-3541-4fab-bc81-f71556f20b4a";
const char* kGuidUltimatePerf = "e9a42b02-d5df-448d-aa00-03f14749eb61";

constexpr int kMaxTempScanEntries = 6000;
constexpr int kDnsTimeoutMs = 1500;
constexpr qint64 kMinTempAgeSeconds = 5 * 60;

QString classifyGpuVendor(const QString& gpuName)
{
    const QString lower = gpuName.toLower();
    if (lower.contains(QStringLiteral("nvidia")) || lower.contains(QStringLiteral("geforce")) ||
        lower.contains(QStringLiteral("rtx")) || lower.contains(QStringLiteral("gtx")) ||
        lower.contains(QStringLiteral("quadro"))) {
        return QStringLiteral("NVIDIA");
    }
    if (lower.contains(QStringLiteral("amd")) || lower.contains(QStringLiteral("radeon")) ||
        lower.contains(QStringLiteral("rx "))) {
        return QStringLiteral("AMD");
    }
    if (lower.contains(QStringLiteral("intel")) || lower.contains(QStringLiteral("arc")) ||
        lower.contains(QStringLiteral("iris")) || lower.contains(QStringLiteral("uhd"))) {
        return QStringLiteral("Intel");
    }
    return QStringLiteral("Outro");
}

QString encoderForVendor(const QString& vendor)
{
    if (vendor == QLatin1String("NVIDIA")) {
        return QStringLiteral("NVENC (NVIDIA)");
    }
    if (vendor == QLatin1String("AMD")) {
        return QStringLiteral("AMF (AMD)");
    }
    if (vendor == QLatin1String("Intel")) {
        return QStringLiteral("QuickSync (Intel)");
    }
    return QStringLiteral("Software / Auto");
}

QString friendlyPowerPlanName(const QString& guid, const QString& parsedName)
{
    const QString lower = guid.toLower();
    if (lower == QLatin1String(kGuidBalanced)) {
        return QStringLiteral("Equilibrado");
    }
    if (lower == QLatin1String(kGuidHighPerf)) {
        return QStringLiteral("Alto Desempenho");
    }
    if (lower == QLatin1String(kGuidPowerSaver)) {
        return QStringLiteral("Economia de Energia");
    }
    if (lower == QLatin1String(kGuidUltimatePerf)) {
        return QStringLiteral("Desempenho Máximo");
    }
    if (!parsedName.trimmed().isEmpty()) {
        return parsedName.trimmed();
    }
    return QStringLiteral("Personalizado");
}

double scanTempDirectoryMb()
{
    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (tempDir.isEmpty() || !QDir(tempDir).exists()) {
        return 0.0;
    }

    qint64 totalBytes = 0;
    int seen = 0;
    QDirIterator it(tempDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext() && seen < kMaxTempScanEntries) {
        it.next();
        totalBytes += it.fileInfo().size();
        ++seen;
    }
    return static_cast<double>(totalBytes) / (1024.0 * 1024.0);
}

QString detectNetworkType()
{
    bool hasEthernet = false;
    bool hasWifi = false;
    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const QNetworkInterface::InterfaceFlags flags = iface.flags();
        if (!(flags & QNetworkInterface::IsUp) ||
            !(flags & QNetworkInterface::IsRunning) ||
            (flags & QNetworkInterface::IsLoopBack)) {
            continue;
        }
        bool hasIpv4 = false;
        for (const QNetworkAddressEntry& entry : iface.addressEntries()) {
            if (entry.ip().protocol() == QAbstractSocket::IPv4Protocol && !entry.ip().isLoopback()) {
                hasIpv4 = true;
                break;
            }
        }
        if (!hasIpv4) {
            continue;
        }
        const QString nameLower = iface.humanReadableName().toLower() + QLatin1Char(' ') + iface.name().toLower();
        if (nameLower.contains(QStringLiteral("wi-fi")) || nameLower.contains(QStringLiteral("wifi")) ||
            nameLower.contains(QStringLiteral("wireless")) || nameLower.contains(QStringLiteral("wlan"))) {
            hasWifi = true;
        } else if (!nameLower.contains(QStringLiteral("vethernet")) &&
                   !nameLower.contains(QStringLiteral("virtual")) &&
                   !nameLower.contains(QStringLiteral("loopback")) &&
                   !nameLower.contains(QStringLiteral("bluetooth"))) {
            hasEthernet = true;
        }
    }
    if (hasEthernet) {
        return QStringLiteral("Ethernet");
    }
    if (hasWifi) {
        return QStringLiteral("Wi-Fi");
    }
    return QStringLiteral("Outro");
}

SystemOptimizer::ProfileSnapshot collectProfileSnapshot()
{
    SystemOptimizer::ProfileSnapshot snap;
    snap.osName = QSysInfo::prettyProductName();
    snap.cpuThreads = qMax(1, QThread::idealThreadCount());
    snap.networkType = detectNetworkType();

    const QStorageInfo root = QStorageInfo::root();
    if (root.isValid() && root.bytesTotal() > 0) {
        snap.diskTotalGb = static_cast<double>(root.bytesTotal()) / (1024.0 * 1024.0 * 1024.0);
        snap.diskFreeGb = static_cast<double>(root.bytesAvailable()) / (1024.0 * 1024.0 * 1024.0);
    }

    snap.tempSizeMb = scanTempDirectoryMb();

#ifdef Q_OS_WIN32
    // CPU name from Windows registry (read-only)
    {
        QSettings cpuReg(QStringLiteral("HKEY_LOCAL_MACHINE\\HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0"),
                         QSettings::NativeFormat);
        snap.cpuName = cpuReg.value(QStringLiteral("ProcessorNameString")).toString().trimmed();
    }

    // RAM status
    {
        MEMORYSTATUSEX mem;
        mem.dwLength = sizeof(mem);
        if (GlobalMemoryStatusEx(&mem)) {
            snap.ramTotalGb = static_cast<double>(mem.ullTotalPhys) / (1024.0 * 1024.0 * 1024.0);
            snap.ramFreeGb = static_cast<double>(mem.ullAvailPhys) / (1024.0 * 1024.0 * 1024.0);
        }
    }

    // Laptop / battery detection
    {
        SYSTEM_POWER_STATUS pwr;
        if (GetSystemPowerStatus(&pwr)) {
            snap.isLaptop = (pwr.BatteryFlag != 128 && pwr.BatteryFlag != 255);
            snap.onBattery = snap.isLaptop && (pwr.ACLineStatus == 0);
        }
    }

    // GPU detection via EnumDisplayDevicesW (prefer discrete NVIDIA/AMD on hybrid laptops)
    {
        QStringList gpus;
        DISPLAY_DEVICEW dd;
        ZeroMemory(&dd, sizeof(dd));
        dd.cb = sizeof(dd);
        for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
            if (dd.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER) {
                ZeroMemory(&dd, sizeof(dd));
                dd.cb = sizeof(dd);
                continue;
            }
            const QString name = QString::fromWCharArray(dd.DeviceString).trimmed();
            if (!name.isEmpty() &&
                !name.contains(QStringLiteral("Microsoft Basic"), Qt::CaseInsensitive) &&
                !gpus.contains(name)) {
                gpus.append(name);
            }
            ZeroMemory(&dd, sizeof(dd));
            dd.cb = sizeof(dd);
        }

        QString chosen;
        for (const QString& g : gpus) {
            const QString v = classifyGpuVendor(g);
            if (v == QLatin1String("NVIDIA") || v == QLatin1String("AMD")) {
                chosen = g;
                break;
            }
        }
        if (chosen.isEmpty() && !gpus.isEmpty()) {
            chosen = gpus.first();
        }
        snap.gpuName = chosen.isEmpty() ? QStringLiteral("GPU não identificada") : chosen;
        snap.gpuVendor = classifyGpuVendor(snap.gpuName);
        snap.recommendedEncoder = encoderForVendor(snap.gpuVendor);
    }

    // Active Windows power plan (read-only via hidden powercfg)
    {
        QProcess proc;
        proc.start(QStringLiteral("powercfg.exe"), QStringList() << QStringLiteral("/getactivescheme"));
        if (proc.waitForFinished(2500)) {
            const QString out = QString::fromLocal8Bit(proc.readAllStandardOutput());
            const QRegularExpression guidRe(QStringLiteral("([0-9a-fA-F]{8}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{4}-[0-9a-fA-F]{12})"));
            const QRegularExpressionMatch guidMatch = guidRe.match(out);
            if (guidMatch.hasMatch()) {
                snap.powerPlanGuid = guidMatch.captured(1).toLower();
            }
            const QRegularExpression nameRe(QStringLiteral("\\(([^\\)]+)\\)"));
            const QRegularExpressionMatch nameMatch = nameRe.match(out);
            const QString rawName = nameMatch.hasMatch() ? nameMatch.captured(1) : QString();
            snap.powerPlanName = friendlyPowerPlanName(snap.powerPlanGuid, rawName);
        } else {
            snap.powerPlanName = QStringLiteral("Desconhecido");
        }
    }

    // Windows gaming flags (read-only)
    {
        QSettings gfxReg(QStringLiteral("HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\GraphicsDrivers"),
                         QSettings::NativeFormat);
        snap.hagsEnabled = (gfxReg.value(QStringLiteral("HwSchMode"), 0).toInt() == 2);

        QSettings gameBarReg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\GameBar"),
                             QSettings::NativeFormat);
        if (gameBarReg.contains(QStringLiteral("AutoGameModeEnabled"))) {
            snap.gameModeEnabled = (gameBarReg.value(QStringLiteral("AutoGameModeEnabled")).toInt() != 0);
        } else {
            // Windows 10/11 defaults Game Mode to enabled when key is absent
            snap.gameModeEnabled = true;
        }

        QSettings dvrReg(QStringLiteral("HKEY_CURRENT_USER\\System\\GameConfigStore"),
                         QSettings::NativeFormat);
        snap.gameDvrDisabled = (dvrReg.value(QStringLiteral("GameDVR_Enabled"), 1).toInt() == 0);
    }
#elif defined(Q_OS_LINUX)
    // CPU name from /proc/cpuinfo
    {
        QFile cpuFile(QStringLiteral("/proc/cpuinfo"));
        if (cpuFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            while (!cpuFile.atEnd()) {
                const QByteArray line = cpuFile.readLine();
                if (line.startsWith("model name")) {
                    const int idx = line.indexOf(':');
                    if (idx > 0) {
                        snap.cpuName = QString::fromUtf8(line.mid(idx + 1)).trimmed();
                        break;
                    }
                }
            }
        }
    }

    // RAM from /proc/meminfo
    {
        QFile memFile(QStringLiteral("/proc/meminfo"));
        if (memFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qulonglong totalKb = 0;
            qulonglong availKb = 0;
            while (!memFile.atEnd()) {
                const QByteArray line = memFile.readLine();
                if (line.startsWith("MemTotal:")) {
                    totalKb = line.mid(9).trimmed().split(' ').first().toULongLong();
                } else if (line.startsWith("MemAvailable:")) {
                    availKb = line.mid(13).trimmed().split(' ').first().toULongLong();
                }
            }
            snap.ramTotalGb = static_cast<double>(totalKb) / (1024.0 * 1024.0);
            snap.ramFreeGb = static_cast<double>(availKb) / (1024.0 * 1024.0);
        }
    }

    // Battery presence
    {
        QDir psDir(QStringLiteral("/sys/class/power_supply"));
        const QStringList entries = psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
        for (const QString& e : entries) {
            if (e.startsWith(QLatin1String("BAT"))) {
                snap.isLaptop = true;
                QFile statusFile(psDir.filePath(e + QStringLiteral("/status")));
                if (statusFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    const QString st = QString::fromUtf8(statusFile.readAll()).trimmed();
                    if (st.compare(QStringLiteral("Discharging"), Qt::CaseInsensitive) == 0) {
                        snap.onBattery = true;
                    }
                }
                break;
            }
        }
    }

    // GPU vendor from sysfs DRM
    {
        QDir drmDir(QStringLiteral("/sys/class/drm"));
        const QStringList cards = drmDir.entryList(QStringList() << QStringLiteral("card?"), QDir::Dirs);
        for (const QString& card : cards) {
            QFile vendorFile(drmDir.filePath(card + QStringLiteral("/device/vendor")));
            if (vendorFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                const QString vid = QString::fromUtf8(vendorFile.readAll()).trimmed().toLower();
                if (vid == QLatin1String("0x10de")) {
                    snap.gpuVendor = QStringLiteral("NVIDIA");
                    snap.gpuName = QStringLiteral("GPU NVIDIA (Linux)");
                    break;
                }
                if (vid == QLatin1String("0x1002")) {
                    snap.gpuVendor = QStringLiteral("AMD");
                    snap.gpuName = QStringLiteral("GPU AMD Radeon (Linux)");
                    break;
                }
                if (vid == QLatin1String("0x8086") && snap.gpuVendor.isEmpty()) {
                    snap.gpuVendor = QStringLiteral("Intel");
                    snap.gpuName = QStringLiteral("GPU Intel (Linux)");
                }
            }
        }
        if (snap.gpuName.isEmpty()) {
            snap.gpuName = QStringLiteral("GPU não identificada");
            snap.gpuVendor = QStringLiteral("Outro");
        }
        snap.recommendedEncoder = encoderForVendor(snap.gpuVendor);
    }

    snap.powerPlanName = QStringLiteral("Gerido pelo Linux");
#elif defined(Q_OS_MACOS)
    {
        char cpuBuf[256] = {};
        size_t cpuSize = sizeof(cpuBuf) - 1;
        if (sysctlbyname("machdep.cpu.brand_string", cpuBuf, &cpuSize, nullptr, 0) == 0 && cpuSize > 0) {
            snap.cpuName = QString::fromUtf8(cpuBuf).trimmed();
        }
        uint64_t memBytes = 0;
        size_t memSize = sizeof(memBytes);
        if (sysctlbyname("hw.memsize", &memBytes, &memSize, nullptr, 0) == 0 && memBytes > 0) {
            snap.ramTotalGb = static_cast<double>(memBytes) / (1024.0 * 1024.0 * 1024.0);
        }
    }
    snap.gpuName = QStringLiteral("GPU do Sistema (macOS)");
    snap.gpuVendor = QStringLiteral("Outro");
    snap.recommendedEncoder = QStringLiteral("VideoToolbox / Auto");
    snap.powerPlanName = QStringLiteral("Gerido pelo macOS");
#else
    snap.cpuName = QSysInfo::currentCpuArchitecture();
    snap.gpuName = QStringLiteral("GPU do Sistema");
    snap.gpuVendor = QStringLiteral("Outro");
    snap.recommendedEncoder = QStringLiteral("VideoToolbox / Auto");
    snap.powerPlanName = QStringLiteral("Gerido pelo SO");
#endif

    if (snap.cpuName.isEmpty()) {
        snap.cpuName = QSysInfo::currentCpuArchitecture();
    }
    if (snap.gpuName.isEmpty()) {
        snap.gpuName = QStringLiteral("GPU não identificada");
        snap.gpuVendor = QStringLiteral("Outro");
        snap.recommendedEncoder = QStringLiteral("Software / Auto");
    }

    return snap;
}

class OptimizerScanRunnable : public QRunnable
{
public:
    explicit OptimizerScanRunnable(QPointer<SystemOptimizer> target)
        : m_target(target)
    {
        setAutoDelete(true);
    }

    void run() override
    {
        const SystemOptimizer::ProfileSnapshot snap = collectProfileSnapshot();
        if (m_target) {
            QMetaObject::invokeMethod(
                m_target,
                [target = m_target, snap]() {
                    if (target) {
                        target->applyScanSnapshot(snap);
                    }
                },
                Qt::QueuedConnection);
        }
    }

private:
    QPointer<SystemOptimizer> m_target;
};

class TempCleanRunnable : public QRunnable
{
public:
    explicit TempCleanRunnable(QPointer<SystemOptimizer> target)
        : m_target(target)
    {
        setAutoDelete(true);
    }

    void run() override
    {
        const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        const QDateTime cutoff = QDateTime::currentDateTimeUtc().addSecs(-kMinTempAgeSeconds);
        int deletedCount = 0;
        qint64 freedBytes = 0;
        int seen = 0;

        if (!tempDir.isEmpty() && QDir(tempDir).exists()) {
            QDirIterator it(tempDir, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext() && seen < kMaxTempScanEntries) {
                const QString path = it.next();
                const QFileInfo fi = it.fileInfo();
                ++seen;
                if (fi.lastModified().toUTC() > cutoff) {
                    continue;
                }
                const qint64 size = fi.size();
                if (QFile::remove(path)) {
                    ++deletedCount;
                    freedBytes += size;
                }
            }
        }

        const double freedMb = static_cast<double>(freedBytes) / (1024.0 * 1024.0);
        const double remainingMb = scanTempDirectoryMb();
        if (m_target) {
            QMetaObject::invokeMethod(
                m_target,
                [target = m_target, deletedCount, freedMb, remainingMb]() {
                    if (target) {
                        target->applyTempCleanResult(deletedCount, freedMb, remainingMb);
                    }
                },
                Qt::QueuedConnection);
        }
    }

private:
    QPointer<SystemOptimizer> m_target;
};

QVariantMap makeRecommendation(const QString& id,
                               const QString& severity,
                               const QString& title,
                               const QString& detail,
                               const QString& actionId = QString(),
                               const QString& actionLabel = QString())
{
    QVariantMap m;
    m.insert(QStringLiteral("id"), id);
    m.insert(QStringLiteral("severity"), severity);
    m.insert(QStringLiteral("title"), title);
    m.insert(QStringLiteral("detail"), detail);
    m.insert(QStringLiteral("actionId"), actionId);
    m.insert(QStringLiteral("actionLabel"), actionLabel);
    return m;
}

} // namespace

SystemOptimizer::SystemOptimizer(QObject* parent)
    : QObject(parent)
{
    // Pre-populate DNS targets so UI always shows clean cards
    const QList<QPair<QString, QString>> servers = {
        {QStringLiteral("Cloudflare"), QStringLiteral("1.1.1.1")},
        {QStringLiteral("Google DNS"), QStringLiteral("8.8.8.8")},
        {QStringLiteral("Quad9"), QStringLiteral("9.9.9.9")},
        {QStringLiteral("OpenDNS"), QStringLiteral("208.67.222.222")}
    };
    for (const auto& s : servers) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), s.first);
        row.insert(QStringLiteral("ip"), s.second);
        row.insert(QStringLiteral("latencyMs"), -1);
        row.insert(QStringLiteral("reachable"), false);
        row.insert(QStringLiteral("best"), false);
        m_dnsResults.append(row);
    }

    QTimer::singleShot(400, this, &SystemOptimizer::refreshProfile);
}

SystemOptimizer::~SystemOptimizer()
{
    restoreSavedBoostState();
}

bool SystemOptimizer::isWindows() const
{
#ifdef Q_OS_WIN32
    return true;
#else
    return false;
#endif
}

void SystemOptimizer::setStatusMessage(const QString& msg)
{
    if (m_statusMessage != msg) {
        m_statusMessage = msg;
        emit statusMessageChanged();
    }
}

void SystemOptimizer::refreshProfile()
{
    if (m_scanning) {
        return;
    }
    m_scanning = true;
    emit scanningChanged();
    setStatusMessage(QStringLiteral("A detetar hardware e definições deste PC…"));

    QThreadPool::globalInstance()->start(new OptimizerScanRunnable(this));
}

void SystemOptimizer::applyScanSnapshot(const ProfileSnapshot& snapshot)
{
    m_profile = snapshot;
    m_scanning = false;
    rebuildRecommendations();
    emit scanningChanged();
    emit profileChanged();
    setStatusMessage(QStringLiteral("Perfil deste PC analisado com sucesso."));
}

void SystemOptimizer::rebuildRecommendations()
{
    QVariantList list;
    int score = 100;

    // 1. Hardware profile summary badge
    const QString formFactor = m_profile.isLaptop
        ? (m_profile.onBattery ? QStringLiteral("Portátil (Bateria)") : QStringLiteral("Portátil (Tomada)"))
        : QStringLiteral("Desktop");
    const int roundedRam = qRound(m_profile.ramTotalGb);
    QString tier;
    if (m_profile.gpuVendor == QLatin1String("NVIDIA") || m_profile.gpuVendor == QLatin1String("AMD")) {
        tier = roundedRam >= 16 ? QStringLiteral("Gaming") : QStringLiteral("Dedicado");
    } else if (roundedRam <= 8) {
        tier = QStringLiteral("Entrada");
    } else {
        tier = QStringLiteral("Geral");
    }
    m_profileSummary = QStringLiteral("%1 %2 · %3 · %4 GB RAM")
                           .arg(formFactor, tier, m_profile.gpuVendor, QString::number(roundedRam));

    // 2. Encoder check
    if (m_profile.gpuVendor == QLatin1String("NVIDIA") ||
        m_profile.gpuVendor == QLatin1String("AMD") ||
        m_profile.gpuVendor == QLatin1String("Intel")) {
        list.append(makeRecommendation(
            QStringLiteral("encoder"),
            QStringLiteral("ok"),
            QStringLiteral("Codificação por hardware detetada: %1").arg(m_profile.recommendedEncoder),
            QStringLiteral("GPU encontrada: %1. Usa descodificação/codificação por hardware para mínima latência no streaming.")
                .arg(m_profile.gpuName)));
    } else {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("encoder"),
            QStringLiteral("tip"),
            QStringLiteral("GPU dedicada não identificada"),
            QStringLiteral("Atualiza os drivers da tua placa gráfica para tirar partido de aceleração por hardware (NVENC / AMF / QuickSync).")));
    }

    // 3. Battery warning for laptops
    if (m_profile.isLaptop && m_profile.onBattery) {
        score -= 15;
        list.append(makeRecommendation(
            QStringLiteral("battery"),
            QStringLiteral("warn"),
            QStringLiteral("Portátil a funcionar com bateria"),
            QStringLiteral("Liga o carregador antes de jogar ou fazer streaming. O Modo Jogo Seguro não altera o plano de energia enquanto estiveres na bateria.")));
    }

    // 4. Network type recommendation
    if (m_profile.networkType == QLatin1String("Ethernet")) {
        list.append(makeRecommendation(
            QStringLiteral("network"),
            QStringLiteral("ok"),
            QStringLiteral("Ligação por cabo Ethernet detetada"),
            QStringLiteral("Ideal para game streaming estável e baixa latência (sem interferências de Wi-Fi).")));
    } else if (m_profile.networkType == QLatin1String("Wi-Fi")) {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("network"),
            QStringLiteral("warn"),
            QStringLiteral("Ligação via Wi-Fi detetada"),
            QStringLiteral("Para menor latência e zero quedas de frames no Luar Play, prefere cabo Ethernet ou Wi-Fi 5 GHz/6 GHz perto do router."),
            QStringLiteral("dns_bench"),
            QStringLiteral("Testar DNS")));
    }

    // 5. RAM check
    if (m_profile.ramTotalGb > 0.0 && m_profile.ramTotalGb < 8.5) {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("ram"),
            QStringLiteral("tip"),
            QStringLiteral("Memória RAM moderada (%1 GB)").arg(roundedRam),
            QStringLiteral("Fecha separadores pesados do browser antes de jogar. Evita ferramentas que limpam o cache de RAM à força — isso pode causar engasgos.")));
    } else if (m_profile.ramTotalGb >= 15.0) {
        list.append(makeRecommendation(
            QStringLiteral("ram"),
            QStringLiteral("ok"),
            QStringLiteral("Memória RAM confortável (%1 GB)").arg(roundedRam),
            QStringLiteral("O Windows gere o cache de memória de forma eficiente — não uses programas externos como EmptyStandbyList.")));
    }

    // 6. Windows-specific safe gaming checks
#ifdef Q_OS_WIN32
    if (!m_profile.gameModeEnabled) {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("gamemode"),
            QStringLiteral("warn"),
            QStringLiteral("Modo de Jogo do Windows desativado"),
            QStringLiteral("Ativar o Modo de Jogo nativo prioriza jogos sem desligar serviços essenciais do Windows."),
            QStringLiteral("enable_gamemode"),
            QStringLiteral("Ativar Modo de Jogo")));
    } else {
        list.append(makeRecommendation(
            QStringLiteral("gamemode"),
            QStringLiteral("ok"),
            QStringLiteral("Modo de Jogo do Windows ativo"),
            QStringLiteral("Configuração nativa ideal para jogos e streaming estáveis.")));
    }

    if (!m_profile.gameDvrDisabled) {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("gamedvr"),
            QStringLiteral("warn"),
            QStringLiteral("Gravação em segundo plano (Game DVR) ativa"),
            QStringLiteral("O Game DVR pode consumir GPU/encoder em paralelo com jogos ou Sunshine. Podes desativá-lo com segurança (HKCU, sem administrador)."),
            QStringLiteral("disable_dvr"),
            QStringLiteral("Desativar Game DVR")));
    } else {
        list.append(makeRecommendation(
            QStringLiteral("gamedvr"),
            QStringLiteral("ok"),
            QStringLiteral("Game DVR desativado"),
            QStringLiteral("Sem gravação em segundo plano a competir com o teu jogo ou streaming.")));
    }

    if (m_profile.hagsEnabled && m_profile.gpuVendor == QLatin1String("NVIDIA")) {
        list.append(makeRecommendation(
            QStringLiteral("hags"),
            QStringLiteral("ok"),
            QStringLiteral("HAGS ativo (ideal para GPU NVIDIA)"),
            QStringLiteral("Mantém o Agendamento de GPU Acelerado por Hardware ligado para melhor desempenho em DX12 e DLSS.")));
    }

    const QString lowerGuid = m_profile.powerPlanGuid.toLower();
    if (!m_profile.onBattery && (lowerGuid == QLatin1String(kGuidBalanced) || lowerGuid == QLatin1String(kGuidPowerSaver))) {
        score -= 5;
        list.append(makeRecommendation(
            QStringLiteral("power"),
            QStringLiteral("tip"),
            QStringLiteral("Plano de energia atual: %1").arg(m_profile.powerPlanName),
            QStringLiteral("Podes ativar o Modo Jogo Seguro para mudar temporariamente para Alto Desempenho e restaurar automaticamente ao sair."),
            QStringLiteral("boost"),
            m_gameBoostActive ? QStringLiteral("Desativar Modo Jogo") : QStringLiteral("Ativar Modo Jogo")));
    } else {
        list.append(makeRecommendation(
            QStringLiteral("power"),
            QStringLiteral("ok"),
            QStringLiteral("Plano de energia respeitado: %1").arg(m_profile.powerPlanName),
            QStringLiteral("O Luar Play não altera planos personalizados nem de alto desempenho já configurados por ti.")));
    }
#endif

    // 7. Disk space & safe temp files
    if (m_profile.diskTotalGb > 0.0 && m_profile.diskFreeGb < 15.0) {
        score -= 10;
        list.append(makeRecommendation(
            QStringLiteral("disk"),
            QStringLiteral("warn"),
            QStringLiteral("Pouco espaço livre no disco (%1 GB)").arg(QString::number(m_profile.diskFreeGb, 'f', 1)),
            QStringLiteral("Liberta espaço no disco principal para evitar quedas de desempenho e falhas em atualizações.")));
    }

    if (m_profile.tempSizeMb >= 300.0) {
        score -= 5;
        list.append(makeRecommendation(
            QStringLiteral("temp"),
            QStringLiteral("tip"),
            QStringLiteral("%1 MB em ficheiros temporários (%TEMP%)").arg(QString::number(m_profile.tempSizeMb, 'f', 0)),
            QStringLiteral("Podes limpar ficheiros temporários antigos (>5 min) com segurança — nunca apaga a Reciclagem nem documentos."),
            QStringLiteral("clean_temp"),
            QStringLiteral("Limpar Temporários")));
    }

    m_healthScore = qBound(0, score, 100);
    m_recommendations = list;
}

void SystemOptimizer::setGameBoostActive(bool active)
{
    if (m_gameBoostActive == active) {
        return;
    }

    if (!active) {
        restoreSavedBoostState();
        m_gameBoostActive = false;
        emit gameBoostActiveChanged();
        setStatusMessage(QStringLiteral("Modo Jogo Seguro desativado — definições originais restauradas."));
        refreshProfile();
        return;
    }

#ifdef Q_OS_WIN32
    // 1. Safe process priority bump (ABOVE_NORMAL, never HIGH/REALTIME)
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);

    // 2. Ensure Windows Game Mode (HKCU, zero admin)
    QSettings gameBarReg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\GameBar"),
                         QSettings::NativeFormat);
    m_hasSavedGameMode = true;
    m_savedGameModeWasSet = gameBarReg.contains(QStringLiteral("AutoGameModeEnabled"));
    m_savedGameModeValue = gameBarReg.value(QStringLiteral("AutoGameModeEnabled"), 1).toInt();
    gameBarReg.setValue(QStringLiteral("AutoGameModeEnabled"), 1);
    gameBarReg.sync();

    // 3. Only switch Balanced / Power Saver when plugged in; leave custom plans untouched
    QString powerNote;
    const QString lowerGuid = m_profile.powerPlanGuid.toLower();
    if (!m_profile.onBattery &&
        (lowerGuid == QLatin1String(kGuidBalanced) || lowerGuid == QLatin1String(kGuidPowerSaver))) {
        QProcess proc;
        proc.start(QStringLiteral("powercfg.exe"),
                   QStringList() << QStringLiteral("/setactive") << QString::fromLatin1(kGuidHighPerf));
        if (proc.waitForFinished(3000) && proc.exitCode() == 0) {
            m_hasSavedPowerPlan = true;
            m_savedPowerPlanGuid = m_profile.powerPlanGuid;
            powerNote = QStringLiteral(" Plano Alto Desempenho ativado temporariamente.");
        } else {
            powerNote = QStringLiteral(" Plano de energia gerido pelo Windows (Modern Standby).");
        }
    } else {
        powerNote = QStringLiteral(" Plano atual (%1) mantido intacto.").arg(m_profile.powerPlanName);
    }

    m_gameBoostActive = true;
    emit gameBoostActiveChanged();
    setStatusMessage(QStringLiteral("Modo Jogo Seguro ativo (prioridade AboveNormal + Game Mode).%1").arg(powerNote));
    refreshProfile();
#else
    m_gameBoostActive = true;
    emit gameBoostActiveChanged();
    setStatusMessage(QStringLiteral("Modo Jogo Seguro ativo neste sistema."));
#endif
}

void SystemOptimizer::restoreSavedBoostState()
{
#ifdef Q_OS_WIN32
    SetPriorityClass(GetCurrentProcess(), NORMAL_PRIORITY_CLASS);

    if (m_hasSavedGameMode) {
        QSettings gameBarReg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\GameBar"),
                             QSettings::NativeFormat);
        if (m_savedGameModeWasSet) {
            gameBarReg.setValue(QStringLiteral("AutoGameModeEnabled"), m_savedGameModeValue);
        } else {
            gameBarReg.remove(QStringLiteral("AutoGameModeEnabled"));
        }
        gameBarReg.sync();
        m_hasSavedGameMode = false;
    }

    if (m_hasSavedPowerPlan && !m_savedPowerPlanGuid.isEmpty()) {
        QProcess proc;
        proc.start(QStringLiteral("powercfg.exe"),
                   QStringList() << QStringLiteral("/setactive") << m_savedPowerPlanGuid);
        proc.waitForFinished(3000);
        m_hasSavedPowerPlan = false;
        m_savedPowerPlanGuid.clear();
    }
#endif
}

void SystemOptimizer::toggleGameDvr()
{
#ifdef Q_OS_WIN32
    const bool newDisable = !m_profile.gameDvrDisabled;
    const int val = newDisable ? 0 : 1;

    QSettings dvrStore(QStringLiteral("HKEY_CURRENT_USER\\System\\GameConfigStore"),
                       QSettings::NativeFormat);
    dvrStore.setValue(QStringLiteral("GameDVR_Enabled"), val);
    dvrStore.sync();

    QSettings dvrApp(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\GameDVR"),
                     QSettings::NativeFormat);
    dvrApp.setValue(QStringLiteral("AppCaptureEnabled"), val);
    dvrApp.sync();

    m_profile.gameDvrDisabled = newDisable;
    rebuildRecommendations();
    emit profileChanged();
    setStatusMessage(newDisable
                         ? QStringLiteral("Game DVR desativado com segurança (HKCU).")
                         : QStringLiteral("Game DVR reativado."));
#else
    setStatusMessage(QStringLiteral("Game DVR aplica-se apenas ao Windows."));
#endif
}

void SystemOptimizer::enableWindowsGameMode()
{
#ifdef Q_OS_WIN32
    QSettings gameBarReg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\GameBar"),
                         QSettings::NativeFormat);
    gameBarReg.setValue(QStringLiteral("AutoGameModeEnabled"), 1);
    gameBarReg.sync();

    m_profile.gameModeEnabled = true;
    rebuildRecommendations();
    emit profileChanged();
    setStatusMessage(QStringLiteral("Modo de Jogo nativo do Windows ativado."));
#else
    setStatusMessage(QStringLiteral("Modo de Jogo do Windows aplica-se apenas ao Windows."));
#endif
}

void SystemOptimizer::runDnsBenchmark()
{
    if (m_dnsTesting) {
        return;
    }
    m_dnsTesting = true;
    emit dnsTestingChanged();
    setStatusMessage(QStringLiteral("A medir latência real dos servidores DNS…"));

    struct DnsTarget {
        QString name;
        QString ip;
    };
    const QList<DnsTarget> targets = {
        {QStringLiteral("Cloudflare"), QStringLiteral("1.1.1.1")},
        {QStringLiteral("Google DNS"), QStringLiteral("8.8.8.8")},
        {QStringLiteral("Quad9"), QStringLiteral("9.9.9.9")},
        {QStringLiteral("OpenDNS"), QStringLiteral("208.67.222.222")}
    };

    struct BenchState {
        int remaining = 0;
        QVariantList results;
    };
    auto state = std::make_shared<BenchState>();
    state->remaining = targets.size();

    QPointer<SystemOptimizer> self(this);
    auto finishOne = [self, state](const QString& name, const QString& ip, int latencyMs, bool reachable) {
        QVariantMap row;
        row.insert(QStringLiteral("name"), name);
        row.insert(QStringLiteral("ip"), ip);
        row.insert(QStringLiteral("latencyMs"), latencyMs);
        row.insert(QStringLiteral("reachable"), reachable);
        row.insert(QStringLiteral("best"), false);
        state->results.append(row);
        state->remaining -= 1;

        if (state->remaining == 0 && self) {
            std::sort(state->results.begin(), state->results.end(), [](const QVariant& a, const QVariant& b) {
                const QVariantMap ma = a.toMap();
                const QVariantMap mb = b.toMap();
                const bool ra = ma.value(QStringLiteral("reachable")).toBool();
                const bool rb = mb.value(QStringLiteral("reachable")).toBool();
                if (ra != rb) {
                    return ra;
                }
                return ma.value(QStringLiteral("latencyMs")).toInt() < mb.value(QStringLiteral("latencyMs")).toInt();
            });

            if (!state->results.isEmpty()) {
                QVariantMap first = state->results.first().toMap();
                if (first.value(QStringLiteral("reachable")).toBool()) {
                    first.insert(QStringLiteral("best"), true);
                    state->results[0] = first;
                    self->setStatusMessage(QStringLiteral("DNS mais rápido agora: %1 (%2) — %3 ms.")
                                               .arg(first.value(QStringLiteral("name")).toString(),
                                                    first.value(QStringLiteral("ip")).toString(),
                                                    QString::number(first.value(QStringLiteral("latencyMs")).toInt())));
                } else {
                    self->setStatusMessage(QStringLiteral("Nenhum servidor DNS respondeu na porta 53."));
                }
            }

            self->m_dnsResults = state->results;
            self->m_dnsTesting = false;
            emit self->dnsResultsChanged();
            emit self->dnsTestingChanged();
        }
    };

    for (const DnsTarget& t : targets) {
        QTcpSocket* sock = new QTcpSocket(this);
        auto timer = std::make_shared<QElapsedTimer>();
        auto done = std::make_shared<bool>(false);
        timer->start();

        QObject::connect(sock, &QTcpSocket::connected, this, [sock, timer, done, finishOne, t]() {
            if (*done) {
                return;
            }
            *done = true;
            const int ms = static_cast<int>(timer->elapsed());
            sock->abort();
            sock->deleteLater();
            finishOne(t.name, t.ip, ms, true);
        });

        QTimer::singleShot(kDnsTimeoutMs, sock, [sock, done, finishOne, t]() {
            if (*done) {
                return;
            }
            *done = true;
            sock->abort();
            sock->deleteLater();
            finishOne(t.name, t.ip, -1, false);
        });

        sock->connectToHost(t.ip, 53);
    }
}

void SystemOptimizer::flushDnsCache()
{
#ifdef Q_OS_WIN32
    QProcess proc;
    proc.start(QStringLiteral("ipconfig.exe"), QStringList() << QStringLiteral("/flushdns"));
    if (proc.waitForFinished(4000) && proc.exitCode() == 0) {
        setStatusMessage(QStringLiteral("Cache DNS do Windows limpa com sucesso."));
    } else {
        setStatusMessage(QStringLiteral("Não foi possível limpar a cache DNS neste momento."));
    }
#else
    setStatusMessage(QStringLiteral("Limpeza rápida de cache DNS disponível no Windows."));
#endif
}

void SystemOptimizer::cleanSafeTempFiles()
{
    if (m_cleaningTemp) {
        return;
    }
    m_cleaningTemp = true;
    emit cleaningTempChanged();
    setStatusMessage(QStringLiteral("A limpar ficheiros temporários antigos (>5 min) em %TEMP%…"));

    QThreadPool::globalInstance()->start(new TempCleanRunnable(this));
}

void SystemOptimizer::applyTempCleanResult(int deletedCount, double freedMb, double remainingMb)
{
    m_cleaningTemp = false;
    m_profile.tempSizeMb = remainingMb;
    rebuildRecommendations();
    emit cleaningTempChanged();
    emit profileChanged();
    setStatusMessage(QStringLiteral("Limpeza concluída: %1 ficheiros removidos (%2 MB libertados).")
                         .arg(QString::number(deletedCount), QString::number(freedMb, 'f', 1)));
}

void SystemOptimizer::openRestorePointDialog()
{
#ifdef Q_OS_WIN32
    const bool ok = QProcess::startDetached(QStringLiteral("SystemPropertiesProtection.exe"), QStringList());
    setStatusMessage(ok
                         ? QStringLiteral("Janela oficial de Pontos de Restauro do Windows aberta.")
                         : QStringLiteral("Não foi possível abrir a proteção do sistema."));
#else
    setStatusMessage(QStringLiteral("Pontos de Restauro nativos estão disponíveis apenas no Windows."));
#endif
}

void SystemOptimizer::applyAction(const QString& actionId)
{
    if (actionId == QLatin1String("boost")) {
        setGameBoostActive(!m_gameBoostActive);
    } else if (actionId == QLatin1String("disable_dvr")) {
        toggleGameDvr();
    } else if (actionId == QLatin1String("enable_gamemode")) {
        enableWindowsGameMode();
    } else if (actionId == QLatin1String("clean_temp")) {
        cleanSafeTempFiles();
    } else if (actionId == QLatin1String("dns_bench")) {
        runDnsBenchmark();
    } else if (actionId == QLatin1String("flush_dns")) {
        flushDnsCache();
    } else if (actionId == QLatin1String("restore_point")) {
        openRestorePointDialog();
    }
}
