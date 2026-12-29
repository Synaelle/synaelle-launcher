// SPDX-License-Identifier: MIT
// The launch options of one game, and the small text file they live in. The
// app writes it and soverlay reads it before each launch, so it is one
// "name = value" per line and needs no library to read.

#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

/** Bumped when an older soverlay would misread the file. */
constexpr int PROFILE_FORMAT = 1;

enum class LimitMethod { Early, Late };
enum class VSync { Default, Off, On, Adaptive, Mailbox };
enum class HudPosition { TopLeft, TopRight, BottomLeft, BottomRight };

/** What MangoHud shows, each on or off. */
struct HudItems {
    bool fps = true;
    bool onePercentLow = true;
    bool frameTime = true;
    bool gpuLoad = true;
    bool gpuTemperature = true;
    bool gpuPower = true;
    bool vram = true;
    bool cpuLoad = true;
    bool cpuTemperature = true;
    bool ram = true;

    bool operator==(const HudItems &) const = default;
};

struct Profile {
    /** Frames per second, 0 for no limit. */
    int fpsLimit = 0;
    LimitMethod limitMethod = LimitMethod::Late;
    VSync vsync = VSync::Default;
    /** From 2 to 16, 0 to leave it to the game. */
    int anisotropy = 0;
    /** Keeps the game on the fast cores of a processor that has slow ones too. */
    bool fastCores = false;

    bool overlay = false;
    HudItems hud;
    HudPosition hudPosition = HudPosition::TopLeft;
    /** In pixels. */
    int hudTextSize = 24;
    /** In percent. */
    int hudBackground = 60;

    bool gamePerformance = false;
    bool wayland = false;
    bool hdr = false;
    bool dlssUpgrade = false;
    bool localShaderCache = false;
    bool keepShaderCache = false;
    bool discordBridge = false;
    /** Each as NAME=value. */
    std::vector<std::string> variables;
    /** Added after the game's own, as typed. */
    std::string arguments;

    /** Lines a newer version wrote, kept so saving here does not lose them. */
    std::vector<std::pair<std::string, std::string>> unknown;

    bool operator==(const Profile &) const = default;
};

struct ParsedProfile {
    Profile profile;
    /** False when a newer version wrote a format this one cannot read. */
    bool readable = true;
};

/** Reads a profile. A value that makes no sense keeps its default, so a typo
 * in one line never stops a game from starting. */
ParsedProfile parseProfile(std::string_view text);

std::string profileText(const Profile &profile);
