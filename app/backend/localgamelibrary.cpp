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

void addGameIfUnique(QVariantList& out, QSet<QString>& seenIds,
                     const QString& id, const QString& name,
                     const QString& source, const QString& launchTarget,
                     const QString& installDir)
{
    if (id.isEmpty() || name.isEmpty() || launchTarget.isEmpty() || seenIds.contains(id)) {
        return;
    }
    seenIds.insert(id);
    QVariantMap item;
    item.insert(QStringLiteral("id"), id);
    item.insert(QStringLiteral("name"), name);
    item.insert(QStringLiteral("source"), source);
    item.insert(QStringLiteral("launchTarget"), launchTarget);
    item.insert(QStringLiteral("installDir"), installDir);
    out.append(item);
}

void scanSteamGames(QVariantList& out, QSet<QString>& seenIds)
{
    QStringList steamRoots;
#ifdef Q_OS_WIN
    QSettings reg(QStringLiteral("HKEY_CURRENT_USER\\Software\\Valve\\Steam"), QSettings::NativeFormat);
    const QString regPath = reg.value(QStringLiteral("SteamPath")).toString();
    if (!regPath.isEmpty()) {
        steamRoots.append(QDir::fromNativeSeparators(regPath));
    }
    steamRoots.append(QStringLiteral("C:/Program Files (x86)/Steam"));
    steamRoots.append(QStringLiteral("C:/Program Files/Steam"));
#else
    steamRoots.append(QDir::homePath() + QStringLiteral("/.local/share/Steam"));
    steamRoots.append(QDir::homePath() + QStringLiteral("/.steam/steam"));
    steamRoots.append(QDir::homePath() + QStringLiteral("/Library/Application Support/Steam"));
#endif

    QSet<QString> libraryDirs;
    const QRegularExpression pathRe(QStringLiteral("\"path\"\\s+\"([^\"]+)\""));

    for (const QString& root : steamRoots) {
        const QString normalized = QDir::cleanPath(root);
        if (!QDir(normalized).exists()) {
            continue;
        }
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
            addGameIfUnique(out, seenIds,
                            QStringLiteral("steam:") + appId,
                            name,
                            QStringLiteral("Steam"),
                            QStringLiteral("steam://rungameid/") + appId,
                            fullDir);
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
        addGameIfUnique(out, seenIds,
                        QStringLiteral("epic:") + appName,
                        displayName,
                        QStringLiteral("Epic"),
                        QStringLiteral("com.epicgames.launcher://apps/") + appName + QStringLiteral("?action=launch&silent=true"),
                        QDir::fromNativeSeparators(installLoc));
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
            addGameIfUnique(out, seenIds,
                            QStringLiteral("gog:") + gameId,
                            name,
                            QStringLiteral("GOG"),
                            QDir::fromNativeSeparators(exe),
                            QDir::fromNativeSeparators(path));
        }
    }
#else
    Q_UNUSED(out);
    Q_UNUSED(seenIds);
#endif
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

        scanSteamGames(results, seenIds);
        scanEpicGames(results, seenIds);
        scanGogGames(results, seenIds);

        std::sort(results.begin(), results.end(), [](const QVariant& a, const QVariant& b) {
            return QString::compare(
                a.toMap().value(QStringLiteral("name")).toString(),
                b.toMap().value(QStringLiteral("name")).toString(),
                Qt::CaseInsensitive) < 0;
        });

        QPointer<LocalGameLibrary> owner = m_owner;
        if (!owner.isNull()) {
            QMetaObject::invokeMethod(owner.data(), [owner, results]() {
                if (!owner.isNull()) {
                    owner->applyScanResults(results);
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
    m_statusText = tr("A procurar jogos instalados (Steam, Epic, GOG)…");
    emit statusTextChanged();

    QThreadPool::globalInstance()->start(new ScanGamesTask(this));
}

void LocalGameLibrary::applyScanResults(const QVariantList& results)
{
    m_games = results;
    m_scanning = false;
    if (results.isEmpty()) {
        m_statusText = tr("Nenhum jogo local encontrado em Steam, Epic ou GOG neste PC.");
    } else {
        m_statusText = tr("%1 jogo(s) encontrado(s) neste PC.").arg(results.size());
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
