// SPDX-License-Identifier: MIT
// The launch options of one game as text, see profile.h.

#include "profile/profile.h"

#include "profile/text.h"

#include <algorithm>
#include <array>

namespace {

struct Flag {
    std::string_view name;
    bool Profile::*field;
};

constexpr std::array FLAGS{
    Flag{"fastCores", &Profile::fastCores},
    Flag{"overlay", &Profile::overlay},
    Flag{"gamePerformance", &Profile::gamePerformance},
    Flag{"wayland", &Profile::wayland},
    Flag{"hdr", &Profile::hdr},
    Flag{"dlssUpgrade", &Profile::dlssUpgrade},
    Flag{"localShaderCache", &Profile::localShaderCache},
    Flag{"keepShaderCache", &Profile::keepShaderCache},
    Flag{"discordBridge", &Profile::discordBridge},
};

struct Item {
    std::string_view name;
    bool HudItems::*field;
};

constexpr std::array ITEMS{
    Item{"fps", &HudItems::fps},
    Item{"onePercentLow", &HudItems::onePercentLow},
    Item{"frameTime", &HudItems::frameTime},
    Item{"gpuLoad", &HudItems::gpuLoad},
    Item{"gpuTemperature", &HudItems::gpuTemperature},
    Item{"gpuPower", &HudItems::gpuPower},
    Item{"vram", &HudItems::vram},
    Item{"cpuLoad", &HudItems::cpuLoad},
    Item{"cpuTemperature", &HudItems::cpuTemperature},
    Item{"ram", &HudItems::ram},
};

template <typename Value> using Names = std::pair<std::string_view, Value>;

constexpr std::array LIMIT_METHODS{
    Names<LimitMethod>{"early", LimitMethod::Early},
    Names<LimitMethod>{"late", LimitMethod::Late},
};

constexpr std::array VSYNCS{
    Names<VSync>{"default", VSync::Default}, Names<VSync>{"off", VSync::Off},
    Names<VSync>{"on", VSync::On},           Names<VSync>{"adaptive", VSync::Adaptive},
    Names<VSync>{"mailbox", VSync::Mailbox},
};

constexpr std::array POSITIONS{
    Names<HudPosition>{"topLeft", HudPosition::TopLeft},
    Names<HudPosition>{"topRight", HudPosition::TopRight},
    Names<HudPosition>{"bottomLeft", HudPosition::BottomLeft},
    Names<HudPosition>{"bottomRight", HudPosition::BottomRight},
};

template <typename List, typename Value>
void readName(const List &list, std::string_view text, Value &value) {
    for (const auto &[name, meaning] : list) {
        if (name == text)
            value = meaning;
    }
}

template <typename List, typename Value> std::string nameOf(const List &list, Value value) {
    const auto found =
        std::ranges::find_if(list, [&](const auto &entry) { return entry.second == value; });
    return std::string(found->first);
}

void readNumber(std::string_view text, int least, int most, int &value) {
    if (const auto number = wholeNumber(text); number && *number >= least && *number <= most)
        value = *number;
}

HudItems readItems(std::string_view text) {
    HudItems items;
    const std::vector<std::string> shown = split(text, ',');
    for (const Item &item : ITEMS)
        items.*item.field = std::ranges::find(shown, item.name) != shown.end();
    return items;
}

/** False when the name is not one this version knows. */
bool readLine(Profile &profile, const std::string &name, const std::string &value) {
    for (const Flag &flag : FLAGS) {
        if (flag.name == name) {
            profile.*flag.field = value == "true";
            return true;
        }
    }
    if (name == "fpsLimit")
        readNumber(value, 0, 9999, profile.fpsLimit);
    else if (name == "limitMethod")
        readName(LIMIT_METHODS, value, profile.limitMethod);
    else if (name == "vsync")
        readName(VSYNCS, value, profile.vsync);
    else if (name == "anisotropy")
        readNumber(value, 0, 16, profile.anisotropy);
    else if (name == "hud")
        profile.hud = readItems(value);
    else if (name == "hudPosition")
        readName(POSITIONS, value, profile.hudPosition);
    else if (name == "hudTextSize")
        readNumber(value, 8, 96, profile.hudTextSize);
    else if (name == "hudBackground")
        readNumber(value, 0, 100, profile.hudBackground);
    else if (name == "variable") {
        if (isVariable(value))
            profile.variables.push_back(value);
    } else if (name == "arguments")
        profile.arguments = value;
    else
        return false;
    return true;
}

// a line break would end the value early and turn the rest into a new line
std::string oneLine(std::string text) {
    std::ranges::replace_if(text, [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return trimmed(text);
}

} // namespace

ParsedProfile parseProfile(std::string_view text) {
    ParsedProfile parsed;
    for (const std::string &line : split(text, '\n')) {
        const size_t equals = line.find('=');
        if (line.front() == '#' || equals == std::string::npos)
            continue;
        const std::string name = trimmed(std::string_view(line).substr(0, equals));
        const std::string value = trimmed(std::string_view(line).substr(equals + 1));
        if (name == "format")
            parsed.readable = wholeNumber(value).value_or(PROFILE_FORMAT) <= PROFILE_FORMAT;
        else if (!readLine(parsed.profile, name, value))
            parsed.profile.unknown.emplace_back(name, value);
    }
    if (!parsed.readable)
        parsed.profile = {};
    return parsed;
}

std::string profileText(const Profile &profile) {
    std::string text;
    const auto add = [&](std::string_view name, const std::string &value) {
        text.append(name).append(" = ").append(oneLine(value)).append("\n");
    };
    add("format", std::to_string(PROFILE_FORMAT));
    add("fpsLimit", std::to_string(profile.fpsLimit));
    add("limitMethod", nameOf(LIMIT_METHODS, profile.limitMethod));
    add("vsync", nameOf(VSYNCS, profile.vsync));
    add("anisotropy", std::to_string(profile.anisotropy));
    for (const Flag &flag : FLAGS)
        add(flag.name, profile.*flag.field ? "true" : "false");
    std::string shown;
    for (const Item &item : ITEMS) {
        if (profile.hud.*item.field)
            shown.append(shown.empty() ? "" : ",").append(item.name);
    }
    add("hud", shown);
    add("hudPosition", nameOf(POSITIONS, profile.hudPosition));
    add("hudTextSize", std::to_string(profile.hudTextSize));
    add("hudBackground", std::to_string(profile.hudBackground));
    for (const std::string &variable : profile.variables)
        add("variable", variable);
    if (!profile.arguments.empty())
        add("arguments", profile.arguments);
    for (const auto &[name, value] : profile.unknown)
        add(name, value);
    return text;
}
