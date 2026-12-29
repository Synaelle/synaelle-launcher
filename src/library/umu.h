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

UmuLaunch umuLaunch(const Game &game, const FaugusDefaults &defaults,
                    const QStringList &compatibilityFolders);
