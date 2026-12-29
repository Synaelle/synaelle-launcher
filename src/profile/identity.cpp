// SPDX-License-Identifier: MIT
// Which game is being started, see identity.h.

#include "profile/identity.h"

#include "profile/files.h"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <cstdint>

namespace {

bool isAppId(std::string_view text) {
    return !text.empty() && text != "0" &&
           std::ranges::all_of(text, [](unsigned char c) { return std::isdigit(c) != 0; });
}

} // namespace

std::string steamKey(const std::string &appId) {
    return "steam-" + appId;
}

std::string launchedGame(const Environment &environment, const std::vector<std::string> &command) {
    // Steam's own launch wrapper has it as an argument, which no launcher
    // started from Steam can have inherited by accident
    for (const std::string &argument : command) {
        static constexpr std::string_view APP_ID = "AppId=";
        if (argument.starts_with(APP_ID) &&
            isAppId(std::string_view(argument).substr(APP_ID.size())))
            return steamKey(argument.substr(APP_ID.size()));
    }
    if (const std::string heroic = environment("HEROIC_APP_NAME"); !heroic.empty()) {
        const std::string key = "heroic-" + heroic;
        return isProfileKey(key) ? key : std::string();
    }
    for (const char *name : {"SteamAppId", "STEAM_COMPAT_APP_ID"}) {
        if (const std::string id = environment(name); isAppId(id))
            return steamKey(id);
    }
    // a game added to Steam by hand has its number in the upper half of a longer one
    const std::string longId = environment("SteamGameId");
    uint64_t number = 0;
    const char *end = longId.data() + longId.size();
    const auto [stop, error] = std::from_chars(longId.data(), end, number);
    if (error == std::errc() && stop == end && (number & 0xFFFFFFFF) == 0x02000000)
        return steamKey(std::to_string(number >> 32));
    return {};
}
