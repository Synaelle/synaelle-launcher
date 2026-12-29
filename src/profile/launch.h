// SPDX-License-Identifier: MIT
// What the options of a game become when it starts: environment variables,
// programs in front of the command, and settings for MangoHud.

#pragma once

#include "profile/profile.h"

#include <string>
#include <utility>
#include <vector>

/** What the computer offers, looked up once before planning. */
struct Tools {
    /** Empty when CachyOS's game-performance is not installed. */
    std::string gamePerformance;
    /** Empty when MangoHud is not installed. */
    std::string mangohud;
    /** Empty unless the processor has slow cores too. */
    std::vector<int> fastCores;
};

struct LaunchPlan {
    std::vector<std::pair<std::string, std::string>> variables;
    std::vector<std::string> command;
    /** The content of MangoHud's settings, empty when it is not used. */
    std::string hudSettings;
    /** The cores to stay on, empty for all. Only for games without Wine,
     * which is told through a variable. */
    std::vector<int> cores;
    /** What was asked for and could not be done, for the log. */
    std::vector<std::string> notes;
};

/** Whether the command starts a Windows game through Proton or Wine. */
bool usesWine(const std::vector<std::string> &command);

/** MangoHud's settings for a profile. */
std::string hudSettings(const Profile &profile);

/** `hudFile` is where the caller will write `hudSettings`. */
LaunchPlan planLaunch(const Profile &profile, const std::vector<std::string> &command,
                      const Tools &tools, const std::string &hudFile);
