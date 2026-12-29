// SPDX-License-Identifier: MIT
// An entry in the application menu that starts a game.

#pragma once

#include "library/game.h"

/** The content of the .desktop file. `program` is the path of the launcher. */
QString shortcutText(const Game &game, const QString &program);
