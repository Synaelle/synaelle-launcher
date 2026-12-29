// SPDX-License-Identifier: MIT
// soverlay, the command put in front of a game in any launcher. It finds the
// game's options, applies them and becomes the game. Whatever goes wrong with
// the options, the game still starts.

#include "profile/files.h"
#include "profile/identity.h"
#include "profile/launch.h"
#include "profile/machine.h"
#include "profile/text.h"

#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sched.h>
#include <unistd.h>

namespace {

constexpr const char *USAGE = "soverlay COMMAND...            start a Steam or Heroic game\n"
                              "soverlay run GAME COMMAND...   start any other game\n"
                              "  --dry-run    first, prints what would start\n"
                              "  --version\n";

// what a shell answers for a program that is missing or cannot be run
constexpr int NOT_FOUND = 127;
constexpr int NOT_RUN = 126;

std::string variable(const std::string &name) {
    const char *value = std::getenv(name.c_str());
    return value ? value : "";
}

/** The profile a launch uses, and where it came from for the log. */
struct Chosen {
    Profile profile;
    std::string origin;
};

Chosen chooseProfile(const Folders &folders, const std::string &key) {
    for (const std::string &name : {key, GLOBAL_KEY}) {
        const auto found = loadProfile(folders, name);
        if (!found)
            continue;
        if (!found->readable)
            return {{}, name + ", written by a newer version and left out"};
        return {found->profile, name};
    }
    return {{}, "none"};
}

void print(const LaunchPlan &plan, const std::string &key, const std::string &origin) {
    std::cout << "game: " << (key.empty() ? "unknown" : key) << "\noptions: " << origin << "\n";
    for (const auto &[name, value] : plan.variables)
        std::cout << name << "=" << shellQuoted(value) << "\n";
    for (const std::string &note : plan.notes)
        std::cout << "skipped " << note << "\n";
    for (const std::string &word : plan.command)
        std::cout << shellQuoted(word) << " ";
    std::cout << "\n";
}

// the values of variables and arguments stay out: some launchers pass a sign-in there
std::string logText(const LaunchPlan &plan, const std::string &origin) {
    std::string text = "options: " + origin + "\nset:";
    for (const auto &[name, value] : plan.variables)
        text += " " + name;
    text += "\nstarted: " + plan.command.front() + "\n";
    for (const std::string &note : plan.notes)
        text += "skipped " + note + "\n";
    return text;
}

int start(LaunchPlan &plan) {
    for (const auto &[name, value] : plan.variables)
        setenv(name.c_str(), value.c_str(), 1);
    if (!plan.cores.empty()) {
        cpu_set_t cores;
        CPU_ZERO(&cores);
        for (const int core : plan.cores)
            CPU_SET(static_cast<size_t>(core), &cores);
        // not fatal: the game is only slower without it
        if (sched_setaffinity(0, sizeof(cores), &cores) != 0)
            std::cerr << "soverlay: fast cores not set: " << std::strerror(errno) << "\n";
    }
    std::vector<char *> words;
    for (std::string &word : plan.command)
        words.push_back(word.data());
    words.push_back(nullptr);
    execvp(words.front(), words.data());
    const int error = errno;
    std::cerr << "soverlay: cannot start " << plan.command.front() << ": " << std::strerror(error)
              << (error == ENOENT ? " (LAUNCH-NOT-FOUND)" : " (LAUNCH-FAILED)") << "\n";
    return error == ENOENT ? NOT_FOUND : NOT_RUN;
}

} // namespace

int main(int argc, char **argv) {
    std::vector<std::string> words(argv + 1, argv + argc);
    const bool dryRun = !words.empty() && words.front() == "--dry-run";
    if (dryRun)
        words.erase(words.begin());
    if (words.empty() || words.front() == "--help") {
        (words.empty() ? std::cerr : std::cout) << USAGE;
        return words.empty() ? 2 : 0;
    }
    if (words.front() == "--version") {
        std::cout << "soverlay " APP_VERSION "\n";
        return 0;
    }

    std::string key;
    if (words.front() == "run") {
        if (words.size() < 3 || !isProfileKey(words[1])) {
            std::cerr << USAGE;
            return 2;
        }
        key = words[1];
        words.erase(words.begin(), words.begin() + 2);
    } else {
        key = launchedGame(variable, words);
    }

    const Folders folders = Folders::ofUser();
    const Chosen chosen = chooseProfile(folders, key);
    const std::string path = variable("PATH");
    const Tools tools{
        .gamePerformance = programPath("game-performance", path),
        .mangohud = programPath("mangohud", path),
        .fastCores = fastCores(),
    };
    const std::string name = key.empty() ? "unknown" : key;
    const std::string hudFile = folders.hud + "/" + name + ".conf";
    LaunchPlan plan = planLaunch(chosen.profile, words, tools, hudFile);
    if (dryRun) {
        print(plan, key, chosen.origin);
        return 0;
    }
    if (!plan.hudSettings.empty() && !writeFile(hudFile, plan.hudSettings))
        plan.notes.push_back("MangoHud settings: " + hudFile + " cannot be written");
    // best effort: a full disk is no reason to keep a game from starting
    writeFile(folders.logs + "/" + name + ".log", logText(plan, chosen.origin));
    return start(plan);
}
