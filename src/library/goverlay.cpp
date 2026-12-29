// SPDX-License-Identifier: MIT
// The options of GOverlay, see goverlay.h.

#include "library/goverlay.h"

#include "profile/files.h"
#include "profile/text.h"

#include <QDir>
#include <QFileInfo>

namespace {

/** Every line of a file with sections, as the section, the name and the value. */
template <typename Each> void readSections(const std::string &text, Each each) {
    std::string section;
    for (const std::string &line : split(text, '\n')) {
        if (line.front() == '[' && line.back() == ']') {
            section = line.substr(1, line.size() - 2);
            continue;
        }
        const size_t equals = line.find('=');
        if (equals != std::string::npos)
            each(section, trimmed(line.substr(0, equals)), trimmed(line.substr(equals + 1)));
    }
}

void readHud(const std::string &text, Profile &profile) {
    HudItems hud{false, false, false, false, false, false, false, false, false, false};
    for (const std::string &line : split(text, '\n')) {
        const std::string name = trimmed(line.substr(0, line.find('=')));
        const std::string value =
            line.find('=') == std::string::npos ? "" : trimmed(line.substr(line.find('=') + 1));
        if (value == "0")
            continue;
        if (name == "fps")
            hud.fps = true;
        else if (name == "frame_timing" || name == "frametime")
            hud.frameTime = true;
        else if (name == "gpu_stats")
            hud.gpuLoad = true;
        else if (name == "gpu_temp")
            hud.gpuTemperature = true;
        else if (name == "gpu_power")
            hud.gpuPower = true;
        else if (name == "cpu_stats")
            hud.cpuLoad = true;
        else if (name == "cpu_temp")
            hud.cpuTemperature = true;
        else if (name == "vram")
            hud.vram = true;
        else if (name == "ram")
            hud.ram = true;
        else if (name == "fps_metrics")
            hud.onePercentLow = value.find("0.01") != std::string::npos;
        else if (name == "font_size")
            profile.hudTextSize = wholeNumber(value).value_or(profile.hudTextSize);
        else if (name == "fps_limit_method" && value == "early")
            profile.limitMethod = LimitMethod::Early;
        else if (name == "fps_limit")
            // it can hold several to switch between, the first is the one in use
            profile.fpsLimit = wholeNumber(value.substr(0, value.find(','))).value_or(0);
    }
    profile.hud = hud;
}

} // namespace

std::optional<Imported> goverlayProfile(const QString &configPath) {
    const auto config = readFile(configPath.toStdString());
    if (!config)
        return std::nullopt;
    Imported imported;
    Profile &profile = imported.profile;
    QStringList words;
    bool tweaks = true;
    readSections(*config, [&](const std::string &section, const std::string &name,
                              const std::string &value) {
        if (section == "Config" && name == "GOVERLAY_MANGOHUD")
            profile.overlay = value == "1";
        else if (section == "Config" && name == "GOVERLAY_TWEAKS")
            tweaks = value == "1";
        else if (section == "Config" && name == "GOVERLAY_VKBASALT" && value == "1")
            imported.notes << QStringLiteral("vkBasalt filters left out");
        else if (name == "VKBASALT_CONFIG_FILE" || name == "VKSUMI_CONFIG_FILE")
            // settings of filters that are not switched on here
            return;
        else if (section == "Wrappers" && value == "1")
            words << QString::fromStdString(name);
        else if (section == "Env")
            // older versions kept the wrapper here, with no name before the sign
            words << QString::fromStdString(name.empty() ? value : name + "=" + value);
    });
    if (tweaks)
        applyLaunchWords(profile, words);
    // GOverlay leaves MangoHud's file there when it is off, and the game never reads it
    if (profile.overlay) {
        const QString hud = QFileInfo(configPath).dir().filePath("MangoHud.conf");
        if (const auto text = readFile(hud.toStdString()))
            readHud(*text, profile);
    }
    return imported;
}

QHash<QString, QString> goverlaySteamGames(const QString &goverlay) {
    QHash<QString, QString> games;
    const QDir configs(goverlay + QStringLiteral("/gameconfig"));
    const auto index = readFile(configs.filePath("games.index").toStdString());
    for (const std::string &line : split(index.value_or(""), '\n')) {
        // folder, title, launcher, number and more, with a tab between each
        const QStringList fields = QString::fromStdString(line).split('\t');
        if (fields.size() < 4 || fields[2] != QLatin1String("steam") || fields[3].isEmpty())
            continue;
        const QString folder = configs.filePath(fields[0]);
        const QString config = folder + QStringLiteral("/bgmod.conf");
        if (!QFileInfo::exists(config))
            continue;
        bool on = true;
        if (const auto state = readFile((folder + "/goverlay-profile.conf").toStdString())) {
            readSections(*state, [&](const std::string &, const std::string &name,
                                     const std::string &value) {
                if (name == "ENABLED")
                    on = value == "1";
            });
        }
        if (on)
            games.insert(fields[3], config);
    }
    return games;
}
