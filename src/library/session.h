// SPDX-License-Identifier: MIT
// A game being played. A small process of its own stays with the game, so
// closing the launcher neither stops the game nor loses its play time.

#pragma once

#include "library/umu.h"

#include <QSet>
#include <QString>

/** Where running games are noted, emptied by the system at sign-out. */
QString sessionFolder();

/** The profile keys of the games started here that still run. */
QSet<QString> runningGames(const QString &folder);

/** Asks a game to stop, and ends it when it has not after a few seconds. */
void stopGame(const QString &folder, const QString &key);

/** Whether a program still runs. One that has ended can stay listed until
 * somebody asks how it went. */
bool stillRuns(qint64 pid);

/** Every Wine program of this person, whoever started it. */
QSet<qint64> winePrograms();

struct Played {
    /** The game's own exit code. */
    int code = 0;
    qint64 seconds = 0;
    /** False when the game already ran and was not started again. */
    bool started = true;
};

/** Starts a game through soverlay and waits until it has ended. */
Played playGame(const QString &folder, const Game &game, const UmuLaunch &launch,
                const QString &soverlay);
