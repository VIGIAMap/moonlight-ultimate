#include "sunshinehostmanager.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHostAddress>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QProcess>
#include <QStandardPaths>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>

namespace {
constexpr quint16 kSunshineHttpPort = 47989;
constexpr quint16 kSunshineWebUiPort = 47990;
constexpr int kProbeTimeoutMs = 800;
constexpr int kActionRefreshDelayMs = 1500;
constexpr quint32 kTailscaleNetMask = 0xFFC00000U;
constexpr quint32 kTailscaleNetBase = 0x64400000U; // 100.64.0.0/10
}

SunshineHostManager::SunshineHostManager(QObject* parent)
    : QObject(parent)
    , m_statusText(tr("A verificar estado do Host…"))
{
}

QString SunshineHostManager::detectExecutable() const
{
    QStringList candidates;

    const QString pathHit = QStandardPaths::findExecutable(QStringLiteral("sunshine"));
    if (!pathHit.isEmpty()) {
        candidates.append(pathHit);
    }

    const QString appDir = QCoreApplication::applicationDirPath();
#ifdef Q_OS_WIN
    candidates.append(appDir + QStringLiteral("/sunshine/sunshine.exe"));
    candidates.append(QStringLiteral("C:/Program Files/Sunshine/sunshine.exe"));
    candidates.append(QStringLiteral("C:/Program Files (x86)/Sunshine/sunshine.exe"));
    const QString localAppData = qEnvironmentVariable("LOCALAPPDATA");
    if (!localAppData.isEmpty()) {
        candidates.append(localAppData + QStringLiteral("/Programs/Sunshine/sunshine.exe"));
    }
#elif defined(Q_OS_MACOS)
    candidates.append(appDir + QStringLiteral("/sunshine/sunshine"));
    candidates.append(QStringLiteral("/opt/homebrew/bin/sunshine"));
    candidates.append(QStringLiteral("/usr/local/bin/sunshine"));
    candidates.append(QStringLiteral("/Applications/Sunshine.app/Contents/MacOS/sunshine"));
#else
    candidates.append(appDir + QStringLiteral("/sunshine/sunshine"));
    candidates.append(QStringLiteral("/usr/bin/sunshine"));
    candidates.append(QStringLiteral("/usr/local/bin/sunshine"));
    candidates.append(QDir::homePath() + QStringLiteral("/.local/bin/sunshine"));
#endif

    for (const QString& candidate : candidates) {
        QFileInfo info(candidate);
        if (info.exists() && info.isFile()) {
            return info.absoluteFilePath();
        }
    }
    return QString();
}

void SunshineHostManager::refreshNetworkAddresses()
{
    QStringList lanIps;
    QString detectedTailscale;

    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }

        const QList<QNetworkAddressEntry> entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol || addr.isLoopback()) {
                continue;
            }
            const quint32 ipv4 = addr.toIPv4Address();
            const QString ipStr = addr.toString();
            if ((ipv4 & kTailscaleNetMask) == kTailscaleNetBase) {
                if (detectedTailscale.isEmpty()) {
                    detectedTailscale = ipStr;
                }
            } else if (!lanIps.contains(ipStr)) {
                lanIps.append(ipStr);
            }
        }
    }

    const QString primaryLan = lanIps.isEmpty() ? QString() : lanIps.first();
    if (m_localIps != lanIps) {
        m_localIps = lanIps;
        emit localIpsChanged();
    }
    if (m_localIp != primaryLan) {
        m_localIp = primaryLan;
        emit localIpChanged();
    }
    if (m_tailscaleIp != detectedTailscale) {
        m_tailscaleIp = detectedTailscale;
        emit tailscaleIpChanged();
    }
}

void SunshineHostManager::refreshStatus()
{
    const QString detected = detectExecutable();
    const bool installedNow = !detected.isEmpty();

    if (m_executablePath != detected) {
        m_executablePath = detected;
        emit executablePathChanged();
    }
    if (m_installed != installedNow) {
        m_installed = installedNow;
        emit installedChanged();
    }

    refreshNetworkAddresses();
    probeLocalPorts();
}

void SunshineHostManager::probeLocalPorts()
{
    const int generation = ++m_probeGeneration;
    m_probeHostDone = false;
    m_probeWebDone = false;
    m_probeHostOk = false;
    m_probeWebOk = false;

    auto startProbe = [this, generation](quint16 port, bool isWebUi) {
        QTcpSocket* socket = new QTcpSocket(this);
        QTimer* timer = new QTimer(this);
        timer->setSingleShot(true);

        auto finish = [this, socket, timer, generation, isWebUi](bool ok) {
            if (socket->property("probeFinished").toBool()) {
                return;
            }
            socket->setProperty("probeFinished", true);
            timer->stop();
            socket->abort();
            socket->deleteLater();
            timer->deleteLater();

            if (generation != m_probeGeneration) {
                return;
            }
            if (isWebUi) {
                m_probeWebOk = ok;
                m_probeWebDone = true;
            } else {
                m_probeHostOk = ok;
                m_probeHostDone = true;
            }
            finalizeProbeIfReady();
        };

        connect(socket, &QTcpSocket::connected, this, [finish]() {
            finish(true);
        });
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        connect(socket, &QAbstractSocket::errorOccurred, this, [finish](QAbstractSocket::SocketError) {
            finish(false);
        });
#else
        connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, [finish](QAbstractSocket::SocketError) {
            finish(false);
        });
#endif
        connect(timer, &QTimer::timeout, this, [finish]() {
            finish(false);
        });

        timer->start(kProbeTimeoutMs);
        socket->connectToHost(QHostAddress(QHostAddress::LocalHost), port);
    };

    startProbe(kSunshineHttpPort, false);
    startProbe(kSunshineWebUiPort, true);
}

void SunshineHostManager::finalizeProbeIfReady()
{
    if (!m_probeHostDone || !m_probeWebDone) {
        return;
    }

    if (m_running != m_probeHostOk) {
        m_running = m_probeHostOk;
        emit runningChanged();
    }
    if (m_webUiReachable != m_probeWebOk) {
        m_webUiReachable = m_probeWebOk;
        emit webUiReachableChanged();
    }

    if (m_running) {
        setStatusText(m_webUiReachable
                      ? tr("Host ativo — pronto para receber ligações (LAN / Tailscale).")
                      : tr("Host ativo na porta 47989."));
    } else if (m_installed) {
        setStatusText(tr("Sunshine detetado neste computador, mas está parado."));
    } else {
        setStatusText(tr("Sunshine não encontrado. Instale o Sunshine para partilhar este PC."));
    }
    setBusy(false);
}

void SunshineHostManager::setStatusText(const QString& text)
{
    if (m_statusText != text) {
        m_statusText = text;
        emit statusTextChanged();
    }
}

void SunshineHostManager::setBusy(bool busy)
{
    if (m_busy != busy) {
        m_busy = busy;
        emit busyChanged();
    }
}

void SunshineHostManager::startHost()
{
    if (m_busy) {
        return;
    }
    setBusy(true);
    setStatusText(tr("A iniciar o Sunshine…"));

#ifdef Q_OS_WIN
    QProcess* svcProc = new QProcess(this);
    connect(svcProc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, svcProc](int exitCode, QProcess::ExitStatus exitStatus) {
        svcProc->deleteLater();
        if ((exitStatus != QProcess::NormalExit || exitCode != 0) && !m_executablePath.isEmpty()) {
            QProcess::startDetached(m_executablePath, QStringList());
        }
        QTimer::singleShot(kActionRefreshDelayMs, this, &SunshineHostManager::refreshStatus);
    });
    svcProc->start(QStringLiteral("sc.exe"),
                   QStringList() << QStringLiteral("start") << QStringLiteral("SunshineService"));
    if (!svcProc->waitForStarted(300)) {
        svcProc->deleteLater();
        if (!m_executablePath.isEmpty()) {
            QProcess::startDetached(m_executablePath, QStringList());
        }
        QTimer::singleShot(kActionRefreshDelayMs, this, &SunshineHostManager::refreshStatus);
    }
    return;
#elif defined(Q_OS_LINUX)
    const bool svcOk = QProcess::startDetached(
        QStringLiteral("systemctl"),
        QStringList() << QStringLiteral("--user") << QStringLiteral("start") << QStringLiteral("sunshine"));
    if (!svcOk && !m_executablePath.isEmpty()) {
        QProcess::startDetached(m_executablePath, QStringList());
    }
#else
    if (!m_executablePath.isEmpty()) {
        QProcess::startDetached(m_executablePath, QStringList());
    }
#endif

    QTimer::singleShot(kActionRefreshDelayMs, this, &SunshineHostManager::refreshStatus);
}

void SunshineHostManager::stopHost()
{
    if (m_busy) {
        return;
    }
    setBusy(true);
    setStatusText(tr("A parar o Sunshine…"));

#ifdef Q_OS_WIN
    QProcess::startDetached(
        QStringLiteral("sc.exe"),
        QStringList() << QStringLiteral("stop") << QStringLiteral("SunshineService"));
    QProcess::startDetached(
        QStringLiteral("taskkill.exe"),
        QStringList() << QStringLiteral("/IM") << QStringLiteral("sunshine.exe") << QStringLiteral("/F"));
#elif defined(Q_OS_LINUX)
    QProcess::startDetached(
        QStringLiteral("systemctl"),
        QStringList() << QStringLiteral("--user") << QStringLiteral("stop") << QStringLiteral("sunshine"));
    QProcess::startDetached(
        QStringLiteral("pkill"),
        QStringList() << QStringLiteral("-x") << QStringLiteral("sunshine"));
#else
    QProcess::startDetached(
        QStringLiteral("pkill"),
        QStringList() << QStringLiteral("-x") << QStringLiteral("sunshine"));
#endif

    QTimer::singleShot(kActionRefreshDelayMs, this, &SunshineHostManager::refreshStatus);
}

void SunshineHostManager::openWebUi()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://127.0.0.1:47990")));
}

void SunshineHostManager::openInstallPage()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/LizardByte/Sunshine/releases/latest")));
}

void SunshineHostManager::openTailscalePage()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://tailscale.com/download")));
}

void SunshineHostManager::openSupportPage()
{
    QDesktopServices::openUrl(QUrl(QStringLiteral("https://github.com/VIGIAMap/moonlight-ultimate")));
}

void SunshineHostManager::copyText(const QString& text)
{
    if (text.isEmpty()) {
        return;
    }
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (clipboard != nullptr) {
        clipboard->setText(text);
    }
}
