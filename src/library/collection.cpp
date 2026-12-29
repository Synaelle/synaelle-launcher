// SPDX-License-Identifier: MIT
// Every game with its first options, see collection.h.

#include "library/collection.h"

#include "library/goverlay.h"
#include "library/import.h"
#include "library/playtime.h"
#include "library/steam.h"
#include "profile/machine.h"

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

#include <algorithm>
#include <utility>

Places Places::ofUser() {
    return {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
            QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
            QDir::homePath()};
}

QStringList Places::protonFolders() const {
    return {steam() + QStringLiteral("/compatibilitytools.d"),
            QStringLiteral("/usr/share/steam/compatibilitytools.d")};
}

namespace {

/** Turns the entries of launchers into launchers, and puts their games inside.
 * A game that has an entry already keeps it, with its options and its time. */
void fillLaunchers(Collection &collection, const Places &places) {
    QStringList prefixes;
    for (const Game &game : collection.games) {
        if (!game.prefix.isEmpty() && !prefixes.contains(game.prefix))
            prefixes << game.prefix;
    }
    // links lead to the same file by another way
    const auto same = [](const QString &a, const QString &b) {
        const QString file = QFileInfo(a).canonicalFilePath();
        return !file.isEmpty() && file == QFileInfo(b).canonicalFilePath();
    };
    for (const QString &prefix : prefixes) {
        for (const LauncherInstall &install : launchersIn(prefix)) {
            const auto entry = std::ranges::find_if(collection.games, [&](const Game &game) {
                return same(game.path, install.program);
            });
            if (entry == collection.games.end())
                continue;
            entry->launcher = entry->id;
            // the entry can carry the name of the one game it was made for
            const QString title = std::exchange(entry->title, install.name);
            const QString icon = std::exchange(entry->icon, install.program);
            const Game launcher = *entry;
            collection.launchers << Launcher{launcher.id, install.kind, install.name};

            for (const InsideGame &inside : install.games) {
                const auto own = std::ranges::find_if(collection.games, [&](const Game &game) {
                    return !game.isLauncher() && inside.arguments.isEmpty() &&
                           same(game.path, inside.program);
                });
                if (own != collection.games.end()) {
                    own->launcher = launcher.id;
                    continue;
                }
                Game game = launcher;
                game.source = Source::Inside;
                game.id = launcher.id + ':' + inside.id;
                game.title = inside.title;
                game.path = inside.program;
                game.arguments = inside.arguments;
                game.watch = inside.watch;
                game.installed = inside.installed;
                game.icon = game.title == title && !game.installed ? icon : inside.icon;
                game.cover.clear();
                const PlayRecord record = playRecord(places.config, game.id);
                game.playedSeconds = record.seconds;
                game.lastPlayed = record.last.isValid() ? record.last : inside.lastPlayed;
                collection.games << game;
            }
        }
    }
}

} // namespace

Collection readCollection(const Places &places) {
    Collection collection;
    const QList<FaugusInstall> installs = faugusInstalls(places.data, places.config);
    collection.install =
        installs.isEmpty() ? usualFaugusInstall(places.data, places.config) : installs.first();
    collection.list = readFaugusList(collection.install.list);
    collection.defaults = readFaugusDefaults(collection.install.config);
    collection.games = collection.list.games();
    fillLaunchers(collection, places);
    collection.steam = steamGames(places.steam());
    return collection;
}

QList<Adopted> adoptOptions(const Collection &collection, const Places &places,
                            const Folders &folders, bool write) {
    QList<Adopted> all;
    const auto adopt = [&](const QString &key, const auto &options) {
        const std::string name = key.toStdString();
        if (const auto own = loadProfile(folders, name)) {
            all << Adopted{key, true, true, own->profile, {}};
            return own->profile;
        }
        const Imported imported = options();
        const bool written = !write || saveProfile(folders, name, imported.profile);
        all << Adopted{key, false, written, imported.profile, imported.notes};
        return imported.profile;
    };

    const Profile global = adopt(QString::fromStdString(GLOBAL_KEY), [&] {
        const auto theirs = goverlayProfile(places.goverlay() + "/gameconfig/global/bgmod.conf");
        if (theirs)
            return *theirs;
        Imported usual;
        usual.profile.gamePerformance =
            !programPath("game-performance", qgetenv("PATH").toStdString()).empty();
        return usual;
    });
    QHash<QString, Profile> adopted;
    for (const Game &game : collection.games) {
        adopted[game.id] = adopt(game.profileKey(), [&] {
            // one inside a launcher starts with what its launcher has
            if (game.source == Source::Inside)
                return Imported{adopted.value(game.launcher), {}};
            return importedOptions(collection.list.entry(game.id), collection.defaults.variables,
                                   global);
        });
    }
    const auto configs = goverlaySteamGames(places.goverlay());
    for (const Game &game : collection.steam) {
        adopt(game.profileKey(), [&] {
            const auto theirs = goverlayProfile(configs.value(game.id));
            return theirs ? *theirs : Imported{global, {}};
        });
    }
    return all;
}
