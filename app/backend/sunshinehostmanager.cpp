#include "sunshinehostmanager.h"
#include "computermanager.h"
#include "luarutils.h"
#include "../settings/streamingpreferences.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QHostAddress>
#include <QHostInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLinearGradient>
#include <QMap>
#include <QPainter>
#include <QPen>
#include <QNetworkAccessManager>
#include <QNetworkAddressEntry>
#include <QNetworkInterface>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

#include <functional>

#ifndef QT_NO_SSL
#include <QSslError>
#endif

#ifdef Q_OS_WIN
#include <Windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <wincrypt.h>
#endif

namespace {
constexpr quint16 kSunshineHttpPort = 47989;
constexpr quint16 kSunshineWebUiPort = 47990;
constexpr quint16 kDefaultInvitePort = 47995;
constexpr int kProbeTimeoutMs = 800;
constexpr int kJoinProbeTimeoutMs = 2500;
constexpr int kJoinAddTimeoutMs = 10000;
constexpr int kApiTimeoutMs = 5000;
constexpr int kActionRefreshDelayMs = 1500;
constexpr int kInviteDurationSeconds = 120;
constexpr int kInviteSocketTimeoutMs = 3000;
constexpr int kInviteMaxBufferBytes = 4096;
constexpr int kInviteMaxFailedAttempts = 5;
constexpr int kPairRequestDelayMs = 400;
constexpr quint32 kTailscaleNetMask = 0xFFC00000U;
constexpr quint32 kTailscaleNetBase = 0x64400000U; // 100.64.0.0/10

const QString kCredGroup = QStringLiteral("SunshineHost");
const QString kCredUserKey = QStringLiteral("username");
const QString kCredPassKey = QStringLiteral("passwordDpapi");
const QString kUiGroup = QStringLiteral("LuarPlay");
const QString kThemeKey = QStringLiteral("themeId");
const QString kMigratedCrimsonKey = QStringLiteral("migratedCrimsonV17");
const QString kMigratedSunsetKey = QStringLiteral("migratedSunsetV22");
const QString kLastSeenVersionKey = QStringLiteral("lastSeenVersion");
const QString kOverlayAutoShowKey = QStringLiteral("overlayAutoShow");
const QString kOverlayCornerKey = QStringLiteral("overlayCorner");
const QString kOverlayCompactKey = QStringLiteral("overlayCompact");
const QString kOverlayOpacityKey = QStringLiteral("overlayOpacity");
const QString kCustomExternalHostKey = QStringLiteral("customExternalHost");
const QString kIncludeExternalInInviteKey = QStringLiteral("includeExternalInInvite");
const QString kCustomCoversGroup = QStringLiteral("LuarPlayCustomCovers");

QString customCoverForName(const QString& appName)
{
    const QString key = appName.trimmed().toLower();
    if (key.isEmpty()) {
        return QString();
    }
    QSettings settings;
    settings.beginGroup(kCustomCoversGroup);
    const QString path = settings.value(key).toString().trimmed();
    settings.endGroup();
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        return path;
    }
    return QString();
}

using LuarUtils::ParsedInvite;
using LuarUtils::constantTimeEquals;
using LuarUtils::isAllowedInvitePeerAddress;
using LuarUtils::isSafeLaunchUri;
using LuarUtils::isValidExternalEndpoint;
using LuarUtils::isValidFourDigitPin;
using LuarUtils::isValidHostname;
using LuarUtils::isValidIpLiteral;
using LuarUtils::normalizeOverlayCorner;
using LuarUtils::normalizeThemeId;
using LuarUtils::parseInviteUrl;
using LuarUtils::sanitizeDeviceName;
using LuarUtils::stripIpv6Brackets;

QByteArray generateInviteTokenHex()
{
    QByteArray raw(16, Qt::Uninitialized);
    QRandomGenerator* rng = QRandomGenerator::system();
    for (int i = 0; i < 4; ++i) {
        const quint32 val = rng->generate();
        raw[i * 4 + 0] = static_cast<char>((val >> 24) & 0xFF);
        raw[i * 4 + 1] = static_cast<char>((val >> 16) & 0xFF);
        raw[i * 4 + 2] = static_cast<char>((val >> 8) & 0xFF);
        raw[i * 4 + 3] = static_cast<char>(val & 0xFF);
    }
    return raw.toHex();
}

bool computerMatchesHost(const QSharedPointer<NvComputer>& computer, const QString& targetHost)
{
    if (!computer || targetHost.isEmpty()) {
        return false;
    }
    QReadLocker lock(&computer->lock);
    return computer->activeAddress.address() == targetHost ||
           computer->localAddress.address() == targetHost ||
           computer->manualAddress.address() == targetHost ||
           computer->remoteAddress.address() == targetHost;
}

} // namespace

SunshineHostManager::SunshineHostManager(QObject* parent)
    : QObject(parent)
    , m_nam(new QNetworkAccessManager(this))
    , m_statusText(tr("A verificar estado do Host…"))
    , m_inviteTimer(new QTimer(this))
    , m_joinTimeoutTimer(new QTimer(this))
{
    m_inviteTimer->setInterval(1000);
    connect(m_inviteTimer, &QTimer::timeout, this, [this]() {
        if (!m_inviteActive) {
            m_inviteTimer->stop();
            return;
        }
        if (m_inviteRemainingSeconds <= 1) {
            cancelInvite();
            setInviteFeedback(tr("Convite expirado. Gere um novo convite quando precisar."));
            return;
        }
        --m_inviteRemainingSeconds;
        emit inviteChanged();
    });

    m_joinTimeoutTimer->setSingleShot(true);
    connect(m_joinTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (!m_joinBusy) {
            return;
        }
        cleanupJoinSession();
        setJoinState(false, false, tr("Tempo esgotado ao adicionar o PC Host. Verifique a ligação e o convite."));
    });

    loadSavedCredentials();

    QSettings uiSettings;
    uiSettings.beginGroup(kUiGroup);
    const QString storedTheme = uiSettings.value(kThemeKey).toString().trimmed().toLower();
    const bool migratedSunset = uiSettings.value(kMigratedSunsetKey, false).toBool();
    if (!migratedSunset) {
        if (storedTheme.isEmpty() ||
            storedTheme == QLatin1String("luar") ||
            storedTheme == QLatin1String("crimson")) {
            m_themeId = QStringLiteral("sunset");
            uiSettings.setValue(kThemeKey, m_themeId);
        } else {
            m_themeId = normalizeThemeId(storedTheme);
        }
        uiSettings.setValue(kMigratedCrimsonKey, true);
        uiSettings.setValue(kMigratedSunsetKey, true);
        uiSettings.sync();
    } else {
        m_themeId = normalizeThemeId(storedTheme);
    }
    m_customExternalHost = uiSettings.value(kCustomExternalHostKey).toString().trimmed();
    m_includeExternalInInvite = uiSettings.value(kIncludeExternalInInviteKey, false).toBool();
    const QString lastSeenVersion = uiSettings.value(kLastSeenVersionKey).toString();
    uiSettings.endGroup();
    m_hasUnseenWhatsNew = (lastSeenVersion != QStringLiteral(VERSION_STR));
}

SunshineHostManager::~SunshineHostManager()
{
    cancelInvite();
    cleanupJoinSession();
#ifdef Q_OS_WIN
    if (!m_savedPassword.isEmpty()) {
        SecureZeroMemory(m_savedPassword.data(), static_cast<SIZE_T>(m_savedPassword.size()) * sizeof(QChar));
    }
#endif
}

bool SunshineHostManager::savedCredentialsPersistent() const
{
#ifdef Q_OS_WIN
    return true;
#else
    return false;
#endif
}

void SunshineHostManager::loadSavedCredentials()
{
#ifdef Q_OS_WIN
    QSettings settings;
    settings.beginGroup(kCredGroup);
    const QString user = settings.value(kCredUserKey).toString().trimmed();
    const QByteArray encoded = settings.value(kCredPassKey).toByteArray();
    settings.endGroup();

    if (user.isEmpty() || encoded.isEmpty()) {
        return;
    }

    QByteArray cipher = QByteArray::fromBase64(encoded);
    if (cipher.isEmpty()) {
        return;
    }

    DATA_BLOB inBlob;
    inBlob.cbData = static_cast<DWORD>(cipher.size());
    inBlob.pbData = reinterpret_cast<BYTE*>(cipher.data());
    DATA_BLOB outBlob;
    outBlob.cbData = 0;
    outBlob.pbData = nullptr;

    if (CryptUnprotectData(&inBlob, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &outBlob)) {
        const QString pass = QString::fromUtf8(reinterpret_cast<const char*>(outBlob.pbData),
                                               static_cast<int>(outBlob.cbData));
        SecureZeroMemory(outBlob.pbData, outBlob.cbData);
        LocalFree(outBlob.pbData);
        if (!pass.isEmpty()) {
            m_savedUsername = user;
            m_savedPassword = pass;
            emit savedCredentialsChanged();
        }
    }
#endif
}

bool SunshineHostManager::saveCredentials(const QString& username, const QString& password)
{
    const QString trimmedUser = username.trimmed();
    if (trimmedUser.isEmpty() || password.isEmpty()) {
        return false;
    }

#ifdef Q_OS_WIN
    QByteArray plain = password.toUtf8();
    DATA_BLOB inBlob;
    inBlob.cbData = static_cast<DWORD>(plain.size());
    inBlob.pbData = reinterpret_cast<BYTE*>(plain.data());
    DATA_BLOB outBlob;
    outBlob.cbData = 0;
    outBlob.pbData = nullptr;

    const bool ok = CryptProtectData(&inBlob, L"LuarPlay Sunshine Credentials",
                                     nullptr, nullptr, nullptr,
                                     CRYPTPROTECT_UI_FORBIDDEN, &outBlob) != FALSE;
    SecureZeroMemory(plain.data(), static_cast<SIZE_T>(plain.size()));
    if (!ok) {
        return false;
    }

    const QByteArray cipher(reinterpret_cast<const char*>(outBlob.pbData),
                            static_cast<int>(outBlob.cbData));
    LocalFree(outBlob.pbData);

    QSettings settings;
    settings.beginGroup(kCredGroup);
    settings.setValue(kCredUserKey, trimmedUser);
    settings.setValue(kCredPassKey, cipher.toBase64());
    settings.endGroup();
    settings.sync();
#endif

    m_savedUsername = trimmedUser;
    m_savedPassword = password;
    emit savedCredentialsChanged();
    return true;
}

void SunshineHostManager::clearSavedCredentials()
{
#ifdef Q_OS_WIN
    QSettings settings;
    settings.beginGroup(kCredGroup);
    settings.remove(kCredUserKey);
    settings.remove(kCredPassKey);
    settings.endGroup();
    settings.sync();
    if (!m_savedPassword.isEmpty()) {
        SecureZeroMemory(m_savedPassword.data(), static_cast<SIZE_T>(m_savedPassword.size()) * sizeof(QChar));
    }
#endif
    m_savedUsername.clear();
    m_savedPassword.clear();
    emit savedCredentialsChanged();
}

bool SunshineHostManager::resolveCredentials(const QString& inputUser, const QString& inputPass,
                                               QString& outUser, QString& outPass) const
{
    const QString trimmedUser = inputUser.trimmed();
    if (!trimmedUser.isEmpty() && !inputPass.isEmpty()) {
        outUser = trimmedUser;
        outPass = inputPass;
        return true;
    }
    if (hasSavedCredentials()) {
        outUser = trimmedUser.isEmpty() ? m_savedUsername : trimmedUser;
        outPass = inputPass.isEmpty() ? m_savedPassword : inputPass;
        return !outUser.isEmpty() && !outPass.isEmpty();
    }
    return false;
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
    QStringList preferredLanIps;
    QStringList otherLanIps;
    QString detectedTailscale;
    QString detectedVpn;

    const QStringList vpnHints = QStringList()
        << QStringLiteral("zerotier")
        << QStringLiteral("nordlynx")
        << QStringLiteral("wireguard")
        << QStringLiteral("openvpn")
        << QStringLiteral("wintun")
        << QStringLiteral("tap-")
        << QStringLiteral("tun")
        << QStringLiteral("hamachi");

    const QStringList containerHints = QStringList()
        << QStringLiteral("vethernet")
        << QStringLiteral("wsl")
        << QStringLiteral("docker")
        << QStringLiteral("vmware")
        << QStringLiteral("virtualbox")
        << QStringLiteral("vbox");

    const QList<QNetworkInterface> interfaces = QNetworkInterface::allInterfaces();
    for (const QNetworkInterface& iface : interfaces) {
        const auto flags = iface.flags();
        if (!flags.testFlag(QNetworkInterface::IsUp) ||
            !flags.testFlag(QNetworkInterface::IsRunning) ||
            flags.testFlag(QNetworkInterface::IsLoopBack)) {
            continue;
        }

        const QString ifaceName = (iface.humanReadableName() + QLatin1Char(' ') + iface.name()).toLower();
        bool isVpn = false;
        for (const QString& hint : vpnHints) {
            if (ifaceName.contains(hint)) {
                isVpn = true;
                break;
            }
        }
        bool isContainer = false;
        for (const QString& hint : containerHints) {
            if (ifaceName.contains(hint)) {
                isContainer = true;
                break;
            }
        }

        const QList<QNetworkAddressEntry> entries = iface.addressEntries();
        for (const QNetworkAddressEntry& entry : entries) {
            const QHostAddress addr = entry.ip();
            if (addr.protocol() != QAbstractSocket::IPv4Protocol || addr.isLoopback()) {
                continue;
            }
            const quint32 ipv4 = addr.toIPv4Address();
            const QString ipStr = addr.toString();
            if (ipStr.startsWith(QLatin1String("169.254."))) {
                continue;
            }
            if ((ipv4 & kTailscaleNetMask) == kTailscaleNetBase) {
                if (detectedTailscale.isEmpty()) {
                    detectedTailscale = ipStr;
                }
            } else if (isVpn) {
                if (detectedVpn.isEmpty()) {
                    detectedVpn = ipStr;
                }
                if (!otherLanIps.contains(ipStr)) {
                    otherLanIps.append(ipStr);
                }
            } else if (!isContainer) {
                if (ipStr.startsWith(QLatin1String("192.168."))) {
                    if (!preferredLanIps.contains(ipStr)) {
                        preferredLanIps.prepend(ipStr);
                    }
                } else if (!preferredLanIps.contains(ipStr)) {
                    preferredLanIps.append(ipStr);
                }
            } else if (!otherLanIps.contains(ipStr)) {
                otherLanIps.append(ipStr);
            }
        }
    }

    QStringList lanIps = preferredLanIps;
    for (const QString& ip : otherLanIps) {
        if (!lanIps.contains(ip)) {
            lanIps.append(ip);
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
    if (m_vpnIp != detectedVpn) {
        m_vpnIp = detectedVpn;
        emit vpnIpChanged();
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

    bool tsFound = !QStandardPaths::findExecutable(QStringLiteral("tailscale")).isEmpty();
#ifdef Q_OS_WIN
    if (!tsFound) {
        tsFound = QFileInfo::exists(QStringLiteral("C:/Program Files/Tailscale/tailscale.exe")) ||
                  QFileInfo::exists(QStringLiteral("C:/Program Files (x86)/Tailscale/tailscale.exe"));
    }
#elif defined(Q_OS_DARWIN)
    if (!tsFound) {
        tsFound = QFileInfo::exists(QStringLiteral("/Applications/Tailscale.app"));
    }
#endif
    if (m_tailscaleInstalled != tsFound) {
        m_tailscaleInstalled = tsFound;
        emit companionStateChanged();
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

void SunshineHostManager::setPinFeedback(const QString& text)
{
    if (m_pinFeedback != text) {
        m_pinFeedback = text;
        emit pinFeedbackChanged();
    }
}

void SunshineHostManager::setPinBusy(bool busy)
{
    if (m_pinBusy != busy) {
        m_pinBusy = busy;
        emit pinBusyChanged();
    }
}

void SunshineHostManager::setAppsFeedback(const QString& text)
{
    if (m_appsFeedback != text) {
        m_appsFeedback = text;
        emit appsFeedbackChanged();
    }
}

void SunshineHostManager::setAppsBusy(bool busy)
{
    if (m_appsBusy != busy) {
        m_appsBusy = busy;
        emit appsBusyChanged();
    }
}

void SunshineHostManager::setSyncFeedback(const QString& text)
{
    if (m_syncFeedback != text) {
        m_syncFeedback = text;
        emit syncFeedbackChanged();
    }
}

void SunshineHostManager::setSyncBusy(bool busy)
{
    if (m_syncBusy != busy) {
        m_syncBusy = busy;
        emit syncBusyChanged();
    }
}

namespace {

bool sunshineAppNeedsCover(const QJsonObject& appObj)
{
    const QString imgPath = appObj.value(QStringLiteral("image-path")).toString().trimmed();
    if (imgPath.isEmpty()) {
        return true;
    }
    // Keep Sunshine built-in relative assets (e.g. desktop.png, steam.png).
    QFileInfo fi(imgPath);
    if (fi.isAbsolute() && !fi.exists()) {
        return true;
    }
    return false;
}

QString prepareSunshineCoverPng(const QString& name, const QString& source, const QString& coverPath)
{
    const QString coversDirPath =
        QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/covers");
    QDir coversDir(coversDirPath);
    if (!coversDir.exists() && !coversDir.mkpath(QStringLiteral("."))) {
        return QString();
    }

    const QByteArray key = QCryptographicHash::hash(
        (source + QLatin1Char('|') + name + QLatin1Char('|') + coverPath).toUtf8(),
        QCryptographicHash::Sha256).toHex().left(16);
    const QString pngPath = coversDir.filePath(QString::fromLatin1(key) + QStringLiteral(".png"));

    if (!coverPath.isEmpty()) {
        QImage srcImg(coverPath);
        if (!srcImg.isNull()) {
            const QImage scaled = (srcImg.width() > 600 || srcImg.height() > 900)
                ? srcImg.scaled(600, 900, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                : srcImg;
            if (scaled.save(pngPath, "PNG")) {
                return QDir::toNativeSeparators(pngPath);
            }
        }
    }

    // Generate a crisp branded 600x900 PNG poster so Desktop & Android APK always show art.
    QImage poster(600, 900, QImage::Format_ARGB32);
    QColor topColor(13, 23, 33);
    QColor bottomColor(23, 55, 70);
    QColor accentColor(53, 214, 232);
    const QString srcLower = source.toLower();
    if (srcLower == QLatin1String("steam")) {
        topColor = QColor(23, 42, 64);
        bottomColor = QColor(27, 40, 56);
        accentColor = QColor(102, 192, 244);
    } else if (srcLower == QLatin1String("epic")) {
        topColor = QColor(24, 24, 30);
        bottomColor = QColor(12, 12, 16);
        accentColor = QColor(53, 214, 232);
    } else if (srcLower == QLatin1String("gog")) {
        topColor = QColor(58, 28, 94);
        bottomColor = QColor(28, 14, 48);
        accentColor = QColor(192, 132, 252);
    }

    QPainter painter(&poster);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    QLinearGradient grad(0, 0, 600, 900);
    grad.setColorAt(0.0, topColor);
    grad.setColorAt(1.0, bottomColor);
    painter.fillRect(poster.rect(), grad);

    // Subtle accent border & top bar
    painter.setPen(QPen(accentColor, 6));
    painter.drawRoundedRect(QRect(18, 18, 564, 864), 28, 28);

    // Store badge pill
    const QString badgeText = source.trimmed().isEmpty()
        ? QStringLiteral("LUAR PLAY")
        : source.trimmed().toUpper();
    QFont badgeFont;
    badgeFont.setPixelSize(26);
    badgeFont.setBold(true);
    painter.setFont(badgeFont);
    painter.setBrush(accentColor);
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(QRect(60, 74, 200, 56), 28, 28);
    painter.setPen(QColor(11, 17, 24));
    painter.drawText(QRect(60, 74, 200, 56), Qt::AlignCenter, badgeText);

    // Center title
    QFont titleFont;
    titleFont.setPixelSize(52);
    titleFont.setBold(true);
    painter.setFont(titleFont);
    painter.setPen(QColor(234, 242, 248));
    painter.drawText(QRect(56, 260, 488, 380), Qt::AlignCenter | Qt::TextWordWrap, name);

    // Footer brand mark
    QFont footFont;
    footFont.setPixelSize(22);
    footFont.setBold(true);
    painter.setFont(footFont);
    painter.setPen(accentColor);
    painter.drawText(QRect(56, 790, 488, 48), Qt::AlignCenter, QStringLiteral("LUAR PLAY"));
    painter.end();

    if (poster.save(pngPath, "PNG")) {
        return QDir::toNativeSeparators(pngPath);
    }
    return QString();
}

} // namespace

void SunshineHostManager::addSunshineApp(const QString& name, const QString& launchTarget,
                                         const QString& coverPath, const QString& source)
{
    QVariantList single;
    QVariantMap item;
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("launchTarget"), launchTarget);
    item.insert(QStringLiteral("coverPath"), coverPath);
    item.insert(QStringLiteral("source"), source);
    single.append(item);
    syncGamesToSunshine(single);
}

void SunshineHostManager::syncGamesToSunshine(const QVariantList& games)
{
    if (m_syncBusy) {
        return;
    }
    if (games.isEmpty()) {
        setSyncFeedback(tr("Nenhum jogo selecionado para sincronizar."));
        return;
    }

    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(QString(), QString(), effectiveUser, effectivePass)) {
        setSyncFeedback(tr("Guarde primeiro as credenciais do Sunshine em «Partilhar PC (Host)»."));
        return;
    }

    setSyncBusy(true);
    setSyncFeedback(tr("A comparar jogos com o Sunshine local…"));

    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/apps"),
                                                    effectiveUser, effectivePass);
    QNetworkReply* reply = m_nam->get(request);
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply, games, effectiveUser, effectivePass]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();

        if (httpStatus == 401 || httpStatus == 403) {
            setSyncBusy(false);
            setSyncFeedback(tr("Credenciais do Sunshine inválidas (HTTP %1).").arg(httpStatus));
            return;
        }
        if (netError != QNetworkReply::NoError) {
            setSyncBusy(false);
            setSyncFeedback(tr("Sunshine local indisponível (porta 47990)."));
            return;
        }

        QList<QJsonObject> existingApps;
        QMap<QString, int> existingIndexByName;
        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonArray arr = doc.object().value(QStringLiteral("apps")).toArray();
            for (const QJsonValue& val : arr) {
                if (!val.isObject()) {
                    continue;
                }
                const QJsonObject appObj = val.toObject();
                const int idx = existingApps.size();
                existingApps.append(appObj);
                const QString lowerName = appObj.value(QStringLiteral("name")).toString().trimmed().toLower();
                if (!lowerName.isEmpty() && !existingIndexByName.contains(lowerName)) {
                    existingIndexByName.insert(lowerName, idx);
                }
            }
        }

        QVariantList queue;
        QSet<int> queuedUpdateIndices;
        int skipped = 0;
        for (const QVariant& v : games) {
            const QVariantMap map = v.toMap();
            const QString name = map.value(QStringLiteral("name")).toString().trimmed();
            const QString target = map.value(QStringLiteral("launchTarget")).toString().trimmed();
            if (name.isEmpty() || target.isEmpty()) {
                continue;
            }
            const QString lowerName = name.toLower();
            const QString customPng = customCoverForName(name);
            const QString effectiveCover = customPng.isEmpty()
                ? map.value(QStringLiteral("coverPath")).toString().trimmed()
                : customPng;
            if (!existingIndexByName.contains(lowerName)) {
                QVariantMap addEntry = map;
                addEntry.insert(QStringLiteral("coverPath"), effectiveCover);
                addEntry.insert(QStringLiteral("updateIndex"), -1);
                existingIndexByName.insert(lowerName, -1);
                queue.append(addEntry);
            } else {
                const int idx = existingIndexByName.value(lowerName);
                if (idx >= 0 && !queuedUpdateIndices.contains(idx) &&
                    sunshineAppNeedsCover(existingApps.at(idx))) {
                    QVariantMap updateEntry;
                    updateEntry.insert(QStringLiteral("updateIndex"), idx);
                    updateEntry.insert(QStringLiteral("existingApp"), existingApps.at(idx));
                    updateEntry.insert(QStringLiteral("name"), name);
                    updateEntry.insert(QStringLiteral("coverPath"), effectiveCover);
                    updateEntry.insert(QStringLiteral("source"), map.value(QStringLiteral("source")).toString().trimmed());
                    queuedUpdateIndices.insert(idx);
                    queue.append(updateEntry);
                } else {
                    ++skipped;
                }
            }
        }

        // Also backfill covers for manual Sunshine apps (e.g. GTA VI) with no image-path.
        for (int i = 0; i < existingApps.size(); ++i) {
            if (queuedUpdateIndices.contains(i) || !sunshineAppNeedsCover(existingApps.at(i))) {
                continue;
            }
            const QString existingName = existingApps.at(i).value(QStringLiteral("name")).toString().trimmed();
            if (existingName.isEmpty()) {
                continue;
            }
            QVariantMap updateEntry;
            updateEntry.insert(QStringLiteral("updateIndex"), i);
            updateEntry.insert(QStringLiteral("existingApp"), existingApps.at(i));
            updateEntry.insert(QStringLiteral("name"), existingName);
            updateEntry.insert(QStringLiteral("coverPath"), customCoverForName(existingName));
            updateEntry.insert(QStringLiteral("source"), QString());
            queuedUpdateIndices.insert(i);
            queue.append(updateEntry);
        }

        if (queue.isEmpty()) {
            setSyncBusy(false);
            setSyncFeedback(tr("Tudo sincronizado com capas! (%1 jogo(s) no Sunshine).").arg(existingApps.size()));
            return;
        }

        postNextSunshineApp(queue, 0, 0, skipped, effectiveUser, effectivePass);
    });
}

void SunshineHostManager::postNextSunshineApp(const QVariantList& queue, int addedCount, int updatedCount, int skippedCount,
                                              const QString& username, const QString& password)
{
    if (queue.isEmpty()) {
        setSyncBusy(false);
        setSyncFeedback(tr("Sincronizado: %1 adicionado(s), %2 capa(s) atualizada(s), %3 já sincronizado(s).")
                        .arg(addedCount).arg(updatedCount).arg(skippedCount));
        fetchSunshineApps(username, password);
        return;
    }

    QVariantList remaining = queue;
    const QVariantMap entry = remaining.takeFirst().toMap();
    const int updateIndex = entry.value(QStringLiteral("updateIndex"), -1).toInt();
    const QString name = entry.value(QStringLiteral("name")).toString().trimmed();
    const QString target = entry.value(QStringLiteral("launchTarget")).toString().trimmed();
    const QString coverPath = entry.value(QStringLiteral("coverPath")).toString().trimmed();
    const QString source = entry.value(QStringLiteral("source")).toString().trimmed();
    const QString pngCover = prepareSunshineCoverPng(name, source, coverPath);

    QJsonObject payload;
    if (updateIndex >= 0) {
        if (pngCover.isEmpty()) {
            postNextSunshineApp(remaining, addedCount, updatedCount, skippedCount + 1, username, password);
            return;
        }
        payload = entry.value(QStringLiteral("existingApp")).toJsonObject();
        payload.insert(QStringLiteral("index"), updateIndex);
        payload.insert(QStringLiteral("image-path"), pngCover);
        setSyncFeedback(tr("A atualizar capa de «%1» no Sunshine…").arg(name));
    } else {
        payload.insert(QStringLiteral("index"), -1);
        payload.insert(QStringLiteral("name"), name);
        payload.insert(QStringLiteral("output"), QString());
        payload.insert(QStringLiteral("image-path"), pngCover);

        const bool isUri = target.startsWith(QLatin1String("steam://"), Qt::CaseInsensitive) ||
                           target.startsWith(QLatin1String("com.epicgames.launcher://"), Qt::CaseInsensitive);
        if (isUri) {
            if (!isSafeLaunchUri(target)) {
                setSyncFeedback(tr("Ignorado «%1»: o endereço contém caracteres não permitidos.").arg(name));
                postNextSunshineApp(remaining, addedCount, updatedCount, skippedCount + 1, username, password);
                return;
            }
            QJsonArray detached;
#ifdef Q_OS_WIN
            detached.append(QStringLiteral("cmd /c start \"\" \"") + target + QStringLiteral("\""));
#else
            detached.append(QStringLiteral("xdg-open \"") + target + QStringLiteral("\""));
#endif
            payload.insert(QStringLiteral("cmd"), QString());
            payload.insert(QStringLiteral("detached"), detached);
        } else {
            payload.insert(QStringLiteral("cmd"), target);
            payload.insert(QStringLiteral("detached"), QJsonArray());
        }

        setSyncFeedback(tr("A adicionar «%1» ao Sunshine…").arg(name));
    }

    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/apps"), username, password);
    QNetworkReply* reply = m_nam->post(request, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply, remaining, updateIndex, addedCount, updatedCount, skippedCount, username, password]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();

        const bool ok = (netError == QNetworkReply::NoError && httpStatus >= 200 && httpStatus < 300);
        const int nextAdded = (ok && updateIndex < 0) ? (addedCount + 1) : addedCount;
        const int nextUpdated = (ok && updateIndex >= 0) ? (updatedCount + 1) : updatedCount;
        postNextSunshineApp(remaining, nextAdded, nextUpdated, skippedCount, username, password);
    });
}

void SunshineHostManager::setInviteFeedback(const QString& text)
{
    if (m_inviteFeedback != text) {
        m_inviteFeedback = text;
        emit inviteFeedbackChanged();
    }
}

void SunshineHostManager::setJoinState(bool busy, bool succeeded, const QString& statusText)
{
    m_joinBusy = busy;
    m_joinSucceeded = succeeded;
    m_joinStatusText = statusText;
    emit joinStateChanged();
}

QNetworkRequest SunshineHostManager::createLocalApiRequest(const QString& path,
                                                           const QString& username,
                                                           const QString& password) const
{
    QUrl url(QStringLiteral("https://127.0.0.1:47990") + path);
    QNetworkRequest request(url);
    const QByteArray auth = (username + QLatin1Char(':') + password).toUtf8().toBase64();
    request.setRawHeader("Authorization", QByteArrayLiteral("Basic ") + auth);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(kApiTimeoutMs);
#endif
    return request;
}

void SunshineHostManager::attachLocalSelfSignedSslHandler(QNetworkReply* reply)
{
#ifndef QT_NO_SSL
    connect(reply, &QNetworkReply::sslErrors, this, [reply](const QList<QSslError>&) {
        // Sunshine serves a self-signed TLS certificate on loopback only.
        // Never bypass TLS verification for non-loopback hosts.
        if (reply->url().host() == QLatin1String("127.0.0.1")) {
            reply->ignoreSslErrors();
        }
    });
#else
    Q_UNUSED(reply);
#endif
}

void SunshineHostManager::submitPin(const QString& pin, const QString& deviceName,
                                    const QString& username, const QString& password)
{
    if (m_pinBusy) {
        return;
    }

    const QString trimmedPin = pin.trimmed();
    if (!isValidFourDigitPin(trimmedPin)) {
        setPinFeedback(tr("Introduza um PIN válido de 4 dígitos."));
        return;
    }

    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(username, password, effectiveUser, effectivePass)) {
        setPinFeedback(tr("Preencha ou guarde o utilizador e a palavra-passe do Sunshine."));
        return;
    }

    const QString effectiveName = sanitizeDeviceName(deviceName);

    QJsonObject payload;
    payload.insert(QStringLiteral("pin"), trimmedPin);
    payload.insert(QStringLiteral("name"), effectiveName);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    setPinBusy(true);
    setPinFeedback(tr("A enviar PIN para o Sunshine local…"));

    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/pin"),
                                                    effectiveUser, effectivePass);
    QNetworkReply* reply = m_nam->post(request, body);
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();
        setPinBusy(false);

        if (httpStatus == 401 || httpStatus == 403) {
            setPinFeedback(tr("Credenciais do Sunshine inválidas (HTTP %1).").arg(httpStatus));
            return;
        }
        if (netError != QNetworkReply::NoError) {
            setPinFeedback(tr("Falha ao contactar a API local do Sunshine (porta 47990)."));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            if (obj.contains(QStringLiteral("status")) && !obj.value(QStringLiteral("status")).toBool()) {
                setPinFeedback(tr("O Sunshine recusou o PIN. Verifique o código e tente novamente."));
                return;
            }
        }
        setPinFeedback(tr("PIN aceite! Dispositivo pareado com sucesso."));
    });
}

void SunshineHostManager::fetchSunshineApps(const QString& username, const QString& password)
{
    if (m_appsBusy) {
        return;
    }
    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(username, password, effectiveUser, effectivePass)) {
        setAppsFeedback(tr("Preencha ou guarde o utilizador e a palavra-passe do Sunshine."));
        return;
    }

    setAppsBusy(true);
    setAppsFeedback(tr("A carregar aplicações do Sunshine…"));

    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/apps"),
                                                    effectiveUser, effectivePass);
    QNetworkReply* reply = m_nam->get(request);
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();
        setAppsBusy(false);

        if (httpStatus == 401 || httpStatus == 403) {
            setAppsFeedback(tr("Credenciais do Sunshine inválidas (HTTP %1).").arg(httpStatus));
            return;
        }
        if (netError != QNetworkReply::NoError) {
            setAppsFeedback(tr("Não foi possível ler as apps do Sunshine (porta 47990)."));
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (!doc.isObject()) {
            setAppsFeedback(tr("Resposta inesperada da API do Sunshine."));
            return;
        }

        const QJsonArray arr = doc.object().value(QStringLiteral("apps")).toArray();
        QVariantList parsed;
        parsed.reserve(arr.size());
        for (const QJsonValue& val : arr) {
            if (!val.isObject()) {
                continue;
            }
            const QJsonObject appObj = val.toObject();
            const QString name = appObj.value(QStringLiteral("name")).toString();
            QString cmd = appObj.value(QStringLiteral("cmd")).toString();
            if (cmd.isEmpty()) {
                const QJsonArray detached = appObj.value(QStringLiteral("detached")).toArray();
                QStringList parts;
                for (const QJsonValue& d : detached) {
                    const QString s = d.toString();
                    if (!s.isEmpty()) {
                        parts.append(s);
                    }
                }
                cmd = parts.join(QLatin1String(" · "));
            }
            QVariantMap entry;
            entry.insert(QStringLiteral("name"), name);
            entry.insert(QStringLiteral("cmd"), cmd);
            parsed.append(entry);
        }

        m_hostApps = parsed;
        emit hostAppsChanged();
        setAppsFeedback(tr("%1 aplicação(ões) partilhada(s) no Host.").arg(parsed.size()));
    });
}

void SunshineHostManager::setCustomExternalHost(const QString& host)
{
    const QString cleaned = stripIpv6Brackets(host);
    if (m_customExternalHost == cleaned) {
        return;
    }
    m_customExternalHost = cleaned;
    QSettings uiSettings;
    uiSettings.beginGroup(kUiGroup);
    uiSettings.setValue(kCustomExternalHostKey, m_customExternalHost);
    uiSettings.endGroup();
    uiSettings.sync();
    emit customExternalHostChanged();
}

void SunshineHostManager::setIncludeExternalInInvite(bool include)
{
    if (m_includeExternalInInvite == include) {
        return;
    }
    m_includeExternalInInvite = include;
    QSettings uiSettings;
    uiSettings.beginGroup(kUiGroup);
    uiSettings.setValue(kIncludeExternalInInviteKey, m_includeExternalInInvite);
    uiSettings.endGroup();
    uiSettings.sync();
    emit includeExternalInInviteChanged();
}

void SunshineHostManager::detectPublicIp()
{
    if (m_publicIpBusy) {
        return;
    }
    m_publicIpBusy = true;
    emit publicIpBusyChanged();
    fetchPublicIpFromUrl(QUrl(QStringLiteral("https://api.ipify.org?format=text")),
                         QUrl(QStringLiteral("https://ifconfig.me/ip")));
}

void SunshineHostManager::fetchPublicIpFromUrl(const QUrl& url, const QUrl& fallbackUrl)
{
    QNetworkRequest request(url);
    request.setRawHeader("User-Agent", "LuarPlay");
    QNetworkReply* reply = m_nam->get(request);

    QTimer* timeoutTimer = new QTimer(reply);
    timeoutTimer->setSingleShot(true);
    connect(timeoutTimer, &QTimer::timeout, reply, [reply]() {
        if (reply->isRunning()) {
            reply->abort();
        }
    });
    timeoutTimer->start(4000);

    connect(reply, &QNetworkReply::finished, this, [this, reply, timeoutTimer, fallbackUrl]() {
        timeoutTimer->stop();
        const QString body = QString::fromUtf8(reply->readAll()).trimmed();
        const bool ok = (reply->error() == QNetworkReply::NoError) && isValidIpLiteral(body);
        reply->deleteLater();

        if (ok) {
            const QString cleaned = stripIpv6Brackets(body);
            if (m_publicIp != cleaned) {
                m_publicIp = cleaned;
                emit publicIpChanged();
            }
            if (m_customExternalHost.trimmed().isEmpty()) {
                setCustomExternalHost(cleaned);
            }
            m_publicIpBusy = false;
            emit publicIpBusyChanged();
            setInviteFeedback(tr("IP público detetado: %1. Marque «Incluir IP da operadora / externo» para adicioná-lo ao convite.").arg(cleaned));
            return;
        }

        if (fallbackUrl.isValid()) {
            fetchPublicIpFromUrl(fallbackUrl, QUrl());
            return;
        }

        m_publicIpBusy = false;
        emit publicIpBusyChanged();
        setInviteFeedback(tr("Não foi possível detetar o IP público agora. Pode escrevê-lo manualmente ou usar um DDNS."));
    });
}

void SunshineHostManager::createInvite()
{
    refreshNetworkAddresses();

    QString externalTarget;
    if (m_includeExternalInInvite) {
        const QString candidate = !m_customExternalHost.trimmed().isEmpty()
                ? m_customExternalHost.trimmed()
                : m_publicIp.trimmed();
        if (!candidate.isEmpty()) {
            if (!isValidExternalEndpoint(candidate)) {
                setInviteFeedback(tr("O IP público ou DDNS indicado é inválido."));
                return;
            }
            externalTarget = stripIpv6Brackets(candidate);
        }
    }

    const QString vpnCandidate = (!m_vpnIp.isEmpty() && m_vpnIp != m_localIp && m_vpnIp != m_tailscaleIp)
            ? m_vpnIp
            : QString();

    if (m_localIp.isEmpty() && m_tailscaleIp.isEmpty() && vpnCandidate.isEmpty() && externalTarget.isEmpty()) {
        setInviteFeedback(tr("Sem endereço LAN, Tailscale, VPN ou IP externo disponível para gerar convite."));
        return;
    }

    cancelInvite();

    m_inviteServer = new QTcpServer(this);
    connect(m_inviteServer, &QTcpServer::newConnection,
            this, &SunshineHostManager::handleNewInviteConnection);

    if (!m_inviteServer->listen(QHostAddress::AnyIPv4, kDefaultInvitePort)) {
        if (!m_inviteServer->listen(QHostAddress::AnyIPv4, 0)) {
            m_inviteServer->deleteLater();
            m_inviteServer = nullptr;
            setInviteFeedback(tr("Não foi possível abrir a porta temporária de convite."));
            return;
        }
    }

    const quint16 invitePort = m_inviteServer->serverPort();
    m_inviteToken = generateInviteTokenHex();
    m_inviteFailedAttempts = 0;

    QUrl url;
    url.setScheme(QStringLiteral("luar"));
    url.setHost(QStringLiteral("pair"));

    QUrlQuery query;
    QStringList scopeParts;
    if (!m_localIp.isEmpty()) {
        query.addQueryItem(QStringLiteral("lan"), m_localIp);
        scopeParts.append(tr("LAN"));
    }
    if (!m_tailscaleIp.isEmpty()) {
        query.addQueryItem(QStringLiteral("ts"), m_tailscaleIp);
        scopeParts.append(tr("Tailscale"));
    }
    if (!vpnCandidate.isEmpty()) {
        query.addQueryItem(QStringLiteral("vpn"), vpnCandidate);
        scopeParts.append(tr("VPN"));
    }
    if (!externalTarget.isEmpty()) {
        query.addQueryItem(QStringLiteral("wan"), externalTarget);
        scopeParts.append(tr("Operadora/DDNS"));
    }
    query.addQueryItem(QStringLiteral("port"), QString::number(invitePort));
    query.addQueryItem(QStringLiteral("token"), QString::fromLatin1(m_inviteToken));
    query.addQueryItem(QStringLiteral("name"), sanitizeDeviceName(QHostInfo::localHostName()));
    url.setQuery(query);

    m_inviteCode = url.toString(QUrl::FullyEncoded);
    m_inviteRemainingSeconds = kInviteDurationSeconds;
    m_inviteHasTailscale = !m_tailscaleIp.isEmpty();
    m_inviteScopeSummary = tr("Alcance incluído: %1 — uso único por 120s.").arg(scopeParts.join(QStringLiteral(" + ")));
    m_inviteActive = true;
    m_inviteTimer->start();

    setInviteFeedback(m_inviteScopeSummary);
    emit inviteChanged();
}

void SunshineHostManager::cancelInvite()
{
    m_inviteTimer->stop();
    if (m_inviteServer != nullptr) {
        m_inviteServer->close();
        m_inviteServer->deleteLater();
        m_inviteServer = nullptr;
    }

    const bool wasActive = m_inviteActive || !m_inviteCode.isEmpty();
    m_inviteActive = false;
    m_inviteCode.clear();
    m_inviteToken.clear();
    m_inviteRemainingSeconds = 0;
    m_inviteHasTailscale = false;
    m_inviteScopeSummary.clear();
    m_inviteFailedAttempts = 0;

    if (wasActive) {
        emit inviteChanged();
    }
}

void SunshineHostManager::handleNewInviteConnection()
{
    while (m_inviteServer != nullptr && m_inviteServer->hasPendingConnections()) {
        QTcpSocket* socket = m_inviteServer->nextPendingConnection();
        if (socket == nullptr) {
            continue;
        }

        if (!isAllowedInvitePeerAddress(socket->peerAddress(), m_includeExternalInInvite)) {
            connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            sendHttpJsonResponse(socket, 403, "Forbidden",
                                 QByteArrayLiteral("{\"error\":\"forbidden_origin\"}"));
            continue;
        }

        auto buffer = QSharedPointer<QByteArray>::create();
        QTimer* timeoutTimer = new QTimer(socket);
        timeoutTimer->setSingleShot(true);
        timeoutTimer->start(kInviteSocketTimeoutMs);

        connect(timeoutTimer, &QTimer::timeout, socket, [socket]() {
            if (socket->state() != QAbstractSocket::UnconnectedState) {
                socket->abort();
            }
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket, buffer]() {
            if (socket->property("inviteHandled").toBool()) {
                return;
            }
            const QByteArray chunk = socket->read(kInviteMaxBufferBytes + 1);
            if (buffer->size() + chunk.size() > kInviteMaxBufferBytes) {
                socket->setProperty("inviteHandled", true);
                sendHttpJsonResponse(socket, 413, "Payload Too Large",
                                     QByteArrayLiteral("{\"error\":\"payload_too_large\"}"));
                return;
            }
            buffer->append(chunk);
            processInviteHttpData(socket, *buffer);
        });
    }
}

void SunshineHostManager::processInviteHttpData(QTcpSocket* socket, QByteArray& buffer)
{
    const int headerEnd = buffer.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        return;
    }

    const QByteArray headerBlock = buffer.left(headerEnd);
    const QList<QByteArray> lines = headerBlock.split('\n');
    if (lines.isEmpty()) {
        socket->setProperty("inviteHandled", true);
        sendHttpJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"error\":\"bad_request\"}"));
        return;
    }

    const QByteArray requestLine = lines.first().trimmed();
    const QList<QByteArray> parts = requestLine.split(' ');
    if (parts.size() < 2) {
        socket->setProperty("inviteHandled", true);
        sendHttpJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"error\":\"bad_request\"}"));
        return;
    }

    const QByteArray method = parts.at(0);
    const QByteArray path = parts.at(1);
    if (method != "POST" || path != "/pair-request") {
        socket->setProperty("inviteHandled", true);
        sendHttpJsonResponse(socket, 404, "Not Found",
                             QByteArrayLiteral("{\"error\":\"not_found\"}"));
        return;
    }

    int contentLength = 0;
    for (int i = 1; i < lines.size(); ++i) {
        const QByteArray line = lines.at(i).trimmed();
        const int colon = line.indexOf(':');
        if (colon <= 0) {
            continue;
        }
        const QByteArray key = line.left(colon).trimmed().toLower();
        if (key == "content-length") {
            bool ok = false;
            const int parsed = line.mid(colon + 1).trimmed().toInt(&ok);
            if (!ok || parsed < 0 || parsed > kInviteMaxBufferBytes) {
                socket->setProperty("inviteHandled", true);
                sendHttpJsonResponse(socket, 400, "Bad Request",
                                     QByteArrayLiteral("{\"error\":\"invalid_content_length\"}"));
                return;
            }
            contentLength = parsed;
            break;
        }
    }

    const QByteArray body = buffer.mid(headerEnd + 4);
    if (body.size() < contentLength) {
        return;
    }

    socket->setProperty("inviteHandled", true);

    if (!m_inviteActive || m_inviteToken.isEmpty()) {
        sendHttpJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"error\":\"invite_expired\"}"));
        return;
    }

    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(body.left(contentLength), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        sendHttpJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"error\":\"invalid_json\"}"));
        return;
    }

    const QJsonObject obj = doc.object();
    const QByteArray suppliedToken = obj.value(QStringLiteral("token")).toString().trimmed().toLower().toLatin1();
    if (!constantTimeEquals(suppliedToken, m_inviteToken)) {
        ++m_inviteFailedAttempts;
        sendHttpJsonResponse(socket, 403, "Forbidden",
                             QByteArrayLiteral("{\"error\":\"invalid_token\"}"));
        if (m_inviteFailedAttempts >= kInviteMaxFailedAttempts) {
            cancelInvite();
            setInviteFeedback(tr("Convite cancelado por excesso de tentativas inválidas."));
        }
        return;
    }

    const QString pin = obj.value(QStringLiteral("pin")).toString().trimmed();
    if (!isValidFourDigitPin(pin)) {
        sendHttpJsonResponse(socket, 400, "Bad Request",
                             QByteArrayLiteral("{\"error\":\"invalid_pin\"}"));
        return;
    }

    const QString clientName = sanitizeDeviceName(obj.value(QStringLiteral("clientName")).toString());

    // Single-use invite: close listener immediately before prompting the user.
    m_pendingPairPin = pin;
    m_pendingPairClientName = clientName;
    m_pendingPairFeedback.clear();
    m_pendingPairBusy = false;
    m_hasPendingPairRequest = true;

    cancelInvite();
    setInviteFeedback(tr("Pedido recebido de «%1». Confirme no ecrã para concluir.").arg(clientName));

    sendHttpJsonResponse(socket, 200, "OK",
                         QByteArrayLiteral("{\"accepted_for_review\":true}"));

    emit pendingPairChanged();
    emit incomingPairRequest(clientName);
}

void SunshineHostManager::sendHttpJsonResponse(QTcpSocket* socket, int statusCode,
                                               const QByteArray& reason, const QByteArray& jsonBody)
{
    if (socket == nullptr) {
        return;
    }
    QByteArray response;
    response.append("HTTP/1.1 ");
    response.append(QByteArray::number(statusCode));
    response.append(' ');
    response.append(reason);
    response.append("\r\nContent-Type: application/json\r\nContent-Length: ");
    response.append(QByteArray::number(jsonBody.size()));
    response.append("\r\nConnection: close\r\n\r\n");
    response.append(jsonBody);
    socket->write(response);
    socket->flush();
    socket->disconnectFromHost();
}

void SunshineHostManager::approvePendingPair(const QString& username, const QString& password,
                                               bool rememberCredentials)
{
    if (!m_hasPendingPairRequest || m_pendingPairBusy) {
        return;
    }

    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(username, password, effectiveUser, effectivePass)) {
        m_pendingPairFeedback = tr("Introduza o utilizador e a palavra-passe do Sunshine para aceitar.");
        emit pendingPairChanged();
        return;
    }

    if (rememberCredentials && !username.trimmed().isEmpty() && !password.isEmpty()) {
        saveCredentials(effectiveUser, effectivePass);
    }

    QJsonObject payload;
    payload.insert(QStringLiteral("pin"), m_pendingPairPin);
    payload.insert(QStringLiteral("name"), m_pendingPairClientName);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    m_pendingPairBusy = true;
    m_pendingPairFeedback = tr("A autorizar «%1» no Sunshine local…").arg(m_pendingPairClientName);
    emit pendingPairChanged();

    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/pin"),
                                                    effectiveUser, effectivePass);
    QNetworkReply* reply = m_nam->post(request, body);
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = reply->readAll();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();

        m_pendingPairBusy = false;

        if (httpStatus == 401 || httpStatus == 403) {
            m_pendingPairFeedback = tr("Credenciais do Sunshine inválidas (HTTP %1).").arg(httpStatus);
            emit pendingPairChanged();
            return;
        }
        if (netError != QNetworkReply::NoError) {
            m_pendingPairFeedback = tr("Falha ao contactar a API local do Sunshine (porta 47990).");
            emit pendingPairChanged();
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (doc.isObject()) {
            const QJsonObject obj = doc.object();
            if (obj.contains(QStringLiteral("status")) && !obj.value(QStringLiteral("status")).toBool()) {
                m_pendingPairFeedback = tr("O Sunshine recusou o pedido de pareamento.");
                emit pendingPairChanged();
                return;
            }
        }

        const QString approvedName = m_pendingPairClientName;
        m_pendingPairPin.clear();
        m_pendingPairClientName.clear();
        m_pendingPairFeedback.clear();
        m_hasPendingPairRequest = false;
        emit pendingPairChanged();
        setPinFeedback(tr("PIN aceite! «%1» pareado com sucesso.").arg(approvedName));
    });
}

void SunshineHostManager::rejectPendingPair()
{
    m_pendingPairPin.clear();
    m_pendingPairClientName.clear();
    m_pendingPairFeedback.clear();
    m_pendingPairBusy = false;
    m_hasPendingPairRequest = false;
    emit pendingPairChanged();
    setInviteFeedback(tr("Pedido de ligação recusado."));
}

void SunshineHostManager::joinInvite(const QString& inviteCode, QObject* computerManagerObj)
{
    cleanupJoinSession();

    const ParsedInvite parsed = parseInviteUrl(inviteCode);
    if (!parsed.valid) {
        setJoinState(false, false, parsed.error);
        return;
    }

    ComputerManager* cm = qobject_cast<ComputerManager*>(computerManagerObj);
    if (cm == nullptr) {
        setJoinState(false, false, tr("Erro interno: ComputerManager indisponível."));
        return;
    }

    const int generation = ++m_joinGeneration;
    m_joinCm = cm;
    m_joinToken = parsed.token;
    m_joinInvitePort = parsed.port;
    m_joinHostName = parsed.name;
    m_joinTargetHost.clear();
    m_joinTargetUuid.clear();

    QStringList candidates;
    if (!parsed.lanIp.isEmpty()) {
        candidates.append(parsed.lanIp);
    }
    if (!parsed.tailscaleIp.isEmpty() && !candidates.contains(parsed.tailscaleIp)) {
        candidates.append(parsed.tailscaleIp);
    }
    if (!parsed.vpnIp.isEmpty() && !candidates.contains(parsed.vpnIp)) {
        candidates.append(parsed.vpnIp);
    }
    if (!parsed.wanHost.isEmpty() && !candidates.contains(parsed.wanHost)) {
        candidates.append(parsed.wanHost);
    }

    setJoinState(true, false, tr("A procurar «%1»…").arg(parsed.name));

    auto remaining = QSharedPointer<int>::create(candidates.size());
    auto settled = QSharedPointer<bool>::create(false);

    for (const QString& ip : candidates) {
        QTcpSocket* socket = new QTcpSocket(this);
        QTimer* timer = new QTimer(this);
        timer->setSingleShot(true);

        auto finishProbe = [this, socket, timer, ip, generation, remaining, settled](bool ok) {
            if (socket->property("joinProbeDone").toBool()) {
                return;
            }
            socket->setProperty("joinProbeDone", true);
            timer->stop();
            socket->abort();
            socket->deleteLater();
            timer->deleteLater();

            if (generation != m_joinGeneration || *settled) {
                return;
            }

            if (ok) {
                *settled = true;
                startJoinWithTarget(ip, generation);
                return;
            }

            --(*remaining);
            if (*remaining <= 0) {
                *settled = true;
                cleanupJoinSession();
                setJoinState(false, false,
                             tr("Não foi possível alcançar «%1». Verifique LAN, Tailscale, VPN ou o IP público/portas do router e se o convite não expirou.")
                             .arg(m_joinHostName));
            }
        };

        connect(socket, &QTcpSocket::connected, this, [finishProbe]() {
            finishProbe(true);
        });
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
        connect(socket, &QAbstractSocket::errorOccurred, this, [finishProbe](QAbstractSocket::SocketError) {
            finishProbe(false);
        });
#else
        connect(socket, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
                this, [finishProbe](QAbstractSocket::SocketError) {
            finishProbe(false);
        });
#endif
        connect(timer, &QTimer::timeout, this, [finishProbe]() {
            finishProbe(false);
        });

        timer->start(kJoinProbeTimeoutMs);
        socket->connectToHost(ip, parsed.port);
    }
}

void SunshineHostManager::startJoinWithTarget(const QString& targetHost, int generation)
{
    if (generation != m_joinGeneration || m_joinCm.isNull()) {
        return;
    }

    m_joinTargetHost = targetHost;

    const QVector<QSharedPointer<NvComputer>> existing = m_joinCm->getComputers();
    for (const QSharedPointer<NvComputer>& comp : existing) {
        if (computerMatchesHost(comp, targetHost)) {
            QReadLocker lock(&comp->lock);
            const bool alreadyPaired = (comp->pairState == NvComputer::PS_PAIRED);
            lock.unlock();
            if (alreadyPaired) {
                cleanupJoinSession();
                setJoinState(false, true, tr("Este PC já está pareado e pronto a jogar!"));
                return;
            }
            beginJoinPairing(comp, generation);
            return;
        }
    }

    setJoinState(true, false, tr("A adicionar «%1» (%2)…").arg(m_joinHostName, targetHost));

    m_joinStateConn = connect(m_joinCm, &ComputerManager::computerStateChanged,
                              this, [this, targetHost, generation](QSharedPointer<NvComputer> computer) {
        if (generation != m_joinGeneration || !m_joinTargetUuid.isEmpty()) {
            return;
        }
        if (computerMatchesHost(computer, targetHost)) {
            m_joinTimeoutTimer->stop();
            disconnect(m_joinStateConn);
            disconnect(m_joinAddConn);
            beginJoinPairing(computer, generation);
        }
    });

    m_joinAddConn = connect(m_joinCm, &ComputerManager::computerAddCompleted,
                            this, [this, generation](QVariant success, QVariant) {
        if (generation != m_joinGeneration || !m_joinTargetUuid.isEmpty()) {
            return;
        }
        if (!success.toBool()) {
            cleanupJoinSession();
            setJoinState(false, false,
                         tr("Não foi possível ligar ao serviço Sunshine em %1 (porta 47989).").arg(m_joinTargetHost));
        }
    });

    m_joinTimeoutTimer->start(kJoinAddTimeoutMs);
    m_joinCm->addNewHostManually(targetHost);
}

void SunshineHostManager::beginJoinPairing(const QSharedPointer<NvComputer>& computer, int generation)
{
    if (generation != m_joinGeneration || m_joinCm.isNull() || !computer) {
        return;
    }

    {
        QReadLocker lock(&computer->lock);
        m_joinTargetUuid = computer->uuid;
    }

    const QString pin = m_joinCm->generatePinString();
    const QString targetHost = m_joinTargetHost;

    disconnect(m_joinPairConn);
    m_joinPairConn = connect(m_joinCm, &ComputerManager::pairingCompleted,
                             this, [this, generation](QSharedPointer<NvComputer> comp, QString error) {
        if (generation != m_joinGeneration || !comp) {
            return;
        }
        QReadLocker lock(&comp->lock);
        const QString uuid = comp->uuid;
        lock.unlock();
        if (uuid != m_joinTargetUuid) {
            return;
        }
        cleanupJoinSession();
        if (error.isEmpty()) {
            setJoinState(false, true, tr("Pareado com sucesso! Já pode clicar no PC para jogar."));
        } else {
            setJoinState(false, false, error);
        }
    });

    setJoinState(true, false, tr("A iniciar pedido de pareamento com «%1»…").arg(m_joinHostName));

    // Start Sunshine pairing handshake FIRST so the host expects the PIN right away.
    m_joinCm->pairHost(computer, pin);

    QTimer::singleShot(kPairRequestDelayMs, this, [this, targetHost, pin, generation]() {
        if (generation != m_joinGeneration) {
            return;
        }
        sendJoinPairRequest(targetHost, pin, generation);
    });
}

void SunshineHostManager::sendJoinPairRequest(const QString& targetHost, const QString& pin, int generation)
{
    QUrl url;
    url.setScheme(QStringLiteral("http"));
    url.setHost(targetHost);
    url.setPort(m_joinInvitePort);
    url.setPath(QStringLiteral("/pair-request"));

    QJsonObject payload;
    payload.insert(QStringLiteral("token"), m_joinToken);
    payload.insert(QStringLiteral("pin"), pin);
    payload.insert(QStringLiteral("clientName"), sanitizeDeviceName(QHostInfo::localHostName()));
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);

    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    request.setTransferTimeout(kApiTimeoutMs);
#endif

    QNetworkReply* reply = m_nam->post(request, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply, generation]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();

        if (generation != m_joinGeneration || !m_joinBusy) {
            return;
        }

        if (httpStatus == 200 && netError == QNetworkReply::NoError) {
            setJoinState(true, false,
                         tr("Pedido enviado para «%1»! Clique em «Aceitar Ligação» no PC Host…").arg(m_joinHostName));
        } else if (httpStatus == 403) {
            cleanupJoinSession();
            setJoinState(false, false, tr("Convite expirado ou inválido. Peça um novo convite ao Host."));
        } else {
            cleanupJoinSession();
            setJoinState(false, false, tr("Não foi possível entregar o pedido de pareamento ao Host."));
        }
    });
}

void SunshineHostManager::cancelJoin()
{
    const bool wasBusy = m_joinBusy;
    cleanupJoinSession();
    if (wasBusy) {
        setJoinState(false, false, tr("Ligação por convite cancelada."));
    }
}

void SunshineHostManager::cleanupJoinSession()
{
    ++m_joinGeneration;
    if (m_joinTimeoutTimer != nullptr) {
        m_joinTimeoutTimer->stop();
    }
    disconnect(m_joinStateConn);
    disconnect(m_joinAddConn);
    disconnect(m_joinPairConn);
    m_joinStateConn = QMetaObject::Connection();
    m_joinAddConn = QMetaObject::Connection();
    m_joinPairConn = QMetaObject::Connection();
    m_joinCm.clear();
    m_joinTargetHost.clear();
    m_joinToken.clear();
    m_joinTargetUuid.clear();
    m_joinInvitePort = 0;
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

void SunshineHostManager::setHostActionFeedback(const QString& text)
{
    if (m_hostActionFeedback != text) {
        m_hostActionFeedback = text;
        emit hostActionFeedbackChanged();
    }
}

void SunshineHostManager::restartHostClean()
{
    if (!m_installed) {
        setHostActionFeedback(tr("Sunshine não encontrado neste computador."));
        return;
    }
    setHostActionFeedback(tr("A reiniciar o Sunshine de forma limpa…"));
    stopHost();
    QTimer::singleShot(2000, this, [this]() {
        setBusy(false);
        startHost();
        setHostActionFeedback(tr("Sunshine reiniciado. A aguardar porta 47989…"));
    });
}

void SunshineHostManager::terminateCurrentHostSession(const QString& username, const QString& password)
{
    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(username, password, effectiveUser, effectivePass)) {
        setHostActionFeedback(tr("Guarde primeiro as credenciais do Sunshine para cortar sessões ativas."));
        return;
    }

    setHostActionFeedback(tr("A encerrar a sessão ativa no Host…"));
    QNetworkRequest request = createLocalApiRequest(QStringLiteral("/api/apps/close"),
                                                    effectiveUser, effectivePass);
    QNetworkReply* reply = m_nam->post(request, QByteArray("{}"));
    attachLocalSelfSignedSslHandler(reply);

    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QNetworkReply::NetworkError netError = reply->error();
        reply->deleteLater();

        if (httpStatus == 401 || httpStatus == 403) {
            setHostActionFeedback(tr("Credenciais do Sunshine inválidas (HTTP %1).").arg(httpStatus));
            return;
        }
        if (netError != QNetworkReply::NoError) {
            setHostActionFeedback(tr("Não foi possível contactar a API do Sunshine (porta 47990)."));
            return;
        }
        setHostActionFeedback(tr("Sessão ativa encerrada no Host. Pronto para nova ligação."));
        QTimer::singleShot(800, this, &SunshineHostManager::refreshStatus);
    });
}

void SunshineHostManager::updateInternetAdvice()
{
    QString advice;
    if (!m_tailscaleIp.isEmpty()) {
        advice = tr("Acesso fora de casa pronto via Tailscale (%1) — sem abrir portas no router nem sofrer com CGNAT.")
                     .arg(m_tailscaleIp);
    } else if (!m_vpnIp.isEmpty()) {
        advice = tr("VPN ativa detetada (%1). Pode jogar fora de casa com clientes ligados à mesma VPN.")
                     .arg(m_vpnIp);
    } else if (!m_publicIp.isEmpty()) {
        advice = tr("Sem Tailscale. IP público detetado (%1): exige encaminhamento de portas (TCP 47984/47989/48010 + UDP 47998-48000) e operadora sem CGNAT.")
                     .arg(m_publicIp);
    } else if (!m_localIp.isEmpty()) {
        advice = tr("Apenas rede local (LAN %1). Para jogar fora de casa sem mexer no router, instale o Tailscale (grátis).")
                     .arg(m_localIp);
    } else {
        advice = tr("Sem endereço IPv4 ativo detetado. Verifique a ligação Wi-Fi ou cabo de rede.");
    }
    m_internetAdviceText = advice;
}

void SunshineHostManager::checkNetworkAndFirewall()
{
    if (m_firewallBusy) {
        return;
    }
    refreshNetworkAddresses();
    updateInternetAdvice();

#ifdef Q_OS_WIN
    m_firewallBusy = true;
    m_firewallStatusText = tr("A verificar regras da Firewall do Windows…");
    emit firewallStateChanged();

    auto runRuleCheck = [this](const QString& ruleName, std::function<void(bool)> done) {
        QProcess* proc = new QProcess(this);
        QTimer* timeout = new QTimer(proc);
        timeout->setSingleShot(true);

        auto finishedOnce = [proc, timeout, done](bool ok) mutable {
            if (proc->property("fwDone").toBool()) {
                return;
            }
            proc->setProperty("fwDone", true);
            timeout->stop();
            proc->deleteLater();
            done(ok);
        };

        connect(proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [finishedOnce](int exitCode, QProcess::ExitStatus exitStatus) mutable {
                    finishedOnce(exitStatus == QProcess::NormalExit && exitCode == 0);
                });
        connect(proc, &QProcess::errorOccurred,
                this, [finishedOnce](QProcess::ProcessError) mutable {
                    finishedOnce(false);
                });
        connect(timeout, &QTimer::timeout,
                this, [proc, finishedOnce]() mutable {
                    proc->kill();
                    finishedOnce(false);
                });

        timeout->start(4000);
        proc->start(QStringLiteral("netsh.exe"),
                    QStringList() << QStringLiteral("advfirewall")
                                  << QStringLiteral("firewall")
                                  << QStringLiteral("show")
                                  << QStringLiteral("rule")
                                  << (QStringLiteral("name=") + ruleName));
    };

    runRuleCheck(QStringLiteral("Luar Play Host TCP"), [this, runRuleCheck](bool tcpOk) {
        runRuleCheck(QStringLiteral("Luar Play Host UDP"), [this, runRuleCheck, tcpOk](bool udpOk) {
            runRuleCheck(QStringLiteral("Luar Play IDE Companion TCP"), [this, tcpOk, udpOk](bool ideRuleOk) {
                m_firewallReady = tcpOk && udpOk;
                m_firewallBusy = false;
                if (m_firewallReady) {
                    m_firewallStatusText = ideRuleOk
                        ? tr("Firewall pronta: regras de streaming TCP/UDP e regra privada do IDE Companion (TCP 47996 · LAN/Tailscale) ativas.")
                        : tr("Firewall pronta para streaming (TCP 47984–48010 e UDP 47998–48000). Para o modo IDE Companion, clique em «Abrir Portas (1 Clique)» para criar a regra privada TCP 47996.");
                } else if (tcpOk || udpOk) {
                    m_firewallStatusText = tr("Regras da Firewall incompletas (%1). Clique em «Abrir Portas (1 Clique)».")
                                               .arg(tcpOk ? QStringLiteral("falta UDP") : QStringLiteral("falta TCP"));
                } else {
                    m_firewallStatusText = tr("Regras dedicadas do Luar Play não encontradas na Firewall. Se o telemóvel não conseguir ligar, clique em «Abrir Portas (1 Clique)».");
                }
                emit firewallStateChanged();
            });
        });
    });
#else
    m_firewallReady = true;
    m_firewallBusy = false;
    m_firewallStatusText = tr("Em Linux/macOS a firewall é gerida pelo sistema (ex.: ufw / firewalld). Portas: TCP 47984, 47989, 47990, 47995, 48010 e UDP 47998-48000.");
    emit firewallStateChanged();
#endif
}

void SunshineHostManager::configureWindowsFirewall()
{
#ifdef Q_OS_WIN
    if (m_firewallBusy) {
        return;
    }
    m_firewallBusy = true;
    m_firewallStatusText = tr("A aguardar permissão de administrador (UAC) para abrir as portas na Firewall…");
    emit firewallStateChanged();

    const wchar_t* params =
        L"/s /c \"netsh advfirewall firewall delete rule name=\"Luar Play Host TCP\" >nul 2>&1 "
        L"& netsh advfirewall firewall delete rule name=\"Luar Play Host Admin TCP\" >nul 2>&1 "
        L"& netsh advfirewall firewall delete rule name=\"Luar Play Host UDP\" >nul 2>&1 "
        L"& netsh advfirewall firewall delete rule name=\"Luar Play IDE Companion TCP\" >nul 2>&1 "
        L"& netsh advfirewall firewall add rule name=\"Luar Play Host TCP\" dir=in action=allow protocol=TCP localport=47984,47989,48010 profile=private "
        L"& netsh advfirewall firewall add rule name=\"Luar Play Host Admin TCP\" dir=in action=allow protocol=TCP localport=47990,47995 profile=private remoteip=localsubnet,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,100.64.0.0/10,fe80::/10,fc00::/7 "
        L"& netsh advfirewall firewall add rule name=\"Luar Play Host UDP\" dir=in action=allow protocol=UDP localport=47998-48000 profile=private "
        L"& netsh advfirewall firewall add rule name=\"Luar Play IDE Companion TCP\" dir=in action=allow protocol=TCP localport=47996 profile=private remoteip=localsubnet,10.0.0.0/8,172.16.0.0/12,192.168.0.0/16,100.64.0.0/10,fe80::/10,fc00::/7\"";

    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = nullptr;
    sei.lpVerb = L"runas";
    sei.lpFile = L"cmd.exe";
    sei.lpParameters = params;
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        m_firewallBusy = false;
        m_firewallStatusText = (err == ERROR_CANCELLED)
            ? tr("Pedido de administrador (UAC) cancelado. Nenhuma regra foi alterada.")
            : tr("Não foi possível abrir o pedido de administrador (erro %1).").arg(static_cast<qulonglong>(err));
        emit firewallStateChanged();
        return;
    }

    if (sei.hProcess) {
        HANDLE hProc = sei.hProcess;
        QTimer* waitTimer = new QTimer(this);
        waitTimer->setInterval(350);
        auto ticks = QSharedPointer<int>::create(0);
        connect(waitTimer, &QTimer::timeout, this, [this, waitTimer, hProc, ticks]() {
            const DWORD waitRes = WaitForSingleObject(hProc, 0);
            *ticks += 1;
            if (waitRes != WAIT_TIMEOUT || *ticks >= 90) {
                waitTimer->stop();
                waitTimer->deleteLater();
                CloseHandle(hProc);
                m_firewallBusy = false;
                checkNetworkAndFirewall();
            }
        });
        waitTimer->start();
    } else {
        QTimer::singleShot(1500, this, [this]() {
            m_firewallBusy = false;
            checkNetworkAndFirewall();
        });
    }
#else
    m_firewallStatusText = tr("A configuração automática de firewall está disponível apenas no Windows.");
    emit firewallStateChanged();
#endif
}

void SunshineHostManager::runCompanionSetup(bool installSunshine,
                                            bool autoConfigSunshine,
                                            bool installTailscale)
{
    if (!installSunshine && !autoConfigSunshine && !installTailscale) {
        m_companionStatusText = tr("Selecione pelo menos uma opção antes de executar.");
        emit companionStateChanged();
        return;
    }

#ifdef Q_OS_WIN
    if (m_companionBusy) {
        return;
    }

    QFile scriptRes(QStringLiteral(":/scripts/setup-companions.ps1"));
    if (!scriptRes.open(QIODevice::ReadOnly)) {
        m_companionStatusText = tr("Script de instalação ausente nos recursos da aplicação.");
        emit companionStateChanged();
        return;
    }

    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString scriptPath = QDir(tempDir)
        .filePath(QStringLiteral("LuarPlay-companions-%1.ps1").arg(QCoreApplication::applicationPid()));
    const QString logPath = QDir(tempDir)
        .filePath(QStringLiteral("LuarPlay-companions-%1.log").arg(QCoreApplication::applicationPid()));
    const QByteArray scriptData = scriptRes.readAll();

    QSaveFile out(scriptPath);
    if (!out.open(QIODevice::WriteOnly) ||
        out.write(scriptData) != scriptData.size() ||
        !out.commit()) {
        m_companionStatusText = tr("Não foi possível preparar o script temporário de instalação.");
        emit companionStateChanged();
        return;
    }

    QStringList args;
    args << QStringLiteral("-NoProfile")
         << QStringLiteral("-NonInteractive")
         << QStringLiteral("-WindowStyle") << QStringLiteral("Hidden")
         << QStringLiteral("-ExecutionPolicy") << QStringLiteral("Bypass")
         << QStringLiteral("-File") << QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(scriptPath))
         << QStringLiteral("-LogPath") << QStringLiteral("\"%1\"").arg(QDir::toNativeSeparators(logPath));
    if (installSunshine) {
        args << QStringLiteral("-InstallSunshine");
    }
    if (autoConfigSunshine) {
        args << QStringLiteral("-AutoConfigSunshine");
    }
    if (installTailscale) {
        args << QStringLiteral("-InstallTailscale");
    }

    QString psExe = QStringLiteral("powershell.exe");
    const QString sysRoot = qEnvironmentVariable("SystemRoot");
    if (!sysRoot.isEmpty()) {
        const QString fullPs = QDir(sysRoot).filePath(QStringLiteral("System32/WindowsPowerShell/v1.0/powershell.exe"));
        if (QFileInfo::exists(fullPs)) {
            psExe = QDir::toNativeSeparators(fullPs);
        }
    }

    const std::wstring psExeW = psExe.toStdWString();
    const std::wstring paramsW = args.join(QLatin1Char(' ')).toStdWString();
    const std::wstring dirW = QDir::toNativeSeparators(tempDir).toStdWString();

    m_companionBusy = true;
    m_companionStatusText = tr("A aguardar permissão de administrador (UAC) para instalar/atualizar e configurar os componentes selecionados…");
    emit companionStateChanged();

    SHELLEXECUTEINFOW sei;
    ZeroMemory(&sei, sizeof(sei));
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.hwnd = nullptr;
    sei.lpVerb = L"runas";
    sei.lpFile = psExeW.c_str();
    sei.lpParameters = paramsW.c_str();
    sei.lpDirectory = dirW.c_str();
    sei.nShow = SW_HIDE;

    if (!ShellExecuteExW(&sei)) {
        const DWORD err = GetLastError();
        QFile::remove(scriptPath);
        m_companionBusy = false;
        m_companionStatusText = (err == ERROR_CANCELLED)
            ? tr("Pedido de administrador (UAC) cancelado. Nenhuma alteração foi efetuada.")
            : tr("Não foi possível iniciar o assistente (erro %1).").arg(static_cast<qulonglong>(err));
        emit companionStateChanged();
        return;
    }

    if (sei.hProcess) {
        HANDLE hProc = sei.hProcess;
        QTimer* waitTimer = new QTimer(this);
        waitTimer->setInterval(750);
        auto ticks = QSharedPointer<int>::create(0);
        connect(waitTimer, &QTimer::timeout, this, [this, waitTimer, hProc, ticks, scriptPath, logPath]() {
            const DWORD waitRes = WaitForSingleObject(hProc, 0);
            *ticks += 1;
            if (waitRes != WAIT_TIMEOUT || *ticks >= 480) {
                waitTimer->stop();
                waitTimer->deleteLater();
                CloseHandle(hProc);
                QFile::remove(scriptPath);
                m_companionBusy = false;

                QString summary;
                QFile logFile(logPath);
                if (logFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    const QString text = QString::fromUtf8(logFile.readAll());
                    const int idx = text.lastIndexOf(QStringLiteral("SUMMARY:"));
                    if (idx >= 0) {
                        summary = text.mid(idx + 8).section(QLatin1Char('\n'), 0, 0).trimmed();
                    }
                }
                m_companionStatusText = summary.isEmpty()
                    ? tr("Operação concluída. Verifique o estado acima ou o log em %TEMP%.")
                    : tr("Concluído: %1").arg(summary);
                emit companionStateChanged();
                refreshStatus();
                checkNetworkAndFirewall();
            }
        });
        waitTimer->start();
    } else {
        m_companionBusy = false;
        m_companionStatusText = tr("Assistente iniciado. Aguarde alguns instantes e clique em Atualizar Estado.");
        emit companionStateChanged();
    }
#else
    Q_UNUSED(installSunshine);
    Q_UNUSED(autoConfigSunshine);
    Q_UNUSED(installTailscale);
    m_companionStatusText = tr("A instalação/auto-configuração automática está disponível apenas no Windows. Utilize os botões das páginas oficiais abaixo.");
    emit companionStateChanged();
#endif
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

void SunshineHostManager::setThemeId(const QString& themeId)
{
    const QString normalized = normalizeThemeId(themeId);
    if (m_themeId == normalized) {
        return;
    }
    m_themeId = normalized;
    QSettings uiSettings;
    uiSettings.beginGroup(kUiGroup);
    uiSettings.setValue(kThemeKey, m_themeId);
    uiSettings.endGroup();
    uiSettings.sync();
    emit themeIdChanged();
}

void SunshineHostManager::markWhatsNewSeen()
{
    if (!m_hasUnseenWhatsNew) {
        return;
    }
    m_hasUnseenWhatsNew = false;
    QSettings uiSettings;
    uiSettings.beginGroup(kUiGroup);
    uiSettings.setValue(kLastSeenVersionKey, QStringLiteral(VERSION_STR));
    uiSettings.endGroup();
    uiSettings.sync();
    emit whatsNewChanged();
}

QString SunshineHostManager::buildDiagnosticsReport() const
{
    QStringList lines;
    lines << QStringLiteral("Luar Play Desktop — Diagnóstico");
    lines << QStringLiteral("Versão: %1").arg(QStringLiteral(VERSION_STR));
    lines << QStringLiteral("Sistema: %1").arg(QSysInfo::prettyProductName());
    lines << QStringLiteral("Arquitetura: %1").arg(QSysInfo::currentCpuArchitecture());
    lines << QStringLiteral("Qt runtime: %1").arg(QString::fromLatin1(qVersion()));
    lines << QStringLiteral("Tema: %1").arg(m_themeId);
    lines << QStringLiteral("Sunshine instalado: %1").arg(m_installed ? QStringLiteral("sim") : QStringLiteral("não"));
    lines << QStringLiteral("Sunshine ativo (47989): %1").arg(m_running ? QStringLiteral("sim") : QStringLiteral("não"));
    lines << QStringLiteral("WebUI local (47990): %1").arg(m_webUiReachable ? QStringLiteral("sim") : QStringLiteral("não"));
    lines << QStringLiteral("LAN IPv4 detetado: %1").arg(m_localIp.isEmpty() ? QStringLiteral("não") : QStringLiteral("sim"));
    lines << QStringLiteral("Tailscale detetado: %1").arg(m_tailscaleIp.isEmpty() ? QStringLiteral("não") : QStringLiteral("sim"));
    lines << QStringLiteral("Firewall pronta: %1").arg(m_firewallReady ? QStringLiteral("sim") : QStringLiteral("não"));
    if (!m_firewallStatusText.isEmpty()) {
        lines << QStringLiteral("Estado da Firewall: %1").arg(m_firewallStatusText);
    }
    lines << QStringLiteral("Credenciais guardadas: %1").arg(hasSavedCredentials()
                ? (savedCredentialsPersistent() ? QStringLiteral("sim (DPAPI)") : QStringLiteral("sim (sessão)"))
                : QStringLiteral("não"));
    return lines.join(QLatin1Char('\n'));
}

void SunshineHostManager::setProfileFeedback(const QString& text)
{
    if (m_profileFeedback != text) {
        m_profileFeedback = text;
        emit profileFeedbackChanged();
    }
}

QString SunshineHostManager::pickCoverImageFile()
{
#ifdef Q_OS_WIN
    wchar_t fileBuf[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = L"Imagens (*.png;*.jpg;*.jpeg;*.webp)\0*.png;*.jpg;*.jpeg;*.webp\0Todos os ficheiros (*.*)\0*.*\0\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Escolher capa personalizada";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (GetOpenFileNameW(&ofn)) {
        return QString::fromWCharArray(fileBuf);
    }
#endif
    return QString();
}

void SunshineHostManager::setCustomAppCover(const QString& appName, const QString& imageFilePath)
{
    const QString trimmedName = appName.trimmed();
    const QString trimmedPath = imageFilePath.trimmed();
    if (trimmedName.isEmpty() || trimmedPath.isEmpty() || !QFileInfo::exists(trimmedPath)) {
        setAppsFeedback(tr("Ficheiro de capa inválido ou inexistente."));
        setSyncFeedback(tr("Ficheiro de capa inválido ou inexistente."));
        return;
    }

    QImage probe(trimmedPath);
    if (probe.isNull()) {
        setAppsFeedback(tr("Formato de imagem inválido."));
        setSyncFeedback(tr("Formato de imagem inválido."));
        return;
    }

    const QString pngPath = prepareSunshineCoverPng(trimmedName, QString(), trimmedPath);
    if (pngPath.isEmpty()) {
        setAppsFeedback(tr("Não foi possível converter a imagem para PNG."));
        setSyncFeedback(tr("Não foi possível converter a imagem para PNG."));
        return;
    }

    QSettings settings;
    settings.beginGroup(kCustomCoversGroup);
    settings.setValue(trimmedName.toLower(), pngPath);
    settings.endGroup();
    settings.sync();

    setAppsFeedback(tr("Capa personalizada guardada para «%1».").arg(trimmedName));
    setSyncFeedback(tr("Capa personalizada guardada para «%1».").arg(trimmedName));

    if (!m_running) {
        return;
    }
    QString effectiveUser;
    QString effectivePass;
    if (!resolveCredentials(QString(), QString(), effectiveUser, effectivePass)) {
        return;
    }

    QNetworkRequest getReq = createLocalApiRequest(QStringLiteral("/api/apps"), effectiveUser, effectivePass);
    QNetworkReply* getReply = m_nam->get(getReq);
    attachLocalSelfSignedSslHandler(getReply);

    connect(getReply, &QNetworkReply::finished, this, [this, getReply, trimmedName, pngPath, effectiveUser, effectivePass]() {
        const int httpStatus = getReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QByteArray data = getReply->readAll();
        const QNetworkReply::NetworkError netError = getReply->error();
        getReply->deleteLater();

        if (netError != QNetworkReply::NoError || httpStatus < 200 || httpStatus >= 300) {
            return;
        }

        const QJsonDocument doc = QJsonDocument::fromJson(data);
        if (!doc.isObject()) {
            return;
        }
        const QJsonArray arr = doc.object().value(QStringLiteral("apps")).toArray();
        const QString targetLower = trimmedName.toLower();
        for (int i = 0; i < arr.size(); ++i) {
            if (!arr.at(i).isObject()) {
                continue;
            }
            const QJsonObject appObj = arr.at(i).toObject();
            if (appObj.value(QStringLiteral("name")).toString().trimmed().toLower() != targetLower) {
                continue;
            }
            QJsonObject payload = appObj;
            payload.insert(QStringLiteral("index"), i);
            payload.insert(QStringLiteral("image-path"), pngPath);

            QNetworkRequest postReq = createLocalApiRequest(QStringLiteral("/api/apps"), effectiveUser, effectivePass);
            QNetworkReply* postReply = m_nam->post(postReq, QJsonDocument(payload).toJson(QJsonDocument::Compact));
            attachLocalSelfSignedSslHandler(postReply);
            connect(postReply, &QNetworkReply::finished, this, [this, postReply, trimmedName, effectiveUser, effectivePass]() {
                const int postStatus = postReply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                const QNetworkReply::NetworkError postErr = postReply->error();
                postReply->deleteLater();
                if (postErr == QNetworkReply::NoError && postStatus >= 200 && postStatus < 300) {
                    setAppsFeedback(tr("Capa personalizada aplicada no Sunshine para «%1»!").arg(trimmedName));
                    setSyncFeedback(tr("Capa personalizada aplicada no Sunshine para «%1»!").arg(trimmedName));
                    fetchSunshineApps(effectiveUser, effectivePass);
                }
            });
            break;
        }
    });
}

bool SunshineHostManager::exportProfileBackup()
{
    QString targetPath;
#ifdef Q_OS_WIN
    wchar_t fileBuf[MAX_PATH] = L"LuarPlay-perfil.json";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = L"Perfil Luar Play (*.json)\0*.json\0\0";
    ofn.lpstrDefExt = L"json";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Exportar perfil do Luar Play";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&ofn)) {
        return false;
    }
    targetPath = QString::fromWCharArray(fileBuf);
#else
    targetPath = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .filePath(QStringLiteral("LuarPlay-perfil.json"));
#endif

    QJsonObject root;
    root.insert(QStringLiteral("schema"), 1);
    root.insert(QStringLiteral("appVersion"), QStringLiteral(VERSION_STR));
    root.insert(QStringLiteral("themeId"), m_themeId);

    StreamingPreferences* prefs = StreamingPreferences::get();
    if (prefs != nullptr) {
        QJsonObject streaming;
        streaming.insert(QStringLiteral("width"), prefs->width);
        streaming.insert(QStringLiteral("height"), prefs->height);
        streaming.insert(QStringLiteral("fps"), prefs->fps);
        streaming.insert(QStringLiteral("bitrateKbps"), prefs->bitrateKbps);
        streaming.insert(QStringLiteral("enableHdr"), prefs->enableHdr);
        streaming.insert(QStringLiteral("enableVsync"), prefs->enableVsync);
        streaming.insert(QStringLiteral("framePacing"), prefs->framePacing);
        streaming.insert(QStringLiteral("videoCodecConfig"), static_cast<int>(prefs->videoCodecConfig));
        streaming.insert(QStringLiteral("showPerformanceOverlay"), prefs->showPerformanceOverlay);
        root.insert(QStringLiteral("streaming"), streaming);
    }

    QSettings settings;
    settings.beginGroup(kUiGroup);
    QJsonObject localOverlay;
    localOverlay.insert(QStringLiteral("autoShowOnLaunch"), settings.value(kOverlayAutoShowKey, true).toBool());
    localOverlay.insert(QStringLiteral("corner"), normalizeOverlayCorner(settings.value(kOverlayCornerKey, QStringLiteral("top-left")).toString()));
    localOverlay.insert(QStringLiteral("compactMode"), settings.value(kOverlayCompactKey, false).toBool());
    localOverlay.insert(QStringLiteral("opacity"), qBound(0.45, settings.value(kOverlayOpacityKey, 0.88).toDouble(), 1.0));
    settings.endGroup();
    root.insert(QStringLiteral("localOverlay"), localOverlay);

    // Strictly exclude SunshineHost credentials/passwords from profile backups.
    QJsonObject covers;
    settings.beginGroup(kCustomCoversGroup);
    const QStringList coverKeys = settings.childKeys();
    for (const QString& key : coverKeys) {
        const QString val = settings.value(key).toString().trimmed();
        if (!val.isEmpty()) {
            covers.insert(key, val);
        }
    }
    settings.endGroup();
    root.insert(QStringLiteral("customCovers"), covers);

    QSaveFile saveFile(targetPath);
    if (!saveFile.open(QIODevice::WriteOnly)) {
        setProfileFeedback(tr("Erro ao guardar perfil: %1").arg(saveFile.errorString()));
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (saveFile.write(payload) != payload.size() || !saveFile.commit()) {
        setProfileFeedback(tr("Erro ao gravar ficheiro de perfil."));
        return false;
    }

    setProfileFeedback(tr("Perfil guardado em: %1").arg(QFileInfo(targetPath).fileName()));
    return true;
}

bool SunshineHostManager::importProfileBackup()
{
    QString sourcePath;
#ifdef Q_OS_WIN
    wchar_t fileBuf[MAX_PATH] = { 0 };
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = nullptr;
    ofn.lpstrFilter = L"Perfil Luar Play (*.json)\0*.json\0\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrTitle = L"Restaurar perfil do Luar Play";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&ofn)) {
        return false;
    }
    sourcePath = QString::fromWCharArray(fileBuf);
#else
    sourcePath = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
        .filePath(QStringLiteral("LuarPlay-perfil.json"));
#endif

    QFile file(sourcePath);
    if (!file.exists() || file.size() <= 0 || file.size() > 2 * 1024 * 1024) {
        setProfileFeedback(tr("Ficheiro de perfil inválido ou demasiado grande."));
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        setProfileFeedback(tr("Não foi possível abrir o ficheiro de perfil."));
        return false;
    }

    QJsonParseError parseErr;
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseErr);
    file.close();
    if (parseErr.error != QJsonParseError::NoError || !doc.isObject()) {
        setProfileFeedback(tr("JSON de perfil inválido."));
        return false;
    }

    const QJsonObject root = doc.object();
    if (root.value(QStringLiteral("schema")).toInt(-1) != 1) {
        setProfileFeedback(tr("Versão de perfil não suportada."));
        return false;
    }

    if (root.contains(QStringLiteral("themeId"))) {
        setThemeId(root.value(QStringLiteral("themeId")).toString());
    }

    if (root.value(QStringLiteral("streaming")).isObject()) {
        const QJsonObject st = root.value(QStringLiteral("streaming")).toObject();
        StreamingPreferences* prefs = StreamingPreferences::get();
        if (prefs != nullptr) {
            if (st.contains(QStringLiteral("width")))
                prefs->width = qBound(640, st.value(QStringLiteral("width")).toInt(prefs->width), 7680);
            if (st.contains(QStringLiteral("height")))
                prefs->height = qBound(360, st.value(QStringLiteral("height")).toInt(prefs->height), 4320);
            if (st.contains(QStringLiteral("fps")))
                prefs->fps = qBound(30, st.value(QStringLiteral("fps")).toInt(prefs->fps), 240);
            if (st.contains(QStringLiteral("bitrateKbps")))
                prefs->bitrateKbps = qBound(500, st.value(QStringLiteral("bitrateKbps")).toInt(prefs->bitrateKbps), 150000);
            if (st.contains(QStringLiteral("enableHdr")))
                prefs->enableHdr = st.value(QStringLiteral("enableHdr")).toBool(prefs->enableHdr);
            if (st.contains(QStringLiteral("enableVsync")))
                prefs->enableVsync = st.value(QStringLiteral("enableVsync")).toBool(prefs->enableVsync);
            if (st.contains(QStringLiteral("framePacing")))
                prefs->framePacing = st.value(QStringLiteral("framePacing")).toBool(prefs->framePacing);
            if (st.contains(QStringLiteral("videoCodecConfig"))) {
                const int codec = qBound(0, st.value(QStringLiteral("videoCodecConfig")).toInt(0), 4);
                prefs->videoCodecConfig = static_cast<StreamingPreferences::VideoCodecConfig>(codec);
            }
            if (st.contains(QStringLiteral("showPerformanceOverlay")))
                prefs->showPerformanceOverlay = st.value(QStringLiteral("showPerformanceOverlay")).toBool(prefs->showPerformanceOverlay);
            prefs->save();
            emit prefs->displayModeChanged();
            emit prefs->bitrateChanged();
            emit prefs->enableHdrChanged();
            emit prefs->enableVsyncChanged();
            emit prefs->framePacingChanged();
            emit prefs->videoCodecConfigChanged();
            emit prefs->showPerformanceOverlayChanged();
        }
    }

    QSettings settings;
    if (root.value(QStringLiteral("localOverlay")).isObject()) {
        const QJsonObject ov = root.value(QStringLiteral("localOverlay")).toObject();
        settings.beginGroup(kUiGroup);
        if (ov.contains(QStringLiteral("autoShowOnLaunch"))) {
            settings.setValue(kOverlayAutoShowKey, ov.value(QStringLiteral("autoShowOnLaunch")).toBool(true));
        }
        if (ov.contains(QStringLiteral("corner"))) {
            settings.setValue(kOverlayCornerKey, normalizeOverlayCorner(ov.value(QStringLiteral("corner")).toString()));
        }
        if (ov.contains(QStringLiteral("compactMode"))) {
            settings.setValue(kOverlayCompactKey, ov.value(QStringLiteral("compactMode")).toBool(false));
        }
        if (ov.contains(QStringLiteral("opacity"))) {
            settings.setValue(kOverlayOpacityKey, qBound(0.45, ov.value(QStringLiteral("opacity")).toDouble(0.88), 1.0));
        }
        settings.endGroup();
    }

    if (root.value(QStringLiteral("customCovers")).isObject()) {
        const QJsonObject covers = root.value(QStringLiteral("customCovers")).toObject();
        settings.beginGroup(kCustomCoversGroup);
        for (auto it = covers.constBegin(); it != covers.constEnd(); ++it) {
            const QString key = it.key().trimmed().toLower();
            const QString path = it.value().toString().trimmed();
            if (!key.isEmpty() && !path.isEmpty() && QFileInfo::exists(path)) {
                settings.setValue(key, path);
            }
        }
        settings.endGroup();
    }
    settings.sync();

    setProfileFeedback(tr("Perfil restaurado com sucesso (%1).").arg(QFileInfo(sourcePath).fileName()));
    return true;
}
