// SPDX-License-Identifier: MIT
// Starting a Windows game of the Faugus list through umu, the way Faugus
// does, so a game keeps its prefix, its Proton and its fixes in both.

#pragma once

#include "library/faugus.h"

#include <QList>
#include <QPair>

struct UmuLaunch {
    /** Empty when the game cannot be started, with the reason in `problem`. */
    QStringList command;
    QList<QPair<QString, QString>> variables;
    QString folder;
    /** A sentence for the person, ending with a code. */
    QString problem;
};

/** The id umu gets for a game, which names its fixes. */
QString umuId(const QString &gameId);

/** The folder of a Proton version by its name in Faugus, empty when it is
 * not installed. `compatibilityFolders` are those Steam looks in. */
QString protonFolder(const QString &runner, const QStringList &compatibilityFolders);

/** The Proton of a game that has none chosen. The one set for all games, but
 * DW-Proton for gacha games, whose anti-cheat only it is made for. They are
 * known by their title and by where they are. */
QString usualRunner(const QString &title, const QString &path, const FaugusDefaults &defaults);

/** The Proton of a game: the chosen one, else its usual one. */
QString runnerOf(const Game &game, const FaugusDefaults &defaults);

/** How Proton enters a prefix. It waits for the prefix to be free by default,
 * which would hold a game back for as long as its open launcher runs. So it
 * joins when the same Proton is at work there already. */
QString protonVerb(const QString &prefix, const QString &proton);

UmuLaunch umuLaunch(const Game &game, const FaugusDefaults &defaults,
                    const QStringList &compatibilityFolders);
