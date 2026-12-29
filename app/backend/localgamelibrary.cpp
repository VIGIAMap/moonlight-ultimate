#include "localgamelibrary.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRegularExpression>
#include <QRunnable>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>

namespace {

bool isIgnoredSteamApp(const QString& name)
{
    const QString lower = name.toLower();
    return lower.isEmpty() ||
           lower.contains(QLatin1String("steamworks common redistributables")) ||
           lower.contains(QLatin1String("proton ")) ||
           lower.contains(QLatin1String("steam linux runtime")) ||
           lower == QLatin1String("steamvr");
}

QString extractAcfValue(const QString& content, const QString& key)
{
    const QRegularExpression re(
        QStringLiteral("\"") + QRegularExpression::escape(key) + QStringLiteral("\"\\s+\"([^\"]*)\""),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = re.match(content);
    return match.hasMatch() ? match.captured(1).trimmed() : QString();
}

QString findSteamCoverPath(const QStringList& steamRoots, const QString& appId)
{
    const QStringList preferredNames = QStringList()
        << QStringLiteral("library_600x900.jpg")
        << QStringLiteral("library_capsule.jpg")
        << QStringLiteral("library_600x900_2x.jpg")
        << QStringLiteral("library_header.jpg")
        << QStringLiteral("header.jpg");

    const QStringList legacyNames = QStringList()
        << (appId + QStringLiteral("_library_600x900.jpg"))
        << (appId + QStringLiteral("_header.jpg"));

    for (const QString& root : steamRoots) {
        const QString cacheDirPath = QDir::cleanPath(root + QStringLiteral("/appcache/librarycache"));
        QDir cacheDir(cacheDirPath);
        if (!cacheDir.exists()) {
            continue;
        }

        // 1. Classic folder: librarycache/<appId>/<file>
        QDir appDir(cacheDir.filePath(appId));
        if (appDir.exists()) {
            for (const QString& name : preferredNames) {
                const QString candidate = appDir.filePath(name);
                if (QFileInfo::exists(candidate)) {
                    return candidate;
                }
            }
            // 2. Modern Steam hashed subfolder: librarycache/<appId>/<sha1>/<file>
            const QStringList subDirs = appDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            for (const QString& sub : subDirs) {
                QDir hashDir(appDir.filePath(sub));
                for (const QString& name : preferredNames) {
                    const QString candidate = hashDir.filePath(name);
                    if (QFileInfo::exists(candidate)) {
                        return candidate;
                    }
                }
            }
        }

        // 3. Legacy flat file: librarycache/<appId>_library_600x900.jpg
        for (const QString& name : legacyNames) {
            const QString candidate = cacheDir.filePath(name);
            if (QFileInfo::exists(candidate)) {
                return candidate;
            }
        }
    }
    return QString();
}

QString findLocalInstallCover(const QString& installDir, const QString& gogGameId = QString())
{
    if (installDir.isEmpty()) {
        return QString();
    }
    QDir dir(installDir);
    if (!dir.exists()) {
        return QString();
    }

    if (!gogGameId.isEmpty()) {
        const QString gogIco = dir.filePath(QStringLiteral("goggame-%1.ico").arg(gogGameId));
        if (QFileInfo::exists(gogIco)) {
            return gogIco;
        }
    }

    const QStringList filters = QStringList()
        << QStringLiteral("*.png")
        << QStringLiteral("*.jpg")
        << QStringLiteral("*.jpeg");
    const QStringList files = dir.entryList(filters, QDir::Files);
    const QRegularExpression hintRe(QStringLiteral("(cover|poster|capsule|boxart|header|logo)"),
                                    QRegularExpression::CaseInsensitiveOption);
    for (const QString& f : files) {
        if (hintRe.match(f).hasMatch()) {
            return dir.filePath(f);
        }
    }
    return QString();
}

void addGameIfUnique(QVariantList& out, QSet<QString>& seenIds,
                     const QString& id, const QString& name,
                     const QString& source, const QString& launchTarget,
                     const QString& installDir, const QString& coverPath,
                     const QString& fallbackCoverUrl = QString(),
                     const QString& headerCoverUrl = QString())
{
    if (id.isEmpty() || name.isEmpty() || launchTarget.isEmpty() || seenIds.contains(id)) {
        return;
    }
    QString effectiveCoverPath = coverPath;
    {
        QSettings settings;
        settings.beginGroup(QStringLiteral("LuarPlayCustomCovers"));
        const QString customPath = settings.value(name.trimmed().toLower()).toString().trimmed();
        settings.endGroup();
        if (!customPath.isEmpty() && QFileInfo::exists(customPath)) {
            effectiveCoverPath = customPath;
        }
    }
    seenIds.insert(id);
    QVariantMap item;
    item.insert(QStringLiteral("id"), id);
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("source"), source);
    item.insert(QStringLiteral("launchTarget"), launchTarget);
    item.insert(QStringLiteral("installDir"), installDir);
    item.insert(QStringLiteral("coverPath"), effectiveCoverPath);
    item.insert(QStringLiteral("coverUrl"), effectiveCoverPath.isEmpty() ? QString() : QUrl::fromLocalFile(effectiveCoverPath).toString());
    item.insert(QStringLiteral("fallbackCoverUrl"), fallbackCoverUrl);
    item.insert(QStringLiteral("headerCoverUrl"), headerCoverUrl);
    out.append(item);
}

QStringList findSteamRoots()
{
    QStringList steamRoots;
#ifdef Q_OS_WIN
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    const QString regPath = reg.value(QStringLiteral("SteamPath")).toString();
    if (!regPath.isEmpty()) {
        steamRoots.append(QDir::cleanPath(QDir::fromNativeSeparators(regPath)));
    }
    steamRoots.append(QStringLiteral("C:/Program Files (x86)/Steam"));
    steamRoots.append(QStringLiteral("C:/Program Files/Steam"));
#else
    steamRoots.append(QDir::homePath() + QStringLiteral("/.local/share/Steam"));
    steamRoots.append(QDir::homePath() + QStringLiteral("/.steam/steam"));
    steamRoots.append(QDir::homePath() + QStringLiteral("/Library/Application Support/Steam"));
#endif
    QStringList existing;
    for (const QString& r : steamRoots) {
        const QString clean = QDir::cleanPath(r);
        if (QDir(clean).exists() && !existing.contains(clean)) {
            existing.append(clean);
        }
    }
    return existing;
}

void scanSteamGames(const QStringList& steamRoots, QVariantList& out, QSet<QString>& seenIds)
{
    QSet<QString> libraryDirs;
    const QRegularExpression pathRe(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));

    for (const QString& normalized : steamRoots) {
        libraryDirs.insert(normalized);

        QFile vdf(normalized + QStringLiteral("/steamapps/libraryfolders.vdf"));
        if (vdf.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString content = QString::fromUtf8(vdf.readAll());
            QRegularExpressionMatchIterator it = pathRe.globalMatch(content);
            while (it.hasNext()) {
                QString libPath = it.next().captured(1);
                libPath.replace(QLatin1String("\\\\"), QLatin1String("/"));
                libPath = QDir::cleanPath(libPath);
                if (QDir(libPath).exists()) {
                    libraryDirs.insert(libPath);
                }
            }
        }
    }

    for (const QString& lib : libraryDirs) {
        QDir steamApps(lib + QStringLiteral("/steamapps"));
        if (!steamApps.exists()) {
            continue;
        }
        const QStringList manifests = steamApps.entryList(QStringList() << QStringLiteral("appmanifest_*.acf"),
                                                          QDir::Files);
        for (const QString& fileName : manifests) {
            QFile f(steamApps.filePath(fileName));
            if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                continue;
            }
            const QString content = QString::fromUtf8(f.readAll());
            const QString appId = extractAcfValue(content, QStringLiteral("appid"));
            const QString name = extractAcfValue(content, QStringLiteral("name"));
            const QString installDirName = extractAcfValue(content, QStringLiteral("installdir"));
            if (appId.isEmpty() || isIgnoredSteamApp(name)) {
                continue;
            }
            const QString fullDir = installDirName.isEmpty()
                ? QString()
                : steamApps.filePath(QStringLiteral("common/") + installDirName);
            const QString coverPath = findSteamCoverPath(steamRoots, appId);
            const QString fallbackPoster = QStringLiteral(
                "https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/%1/library_600x900.jpg").arg(appId);
            const QString fallbackHeader = QStringLiteral(
                "https://shared.fastly.steamstatic.com/store_item_assets/steam/apps/%1/header.jpg").arg(appId);

            addGameIfUnique(out, seenIds,
                            QStringLiteral("steam:") + appId,
                            name,
                            QStringLiteral("Steam"),
                            QStringLiteral("steam://rungameid/") + appId,
                            fullDir,
                            coverPath,
                            fallbackPoster,
                            fallbackHeader);
        }
    }
}

void scanEpicGames(QVariantList& out, QSet<QString>& seenIds)
{
#ifdef Q_OS_WIN
    QDir manifestsDir(QStringLiteral("C:/ProgramData/Epic/EpicGamesLauncher/Data/Manifests"));
    if (!manifestsDir.exists()) {
        return;
    }
    const QStringList files = manifestsDir.entryList(QStringList() << QStringLiteral("*.item"), QDir::Files);
    for (const QString& fileName : files) {
        QFile f(manifestsDir.filePath(fileName));
        if (!f.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) {
            continue;
        }
        const QJsonObject obj = doc.object();
        const QString displayName = obj.value(QStringLiteral("DisplayName")).toString().trimmed();
        const QString appName = obj.value(QStringLiteral("AppName")).toString().trimmed();
        const QString installLoc = obj.value(QStringLiteral("InstallLocation")).toString().trimmed();
        const bool isIncomplete = obj.value(QStringLiteral("bIsIncompleteInstall")).toBool(false);
        const QString mainGameAppName = obj.value(QStringLiteral("MainGameAppName")).toString().trimmed();
        if (displayName.isEmpty() || appName.isEmpty() || isIncomplete) {
            continue;
        }
        if (!mainGameAppName.isEmpty() && mainGameAppName != appName) {
            continue; // skip DLC entries
        }
        const QString cleanDir = QDir::fromNativeSeparators(installLoc);
        const QString coverPath = findLocalInstallCover(cleanDir);
        addGameIfUnique(out, seenIds,
                        QStringLiteral("epic:") + appName,
                        displayName,
                        QStringLiteral("Epic"),
                        QStringLiteral("com.epicgames.launcher://apps/") + appName + QStringLiteral("?action=launch&silent=true"),
                        cleanDir,
                        coverPath);
    }
#else
    Q_UNUSED(out);
    Q_UNUSED(seenIds);
#endif
}

void scanGogGames(QVariantList& out, QSet<QString>& seenIds)
{
#ifdef Q_OS_WIN
    const QStringList regRoots = QStringList()
        << QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\GOG.com\\Games")
        << QStringLiteral("HKEY_LOCAL_MACHINE\\SOFTWARE\\GOG.com\\Games");

    for (const QString& root : regRoots) {
        QSettings reg(root, QSettings::NativeFormat);
        const QStringList groups = reg.childGroups();
        for (const QString& gameId : groups) {
            reg.beginGroup(gameId);
            const QString name = reg.value(QStringLiteral("gameName")).toString().trimmed();
            const QString exe = reg.value(QStringLiteral("exe")).toString().trimmed();
            const QString path = reg.value(QStringLiteral("path")).toString().trimmed();
            reg.endGroup();

            if (name.isEmpty() || exe.isEmpty()) {
                continue;
            }
            if (!QFileInfo::exists(exe)) {
                continue;
            }
            const QString cleanDir = QDir::fromNativeSeparators(path);
            const QString coverPath = findLocalInstallCover(cleanDir, gameId);
            addGameIfUnique(out, seenIds,
                            QStringLiteral("gog:") + gameId,
                            name,
                            QStringLiteral("GOG"),
                            QDir::fromNativeSeparators(exe),
                            cleanDir,
                            coverPath);
        }
    }
#else
    Q_UNUSED(out);
    Q_UNUSED(seenIds);
#endif
}

void addLauncher(QVariantList& out, const QString& id, const QString& name,
                 const QString& source, const QString& subtitle,
                 const QString& launchTarget, const QString& bgHex,
                 const QString& accentHex)
{
    QVariantMap item;
    item.insert(QStringLiteral("id"), id);
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("source"), source);
    item.insert(QStringLiteral("subtitle"), subtitle);
    item.insert(QStringLiteral("launchTarget"), launchTarget);
    item.insert(QStringLiteral("bgHex"), bgHex);
    item.insert(QStringLiteral("accentHex"), accentHex);
    out.append(item);
}

QVariantList scanInstalledLaunchers(const QStringList& steamRoots)
{
    QVariantList launchers;
    if (!steamRoots.isEmpty()) {
        addLauncher(launchers,
                    QStringLiteral("launcher:steam-bp"),
                    QStringLiteral("Steam Big Picture"),
                    QStringLiteral("Steam"),
                    QStringLiteral("Modo comando em ecrã inteiro"),
                    QStringLiteral("steam://open/bigpicture"),
                    QStringLiteral("#172A40"),
                    QStringLiteral("#66C0F4"));
        addLauncher(launchers,
                    QStringLiteral("launcher:steam"),
                    QStringLiteral("Steam"),
                    QStringLiteral("Steam"),
                    QStringLiteral("Biblioteca Steam Desktop"),
                    QStringLiteral("steam://open/main"),
                    QStringLiteral("#1B2838"),
                    QStringLiteral("#66C0F4"));
    }

#ifdef Q_OS_WIN
    if (QDir(QStringLiteral("C:/Program Files (x86)/Epic Games/Launcher")).exists() ||
        QDir(QStringLiteral("C:/Program Files/Epic Games/Launcher")).exists() ||
        QDir(QStringLiteral("C:/ProgramData/Epic/EpicGamesLauncher")).exists()) {
        addLauncher(launchers,
                    QStringLiteral("launcher:epic"),
                    QStringLiteral("Epic Games"),
                    QStringLiteral("Epic"),
                    QStringLiteral("Loja e biblioteca Epic Games"),
                    QStringLiteral("com.epicgames.launcher://"),
                    QStringLiteral("#1E1E24"),
                    QStringLiteral("#35D6E8"));
    }

    const QString gogExe = QStringLiteral("C:/Program Files (x86)/GOG Galaxy/GalaxyClient.exe");
    if (QFileInfo::exists(gogExe)) {
        addLauncher(launchers,
                    QStringLiteral("launcher:gog"),
                    QStringLiteral("GOG Galaxy"),
                    QStringLiteral("GOG"),
                    QStringLiteral("Biblioteca GOG sem DRM"),
                    gogExe,
                    QStringLiteral("#2A1842"),
                    QStringLiteral("#C084FC"));
    }
#endif
    return launchers;
}

class ScanGamesTask : public QRunnable
{
public:
    explicit ScanGamesTask(QPointer<LocalGameLibrary> owner)
        : m_owner(owner) {}

    void run() override
    {
        QVariantList results;
        QSet<QString> seenIds;

        const QStringList steamRoots = findSteamRoots();
        scanSteamGames(steamRoots, results, seenIds);
        scanEpicGames(results, seenIds);
        scanGogGames(results, seenIds);
        const QVariantList launchers = scanInstalledLaunchers(steamRoots);

        std::sort(results.begin(), results.end(), [](const QVariant& a, const QVariant& b) {
            return QString::compare(
                a.toMap().value(QStringLiteral("name")).toString(),
                b.toMap().value(QStringLiteral("name")).toString(),
                Qt::CaseInsensitive) < 0;
        });

        QPointer<LocalGameLibrary> owner = m_owner;
        if (!owner.isNull()) {
            QMetaObject::invokeMethod(owner.data(), [owner, results, launchers]() {
                if (!owner.isNull()) {
                    owner->applyScanResults(results, launchers);
                }
            }, Qt::QueuedConnection);
        }
    }

private:
    QPointer<LocalGameLibrary> m_owner;
};

} // namespace

LocalGameLibrary::LocalGameLibrary(QObject* parent)
    : QObject(parent)
    , m_statusText(tr("Clique em «Reescanear» para detetar jogos (Steam, Epic, GOG)."))
{
}

void LocalGameLibrary::scanGames()
{
    if (m_scanning) {
        return;
    }
    m_scanning = true;
    emit scanningChanged();
    m_statusText = tr("A procurar jogos e capas instaladas (Steam, Epic, GOG)…");
    emit statusTextChanged();

    QThreadPool::globalInstance()->start(new ScanGamesTask(this));
}

void LocalGameLibrary::applyScanResults(const QVariantList& games, const QVariantList& launchers)
{
    m_games = games;
    m_launchers = launchers;
    m_scanning = false;
    if (games.isEmpty() && launchers.isEmpty()) {
        m_statusText = tr("Nenhum jogo ou loja local encontrado em Steam, Epic ou GOG neste PC.");
    } else {
        m_statusText = tr("%1 jogo(s) e %2 loja(s) encontrados neste PC.")
                           .arg(games.size())
                           .arg(launchers.size());
    }
    emit gamesChanged();
    emit scanningChanged();
    emit statusTextChanged();
}

bool LocalGameLibrary::launchGame(const QString& launchTarget, const QString& gameName)
{
    const QString trimmed = launchTarget.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }

    if (trimmed.startsWith(QLatin1String("steam://"), Qt::CaseInsensitive) ||
        trimmed.startsWith(QLatin1String("com.epicgames.launcher://"), Qt::CaseInsensitive)) {
        const bool ok = QDesktopServices::openUrl(QUrl(trimmed));
        if (ok) {
            m_statusText = tr("A abrir «%1»…").arg(gameName);
            emit statusTextChanged();
        }
        return ok;
    }

    QFileInfo info(trimmed);
    if (info.exists() && info.isFile()) {
        const bool ok = QProcess::startDetached(info.absoluteFilePath(),
                                                QStringList(),
                                                info.absolutePath());
        if (ok) {
            m_statusText = tr("A abrir «%1»…").arg(gameName);
            emit statusTextChanged();
        }
        return ok;
    }
    return false;
}
