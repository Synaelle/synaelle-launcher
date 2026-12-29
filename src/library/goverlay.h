// SPDX-License-Identifier: MIT
// The options GOverlay has for a game, to start from them here.

#pragma once

#include "library/import.h"

#include <QHash>
#include <QString>

#include <optional>

/** Reads one of its bgmod.conf files, and the MangoHud.conf beside it. */
std::optional<Imported> goverlayProfile(const QString &configPath);

/** Its games with options of their own that are switched on, each Steam
 * number with the path of its bgmod.conf. */
QHash<QString, QString> goverlaySteamGames(const QString &goverlay);
