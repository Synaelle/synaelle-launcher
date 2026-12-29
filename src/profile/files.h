// SPDX-License-Identifier: MIT
// Where profiles, logs and written MangoHud settings live, and reading and
// writing small files without leaving a half written one behind.

#pragma once

#include "profile/profile.h"

#include <optional>
#include <string>

/** The content of a file, nothing when it cannot be read. */
std::optional<std::string> readFile(const std::string &path);

/** Writes the file beside its place first, then moves it there. */
bool writeFile(const std::string &path, const std::string &content);

/** Whether `key` can name a profile file: one word that stays in its folder. */
bool isProfileKey(const std::string &key);

/** The key of the options that games without their own get. */
inline const std::string GLOBAL_KEY = "global";

struct Folders {
    std::string profiles;
    std::string hud;
    std::string logs;

    /** The folders of the person running this. */
    static Folders ofUser();

    std::string profile(const std::string &key) const { return profiles + "/" + key + ".conf"; }
};

/** Nothing when there is no such profile. */
std::optional<ParsedProfile> loadProfile(const Folders &folders, const std::string &key);

bool saveProfile(const Folders &folders, const std::string &key, const Profile &profile);
