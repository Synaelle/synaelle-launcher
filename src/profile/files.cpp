// SPDX-License-Identifier: MIT
// Profiles and other small files, see files.h.

#include "profile/files.h"

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <pwd.h>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

std::optional<std::string> readFile(const std::string &path) {
    std::ifstream file(path, std::ios::binary);
    if (!file)
        return std::nullopt;
    std::ostringstream content;
    content << file.rdbuf();
    if (file.bad())
        return std::nullopt;
    return content.str();
}

bool writeFile(const std::string &path, const std::string &content) {
    std::error_code error;
    fs::create_directories(fs::path(path).parent_path(), error);
    if (error)
        return false;
    // one of its own per process: two games can start at the same moment
    const std::string beside = path + "." + std::to_string(getpid()) + ".tmp";
    std::ofstream file(beside, std::ios::binary | std::ios::trunc);
    file << content;
    file.close();
    if (file)
        fs::rename(beside, path, error);
    if (file && !error)
        return true;
    std::error_code ignored;
    fs::remove(beside, ignored);
    return false;
}

bool isProfileKey(const std::string &key) {
    // Faugus keeps the letters of every language in its ids, so only what
    // would leave the folder or break a line is refused
    return !key.empty() && key.size() <= 200 && key.front() != '.' &&
           std::ranges::none_of(key,
                                [](unsigned char c) { return c <= ' ' || c == '/' || c == 0x7F; });
}

Folders Folders::ofUser() {
    const auto variable = [](const char *name) {
        const char *value = std::getenv(name);
        return std::string(value ? value : "");
    };
    std::string home = variable("HOME");
    if (home.empty()) {
        if (const passwd *user = getpwuid(getuid()))
            home = user->pw_dir;
    }
    const auto folder = [&](const char *name, const char *usual) {
        const std::string chosen = variable(name);
        // the standard asks to ignore relative ones
        return (chosen.starts_with('/') ? chosen : home + usual) + "/synaelle-launcher";
    };
    return {
        .profiles = folder("XDG_CONFIG_HOME", "/.config") + "/profiles",
        .hud = folder("XDG_CACHE_HOME", "/.cache") + "/mangohud",
        .logs = folder("XDG_STATE_HOME", "/.local/state") + "/launches",
    };
}

std::optional<ParsedProfile> loadProfile(const Folders &folders, const std::string &key) {
    if (!isProfileKey(key))
        return std::nullopt;
    const auto text = readFile(folders.profile(key));
    if (!text)
        return std::nullopt;
    return parseProfile(*text);
}

bool saveProfile(const Folders &folders, const std::string &key, const Profile &profile) {
    return isProfileKey(key) && writeFile(folders.profile(key), profileText(profile));
}
