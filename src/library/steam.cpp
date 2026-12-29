// SPDX-License-Identifier: MIT
// The games Steam has installed, see steam.h.

#include "library/steam.h"

#include "library/vdf.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>
#include <QSet>

namespace {

struct Played {
    qint64 seconds = 0;
    qint64 last = 0;
};

VdfNode readVdf(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? parseVdf(file.readAll()) : VdfNode();
}

// several people can have signed in on one computer: the longest time counts
QHash<QString, Played> playedGames(const QString &steam) {
    QHash<QString, Played> games;
    const QDir users(steam + QStringLiteral("/userdata"));
    for (const QString &user : users.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const VdfNode config = readVdf(users.filePath(user + "/config/localconfig.vdf"));
        const VdfNode apps = config["UserLocalConfigStore"]["Software"]["Valve"]["Steam"]["apps"];
        for (auto app = apps.inside.begin(); app != apps.inside.end(); ++app) {
            Played &played = games[app.key()];
            // Steam counts minutes
            played.seconds = qMax(played.seconds, app.value()["Playtime"].text.toLongLong() * 60);
            played.last = qMax(played.last, app.value()["LastPlayed"].text.toLongLong());
        }
    }
    return games;
}

// Steam names the small square icon after its checksum, beside larger pictures
QString iconOf(const QString &steam, const QString &id) {
    // the desktop icon comes in several sizes, up to 256 pixels
    const QDir themes(steam + QStringLiteral("/../icons/hicolor"));
    const QString name = QStringLiteral("/apps/steam_icon_%1.png").arg(id);
    for (const char *size : {"256x256", "128x128", "96x96", "64x64", "48x48"}) {
        const QString path = themes.filePath(QLatin1String(size) + name);
        if (QFile::exists(path))
            return QFileInfo(path).canonicalFilePath();
    }

    static const QRegularExpression CHECKSUM(QStringLiteral("^[0-9a-f]{40}\\.(jpg|png)$"));
    const QDir pictures(steam + QStringLiteral("/appcache/librarycache/") + id);
    const QStringList icons = pictures.entryList(QDir::Files).filter(CHECKSUM);
    return icons.isEmpty() ? QString() : pictures.filePath(icons.first());
}

QString coverOf(const QString &steam, const QString &id) {
    // newer ones sit one folder deeper, named after their checksum
    QDirIterator pictures(steam + QStringLiteral("/appcache/librarycache/") + id,
                          {"library_600x900.jpg", "library_capsule.jpg"}, QDir::Files,
                          QDirIterator::Subdirectories);
    return pictures.hasNext() ? pictures.next() : QString();
}

bool isTool(const QString &id, const QString &folder) {
    // shared files, the voices of Proton and its two anti-cheat parts have no
    // manifest to tell them by
    static const QSet<QString> KNOWN = {"228980", "3086180", "1161040", "1826330"};
    return KNOWN.contains(id) || QFile::exists(folder + QStringLiteral("/toolmanifest.vdf"));
}

} // namespace

QList<Game> steamGames(const QString &steam) {
    QStringList libraries = {QFileInfo(steam).canonicalFilePath()};
    const VdfNode folders =
        readVdf(steam + QStringLiteral("/steamapps/libraryfolders.vdf"))["libraryfolders"];
    for (const VdfNode &folder : folders.inside) {
        const QString path = QFileInfo(folder["path"].text).canonicalFilePath();
        if (!path.isEmpty() && !libraries.contains(path))
            libraries << path;
    }

    const QHash<QString, Played> played = playedGames(steam);
    QList<Game> games;
    QSet<QString> seen;
    for (const QString &library : libraries) {
        const QDir apps(library + QStringLiteral("/steamapps"));
        for (const QString &name : apps.entryList({"appmanifest_*.acf"}, QDir::Files)) {
            const VdfNode app = readVdf(apps.filePath(name))["AppState"];
            Game game;
            game.source = Source::Steam;
            game.id = app["appid"].text;
            game.title = app["name"].text;
            game.path = apps.filePath("common/" + app["installdir"].text);
            if (game.id.isEmpty() || seen.contains(game.id) || isTool(game.id, game.path))
                continue;
            seen << game.id;
            game.icon = iconOf(steam, game.id);
            game.cover = coverOf(steam, game.id);
            const Played time = played.value(game.id);
            game.playedSeconds = time.seconds;
            // Steam writes the first day of 1970 for a game never started
            if (time.last > 86400)
                game.lastPlayed = QDateTime::fromSecsSinceEpoch(time.last);
            games << game;
        }
    }
    return games;
}
