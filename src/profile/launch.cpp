// SPDX-License-Identifier: MIT
// What options become at launch, see launch.h.

#include "profile/launch.h"

#include "profile/text.h"

#include <algorithm>

namespace {

bool needsMangoHud(const Profile &profile) {
    return profile.overlay || profile.fpsLimit > 0 || profile.vsync != VSync::Default ||
           profile.anisotropy > 0;
}

// the form Wine reads: how many cores, then each of them
std::string topology(const std::vector<int> &cores) {
    std::string text = std::to_string(cores.size());
    char separator = ':';
    for (const int core : cores) {
        text += separator + std::to_string(core);
        separator = ',';
    }
    return text;
}

std::string_view positionName(HudPosition position) {
    switch (position) {
    case HudPosition::TopLeft:
        return "top-left";
    case HudPosition::TopRight:
        return "top-right";
    case HudPosition::BottomLeft:
        return "bottom-left";
    case HudPosition::BottomRight:
        return "bottom-right";
    }
    return "top-left";
}

} // namespace

bool usesWine(const std::vector<std::string> &command) {
    return std::ranges::any_of(command, [](const std::string &word) {
        const std::string name = word.substr(word.rfind('/') + 1);
        return name == "proton" || name == "umu-run" || name == "wine" || name == "wine64";
    });
}

std::string hudSettings(const Profile &profile) {
    std::string text;
    const auto add = [&](const std::string &line) { text += line + "\n"; };
    if (profile.fpsLimit > 0) {
        add("fps_limit=" + std::to_string(profile.fpsLimit));
        add(profile.limitMethod == LimitMethod::Early ? "fps_limit_method=early"
                                                      : "fps_limit_method=late");
    }
    // MangoHud counts them differently for Vulkan and OpenGL
    switch (profile.vsync) {
    case VSync::Default:
        break;
    case VSync::Adaptive:
        // OpenGL has no such setting
        add("vsync=0");
        break;
    case VSync::Off:
        add("vsync=1\ngl_vsync=0");
        break;
    case VSync::Mailbox:
        add("vsync=2\ngl_vsync=0");
        break;
    case VSync::On:
        add("vsync=3\ngl_vsync=1");
        break;
    }
    if (profile.anisotropy > 0)
        add("af=" + std::to_string(profile.anisotropy));
    if (!profile.overlay) {
        add("no_display");
        return text;
    }

    const HudItems &hud = profile.hud;
    const bool gpu = hud.gpuLoad || hud.gpuTemperature || hud.gpuPower;
    const bool cpu = hud.cpuLoad || hud.cpuTemperature;
    const auto toggle = [&](const std::string &name, bool on) { add(name + (on ? "=1" : "=0")); };
    add("legacy_layout=0");
    // these are on unless told otherwise. MangoHud draws them in this order
    toggle("gpu_stats", gpu);
    if (hud.gpuTemperature)
        add("gpu_temp");
    if (hud.gpuPower)
        add("gpu_power");
    toggle("cpu_stats", cpu);
    if (hud.cpuTemperature)
        add("cpu_temp");
    if (hud.vram)
        add("vram");
    if (hud.ram)
        add("ram");
    toggle("fps", hud.fps);
    toggle("frametime", hud.frameTime);
    toggle("frame_timing", hud.frameTime);
    if (hud.onePercentLow)
        add("fps_metrics=0.01");
    add("position=" + std::string(positionName(profile.hudPosition)));
    add("font_size=" + std::to_string(profile.hudTextSize));
    const int background = profile.hudBackground;
    add("background_alpha=" + std::to_string(background / 100) + "." +
        std::to_string(background % 100 / 10) + std::to_string(background % 10));
    return text;
}

LaunchPlan planLaunch(const Profile &profile, const std::vector<std::string> &command,
                      const Tools &tools, const std::string &hudFile) {
    LaunchPlan plan;
    const bool wine = usesWine(command);
    const auto set = [&](const char *name, const std::string &value) {
        plan.variables.emplace_back(name, value);
    };

    if (profile.wayland)
        set("PROTON_ENABLE_WAYLAND", "1");
    if (profile.hdr)
        set("PROTON_ENABLE_HDR", "1");
    if (profile.dlssUpgrade)
        set("PROTON_DLSS_UPGRADE", "1");
    if (profile.localShaderCache)
        set("PROTON_LOCAL_SHADER_CACHE", "1");
    if (profile.keepShaderCache)
        set("__GL_SHADER_DISK_CACHE_SKIP_CLEANUP", "1");
    if (profile.discordBridge)
        set("PROTON_DISCORD_BRIDGE", "1");
    if (profile.fastCores) {
        if (tools.fastCores.empty())
            plan.notes.push_back("fast cores: this processor has one kind of core");
        else if (wine)
            set("WINE_CPU_TOPOLOGY", topology(tools.fastCores));
        else
            plan.cores = tools.fastCores;
    }

    if (profile.gamePerformance) {
        if (tools.gamePerformance.empty())
            plan.notes.push_back("game-performance: not installed");
        else
            plan.command.push_back(tools.gamePerformance);
    }
    if (needsMangoHud(profile)) {
        if (tools.mangohud.empty()) {
            plan.notes.push_back("MangoHud: not installed");
        } else {
            plan.hudSettings = hudSettings(profile);
            set("MANGOHUD", "1");
            set("MANGOHUD_CONFIGFILE", hudFile);
            // the variable reaches Vulkan, which Proton draws with. A Linux
            // game may use OpenGL, and only MangoHud's own wrapper covers that
            if (!wine)
                plan.command.push_back(tools.mangohud);
        }
    }
    // last, so what the person typed wins over the switches
    for (const std::string &variable : profile.variables) {
        const size_t equals = variable.find('=');
        set(variable.substr(0, equals).c_str(), variable.substr(equals + 1));
    }

    plan.command.insert(plan.command.end(), command.begin(), command.end());
    const std::vector<std::string> arguments = shellWords(profile.arguments);
    plan.command.insert(plan.command.end(), arguments.begin(), arguments.end());
    return plan;
}
