// SPDX-License-Identifier: MIT
// A game in the list, from Faugus, from Steam or from inside a launcher.

#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

enum class Source { Faugus, Steam, Inside };

struct Game {
    Source source = Source::Faugus;
    /** The `gameid` of Faugus, Steam's number for the game, or for one inside
     * a launcher the id of the launcher, a colon and the launcher's name for it. */
    QString id;
    QString title;
    /** The program for a Faugus game, the install folder for a Steam one. */
    QString path;
    QString icon;
    /** A tall picture, empty when there is none. */
    QString cover;
    QStringList categories;
    qint64 playedSeconds = 0;
    /** Invalid when it was never played. */
    QDateTime lastPlayed;

    /** The Wine prefix and the Proton version, for Faugus games only. */
    QString prefix;
    QString runner;
    bool hidden = false;
    /** The `gameid` of the launcher it belongs to, empty when it stands alone.
     * The launcher itself has its own. */
    QString launcher;
    /** False for one its launcher only remembers. */
    bool installed = true;
    /** Given to `path`. */
    QStringList arguments;
    /** Part of the command of the running game when `path` only starts it,
     * in small letters and with plain slashes. */
    QString watch;
    /** Installed through a store by Faugus, which has to start it itself. */
    bool fromStore = false;

    bool isLauncher() const { return !launcher.isEmpty() && launcher == id; }

    /** The name of its options file, the same one soverlay looks for. */
    QString profileKey() const {
        if (source == Source::Steam)
            return QStringLiteral("steam-") + id;
        // names that mean something else to soverlay. No id of Faugus has a colon
        const bool reserved = id == QLatin1String("global") ||
                              id.startsWith(QLatin1String("steam-")) ||
                              id.startsWith(QLatin1String("heroic-"));
        return reserved ? QStringLiteral("own:") + id : id;
    }
};
