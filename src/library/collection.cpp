// Every game with its first options, see collection.h.

#include "library/collection.h"

#include "library/goverlay.h"
#include "library/import.h"
#include "library/steam.h"
#include "profile/machine.h"

#include <QDir>
#include <QStandardPaths>

Places Places::ofUser() {
    return {QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation),
            QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
            QDir::homePath()};
}

QStringList Places::protonFolders() const {
    return {steam() + QStringLiteral("/compatibilitytools.d"),
            QStringLiteral("/usr/share/steam/compatibilitytools.d")};
}

Collection readCollection(const Places &places) {
    Collection collection;
    const QList<FaugusInstall> installs = faugusInstalls(places.data, places.config);
    collection.install =
        installs.isEmpty() ? usualFaugusInstall(places.data, places.config) : installs.first();
    collection.list = readFaugusList(collection.install.list);
    collection.defaults = readFaugusDefaults(collection.install.config);
    collection.games = collection.list.games();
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
    for (const Game &game : collection.games) {
        adopt(game.profileKey(), [&] {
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
