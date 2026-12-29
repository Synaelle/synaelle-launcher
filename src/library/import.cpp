// SPDX-License-Identifier: MIT
// Options from Faugus, see import.h.

#include "library/import.h"

#include "profile/text.h"

#include <QHash>

QStringList applyLaunchWords(Profile &profile, const QStringList &words) {
    static const QHash<QString, bool Profile::*> SWITCHES = {
        {"PROTON_ENABLE_WAYLAND", &Profile::wayland},
        {"PROTON_USE_WAYLAND", &Profile::wayland},
        {"PROTON_ENABLE_HDR", &Profile::hdr},
        {"PROTON_DLSS_UPGRADE", &Profile::dlssUpgrade},
        {"PROTON_LOCAL_SHADER_CACHE", &Profile::localShaderCache},
        {"__GL_SHADER_DISK_CACHE_SKIP_CLEANUP", &Profile::keepShaderCache},
        {"PROTON_DISCORD_BRIDGE", &Profile::discordBridge},
        {"MANGOHUD", &Profile::overlay},
    };
    QStringList others;
    for (const QString &word : words) {
        const QString name = word.section('=', 0, 0);
        const QString value = word.section('=', 1);
        if (word == QLatin1String("game-performance")) {
            profile.gamePerformance = true;
        } else if (word == QLatin1String("mangohud")) {
            profile.overlay = true;
        } else if (!isVariable(word.toStdString())) {
            others << word;
        } else if (const auto found = SWITCHES.constFind(name);
                   found != SWITCHES.constEnd() && (value == "1" || value == "0")) {
            profile.*found.value() = value == "1";
        } else if (name != QLatin1String("MANGOHUD_CONFIGFILE")) {
            // soverlay writes MangoHud's settings itself
            profile.variables.push_back(word.toStdString());
        }
    }
    return others;
}

Imported importedOptions(const QJsonObject &entry, const QStringList &variables,
                         const Profile &goverlay) {
    Imported imported;
    Profile &profile = imported.profile;
    if (!entry["goverlay"].toString().isEmpty())
        profile = goverlay;
    applyLaunchWords(profile, variables);
    const auto words = [&](const char *field) {
        QStringList list;
        for (const std::string &word :
             shellWords(entry[QLatin1String(field)].toString().toStdString()))
            list << QString::fromStdString(word);
        return list;
    };
    if (entry["mangohud"].toBool())
        profile.overlay = true;
    if (entry["wayland"].toBool())
        profile.wayland = true;
    if (entry["wow64"].toBool())
        profile.variables.push_back("PROTON_USE_WOW64=1");
    if (entry["sdl_enabled"].toBool())
        profile.variables.push_back("PROTON_PREFER_SDL=1");

    for (const QString &word : applyLaunchWords(profile, words("launch_arguments"))) {
        // soverlay itself is not an option of the game
        if (word != QLatin1String("soverlay") && word != QLatin1String("run") &&
            word != entry["gameid"].toString())
            imported.notes << QStringLiteral("launch argument left out, %1").arg(word);
    }
    std::string arguments;
    for (const QString &word : words("game_arguments")) {
        // GOverlay's wrapper pasted in the wrong field, handed to the game and ignored
        if (word.endsWith(QLatin1String("/bgmod"))) {
            imported.notes << QStringLiteral("GOverlay link left out of the game arguments");
            continue;
        }
        arguments += (arguments.empty() ? "" : " ") + shellQuoted(word.toStdString());
    }
    if (!arguments.empty())
        profile.arguments = arguments;
    return imported;
}
