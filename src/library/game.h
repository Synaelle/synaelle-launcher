// A game in the list, from Faugus or from Steam.

#pragma once

#include <QDateTime>
#include <QString>
#include <QStringList>

enum class Source { Faugus, Steam };

struct Game {
    Source source = Source::Faugus;
    /** The `gameid` of Faugus, or Steam's number for the game. */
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
    /** Installed through a store by Faugus, which has to start it itself. */
    bool fromStore = false;

    /** The name of its options file, the same one soverlay looks for. */
    QString profileKey() const {
        if (source == Source::Steam)
            return QStringLiteral("steam-") + id;
        // names that mean something else to soverlay. No id has a colon
        const bool reserved = id == QLatin1String("global") ||
                              id.startsWith(QLatin1String("steam-")) ||
                              id.startsWith(QLatin1String("heroic-"));
        return reserved ? QStringLiteral("own:") + id : id;
    }
};
