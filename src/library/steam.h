// SPDX-License-Identifier: MIT
// The games Steam has installed. Only read, never written.

#pragma once

#include "library/game.h"

#include <QList>

/** The installed games of a Steam folder and of its other libraries,
 * without Proton, runtimes and other tools. */
QList<Game> steamGames(const QString &steam);
