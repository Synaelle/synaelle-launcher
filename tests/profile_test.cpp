// SPDX-License-Identifier: MIT
// A profile must come back as it was saved, and become the right launch.

#include "profile/files.h"
#include "profile/identity.h"
#include "profile/launch.h"
#include "profile/machine.h"
#include "profile/text.h"

#include <QDir>
#include <QTemporaryDir>
#include <QTest>

#include <map>

using Words = std::vector<std::string>;

namespace {

const Tools TOOLS{.gamePerformance = "/usr/bin/game-performance",
                  .mangohud = "/usr/bin/mangohud",
                  .fastCores = {0, 1, 2, 3}};

const Words PROTON = {"/steam/reaper",
                      "SteamLaunch",
                      "AppId=632360",
                      "--",
                      "/proton/proton",
                      "waitforexitandrun",
                      "/games/Risk of Rain 2.exe"};
const Words NATIVE = {"/games/celeste"};

std::string valueOf(const LaunchPlan &plan, const std::string &name) {
    std::string value;
    for (const auto &[each, text] : plan.variables) {
        if (each == name)
            value = text;
    }
    return value;
}

std::string gameWith(const std::map<std::string, std::string> &variables, const Words &command) {
    return launchedGame(
        [&](const std::string &name) {
            const auto found = variables.find(name);
            return found == variables.end() ? std::string() : found->second;
        },
        command);
}

} // namespace

class ProfileTest : public QObject {
    Q_OBJECT

private slots:
    void comesBackAsSaved() {
        Profile profile;
        profile.fpsLimit = 90;
        profile.limitMethod = LimitMethod::Early;
        profile.vsync = VSync::Mailbox;
        profile.anisotropy = 16;
        profile.fastCores = profile.overlay = profile.wayland = profile.keepShaderCache = true;
        profile.hud.ram = profile.hud.fps = false;
        profile.hudPosition = HudPosition::BottomRight;
        profile.hudTextSize = 30;
        profile.hudBackground = 0;
        profile.variables = {"WINEDLLOVERRIDES=winhttp=n,b", "EMPTY="};
        profile.arguments = "-dx11 --name \"two words\"";
        QVERIFY(parseProfile(profileText(profile)).profile == profile);
        QVERIFY(parseProfile(profileText({})).profile == Profile{});
    }

    void keepsWhatANewerVersionAdded() {
        const auto parsed = parseProfile("fpsLimit = 60\ngamescope = true\n");
        QCOMPARE(parsed.profile.fpsLimit, 60);
        QVERIFY(profileText(parsed.profile).find("gamescope = true") != std::string::npos);
        QVERIFY(!parseProfile("format = 2\nfpsLimit = 60\n").readable);
    }

    void survivesBrokenLines() {
        const auto parsed = parseProfile(
            "fpsLimit = lots\nvsync = maybe\nvariable = not a variable\n=\n = x\nhud\n");
        QCOMPARE(parsed.profile.fpsLimit, 0);
        QVERIFY(parsed.profile.vsync == VSync::Default);
        QVERIFY(parsed.profile.variables.empty());
    }

    void neverLetsAValueStartANewLine() {
        Profile profile;
        profile.arguments = "-a\noverlay = true";
        QVERIFY(!parseProfile(profileText(profile)).profile.overlay);
    }

    void leavesAGameAloneWithoutOptions() {
        const LaunchPlan plan = planLaunch({}, PROTON, TOOLS, "/hud.conf");
        QVERIFY(plan.command == PROTON);
        QVERIFY(plan.variables.empty());
        QVERIFY(plan.hudSettings.empty());
    }

    void putsProgramsInFrontAndArgumentsBehind() {
        Profile profile;
        profile.gamePerformance = true;
        profile.arguments = "-name 'two words'";
        const LaunchPlan plan = planLaunch(profile, NATIVE, TOOLS, "");
        QVERIFY(plan.command ==
                (Words{"/usr/bin/game-performance", "/games/celeste", "-name", "two words"}));
    }

    void limitsFramesWithTheOverlayHidden() {
        Profile profile;
        profile.fpsLimit = 90;
        const LaunchPlan plan = planLaunch(profile, PROTON, TOOLS, "/hud.conf");
        QCOMPARE(valueOf(plan, "MANGOHUD"), "1");
        QCOMPARE(valueOf(plan, "MANGOHUD_CONFIGFILE"), "/hud.conf");
        QVERIFY(plan.hudSettings.starts_with("fps_limit=90\n"));
        QVERIFY(plan.hudSettings.ends_with("no_display\n"));
        QVERIFY(plan.command == PROTON);
    }

    void wrapsLinuxGamesInMangoHud() {
        Profile profile;
        profile.overlay = true;
        QVERIFY(planLaunch(profile, NATIVE, TOOLS, "").command ==
                (Words{"/usr/bin/mangohud", "/games/celeste"}));
    }

    void tellsWineAboutFastCoresAndPinsLinuxGames() {
        Profile profile;
        profile.fastCores = true;
        const LaunchPlan wine = planLaunch(profile, PROTON, TOOLS, "");
        QCOMPARE(valueOf(wine, "WINE_CPU_TOPOLOGY"), "4:0,1,2,3");
        QVERIFY(wine.cores.empty());
        const LaunchPlan native = planLaunch(profile, NATIVE, TOOLS, "");
        QVERIFY(native.cores == TOOLS.fastCores);
        QVERIFY(native.variables.empty());
    }

    void skipsWhatIsNotInstalled() {
        Profile profile;
        profile.gamePerformance = profile.overlay = profile.fastCores = true;
        const LaunchPlan plan = planLaunch(profile, PROTON, {}, "/hud.conf");
        QVERIFY(plan.command == PROTON);
        QVERIFY(plan.variables.empty());
        QCOMPARE(plan.notes.size(), size_t(3));
    }

    void letsTypedVariablesWin() {
        Profile profile;
        profile.wayland = true;
        profile.variables = {"PROTON_ENABLE_WAYLAND=0"};
        QCOMPARE(valueOf(planLaunch(profile, PROTON, TOOLS, ""), "PROTON_ENABLE_WAYLAND"), "0");
    }

    void knowsTheGameBeingStarted() {
        QCOMPARE(gameWith({}, PROTON), "steam-632360");
        QCOMPARE(gameWith({{"SteamAppId", "4150720"}}, NATIVE), "steam-4150720");
        // a launcher opened from Steam passes on Steam's number for itself
        QCOMPARE(gameWith({{"HEROIC_APP_NAME", "Quail"}, {"SteamAppId", "5"}}, NATIVE),
                 "heroic-Quail");
        QCOMPARE(gameWith({{"SteamAppId", "0"}, {"SteamGameId", "11272036467456606208"}}, NATIVE),
                 "steam-2624475506");
        QCOMPARE(gameWith({{"SteamAppId", "0"}}, NATIVE), "");
        QCOMPARE(gameWith({{"HEROIC_APP_NAME", "../../x"}}, NATIVE), "");
    }

    void findsFastCoresOnlyWhenThereAreSlowOnes() {
        QTemporaryDir devices;
        const std::string root = devices.path().toStdString();
        QVERIFY(fastCores(root).empty());
        QVERIFY(writeFile(root + "/cpu_core/cpus", "0-3,6\n"));
        QVERIFY(fastCores(root).empty());
        QVERIFY(writeFile(root + "/cpu_atom/cpus", "4-5\n"));
        QVERIFY(fastCores(root) == (std::vector<int>{0, 1, 2, 3, 6}));
        QVERIFY(coreList("0-").empty());
        QVERIFY(coreList("0-999999999").empty());
    }

    void keepsProfilesInTheirFolder() {
        QVERIFY(isProfileKey("battlenet"));
        QVERIFY(isProfileKey("pokémon-エメラルド"));
        for (const char *key : {"", ".", "..", "../x", "a/b", "a b", "a\nb"})
            QVERIFY(!isProfileKey(key));
    }

    void readsWordsAsAShellDoes() {
        QVERIFY(shellWords(" a  'b c' \"d \\\" e\" f\\ g '' ") ==
                (Words{"a", "b c", "d \" e", "f g", ""}));
        for (const std::string word : {"plain", "two words", "it's", "", "$HOME", "a\"b"})
            QVERIFY(shellWords(shellQuoted(word)) == Words{word});
    }
};

QTEST_GUILESS_MAIN(ProfileTest)
#include "profile_test.moc"
