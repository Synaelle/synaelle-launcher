// SPDX-License-Identifier: MIT
// Turning the options a game already has in Faugus into a profile.

#pragma once

#include "library/faugus.h"
#include "profile/profile.h"

#include <QStringList>

/** Switches on what a list of words from a launch line asks for. Variables
 * with no switch of their own are kept as typed. Gives back the words that
 * are neither, such as other programs put in front of the game. */
QStringList applyLaunchWords(Profile &profile, const QStringList &words);

struct Imported {
    Profile profile;
    /** What was left out and why, for the person to read. */
    QStringList notes;
};

/** The options a Faugus entry has now, so a game starts as it did before.
 * `variables` are those Faugus sets for every game, and `goverlay` is the
 * profile it gets when the entry asks for GOverlay. */
Imported importedOptions(const QJsonObject &entry, const QStringList &variables,
                         const Profile &goverlay);
