// SPDX-License-Identifier: MIT
// The lists of other programs must be read right and never damaged.

#include "library/collection.h"
#include "library/goverlay.h"
#include "library/import.h"
#include "library/launchers.h"
#include "library/playtime.h"
#include "library/releases.h"
#include "library/shortcut.h"
#include "library/steam.h"
#include "library/umu.h"
#include "library/vdf.h"
#include "profile/text.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QByteArray LIST = R"([
    {"gameid": "battlenet", "title": "World of Warcraft: Forever", "path": "~/wow/Launcher.exe",
     "prefix": "~/Faugus/battlenet", "runner": "Proton-GE Latest", "playtime": 140641,
     "last_played": "2026-12-29T06:59:08.438144", "lossless_flow": 100.0,
     "launch_arguments": "PROTON_DISCORD_BRIDGE=1\ngame-performance",
     "game_arguments": "/home/me/.local/share/goverlay/gameconfig/global/bgmod",
     "category": ["mmo"], "hidden": false, "epic_app": "", "a_newer_field": {"kept": true}},
    {"gameid": "quail", "title": "Quail", "path": "", "epic_app": "Quail"}
])";

// two slashes in a row would be a comment to moc, which then finds no class
const QByteArray RELEASES = R"([
            {"tag_name": "new-nightly", "prerelease": true, "assets": [
                {"name": "a-x86_64.tar.xz", "browser_download_url": "https:\/\/x/a.tar.xz"},
                {"name": "a-x86_64.sha512sum", "browser_download_url": "https:\/\/x/a.sum"}]},
            {"tag_name": "good", "assets": [
                {"name": "p-arm64.tar.xz", "size": 1, "browser_download_url": "https:\/\/x/arm"},
                {"name": "p-x86_64_v3.tar.xz", "size": 2, "browser_download_url": "https:\/\/x/v3"},
                {"name": "p-x86_64-llvm.tar.xz", "size": 3, "browser_download_url": "https:\/\/x/ll"},
                {"name": "p-x86_64.tar.xz", "size": 4, "browser_download_url": "https:\/\/x/p"},
                {"name": "p-x86_64.sha512sum", "browser_download_url": "https:\/\/x/sum"}]},
            {"tag_name": "no-sum", "assets": [
                {"name": "p-x86_64.tar.gz", "browser_download_url": "https:\/\/x/p"}]},
            {"tag_name": "not-safe", "assets": [
                {"name": "p-x86_64.tar.gz", "browser_download_url": "http:\/\/x/p"},
                {"name": "p-x86_64.sha512sum", "browser_download_url": "https:\/\/x/sum"}]}])";

/** One field of a message as Battle.net's list holds it. */
QByteArray field(int number, const QByteArray &bytes) {
    return QByteArray(1, char(number << 3 | 2)) + char(bytes.size()) + bytes;
}

QByteArray product(const QByteArray &id, const QByteArray &folder, const QByteArray &part) {
    const QByteArray settings = field(1, folder) + QByteArray("\x18\x05", 2) + field(13, part);
    return field(1, field(1, id) + field(2, id) + field(3, settings));
}

} // namespace

class LibraryTest : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> dir;

    QString write(const QString &name, const QByteArray &bytes) {
        const QString path = dir->filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            qFatal("could not write %s", qPrintable(path));
        return path;
    }

    static QByteArray bytesOf(const QString &path) {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
            qFatal("could not read %s", qPrintable(path));
        return file.readAll();
    }

private slots:
    void init() { dir = std::make_unique<QTemporaryDir>(); }

    void readsTheFaugusList() {
        const QList<Game> games = readFaugusList(write("games.json", LIST)).games();
        QCOMPARE(games.size(), 2);
        QCOMPARE(games[0].profileKey(), "battlenet");
        QCOMPARE(games[0].path, QDir::homePath() + "/wow/Launcher.exe");
        QCOMPARE(games[0].playedSeconds, 140641);
        QCOMPARE(games[0].lastPlayed.date(), QDate(2026, 12, 29));
        QCOMPARE(games[0].categories, QStringList{"mmo"});
        QVERIFY(!games[0].fromStore);
        QVERIFY(games[1].fromStore);
    }

    void refusesABrokenList() {
        QCOMPARE(readFaugusList(dir->filePath("none.json")).problem, ListProblem::NotFound);
        const QString path = write("games.json", "[{\"gameid\": ");
        const FaugusList list = readFaugusList(path);
        QCOMPARE(list.problem, ListProblem::Unreadable);
        QCOMPARE(addFaugusGame(list, {"New", "/x.exe", "/p", "Default"}).problem,
                 ListProblem::Unreadable);
        QCOMPARE(bytesOf(path), "[{\"gameid\": ");
    }

    void addsAGameAndKeepsTheRest() {
        const QString path = write("games.json", LIST);
        const FaugusList before = readFaugusList(path);
        const Added added = addFaugusGame(before, {"Quail!", "/q.exe", "/p", "Default"});
        QCOMPARE(added.problem, ListProblem::None);
        QCOMPARE(added.id, "quail-2");
        const FaugusList after = readFaugusList(path);
        QCOMPARE(after.entries.size(), 3);
        QCOMPARE(after.entries[0], before.entries[0]);
        QCOMPARE(after.entries[1], before.entries[1]);
        QCOMPARE(after.entries[2]["gameid"].toString(), "quail-2");
        QCOMPARE(bytesOf(path + ".before-synaelle"), LIST);
    }

    void neverWritesOverAnotherProgram() {
        const QString path = write("games.json", LIST);
        const FaugusList list = readFaugusList(path);
        write("games.json", "[]");
        QCOMPARE(addFaugusGame(list, {"New", "/x.exe", "/p", ""}).problem,
                 ListProblem::ChangedOnDisk);
        QCOMPARE(removeFaugusGame(list, "quail"), ListProblem::ChangedOnDisk);
        QCOMPARE(bytesOf(path), "[]");
    }

    void changesOneGameAndLeavesTheOthers() {
        const QString path = write("games.json", LIST);
        const FaugusList before = readFaugusList(path);
        QCOMPARE(changeFaugusGame(before, "quail", {{"runner", "GE"}}), ListProblem::None);
        const QDateTime ended = QDateTime::fromString("2026-12-30T10:00:00", Qt::ISODate);
        QCOMPARE(addPlayTime(path, "quail", 90, ended), ListProblem::None);
        QCOMPARE(addPlayTime(path, "quail", 30, ended), ListProblem::None);
        FaugusList after = readFaugusList(path);
        QCOMPARE(after.entries[0], before.entries[0]);
        QCOMPARE(after.entry("quail")["runner"].toString(), "GE");
        QCOMPARE(after.games()[1].playedSeconds, 120);
        QCOMPARE(after.games()[1].lastPlayed, ended);
        QCOMPARE(removeFaugusGame(after, "quail"), ListProblem::None);
        QCOMPARE(readFaugusList(path).entries.size(), 1);
    }

    void startsAListWhereThereIsNone() {
        const QString path = usualFaugusInstall(dir->filePath("new"), "/c").list;
        QCOMPARE(addFaugusGame(readFaugusList(path), {"First", "/f.exe", "/p", ""}).id, "first");
        QCOMPARE(readFaugusList(path).games().size(), 1);
    }

    void noticesFaugusRunning() {
        write("proc/10/cmdline", QByteArray("python3\0-m\0faugus.runner\0", 26));
        write("proc/self/cmdline", QByteArray("python3\0-m\0faugus.launcher\0", 28));
        QVERIFY(!faugusRunning(dir->filePath("proc")));
        write("proc/11/cmdline", QByteArray("python3\0-m\0faugus.launcher\0", 28));
        QVERIFY(faugusRunning(dir->filePath("proc")));
    }

    void prefersTheFork() {
        write("data/faugus-launcher/games.json", "[]");
        QCOMPARE(faugusInstalls(dir->filePath("data"), "/c").size(), 1);
        write("data/faugus-launcher-se/games.json", "[]");
        const auto installs = faugusInstalls(dir->filePath("data"), "/c");
        QCOMPARE(installs.first().config, "/c/faugus-launcher-se/config.json");
    }

    void takesOverFaugusOptions() {
        const FaugusList list = readFaugusList(write("games.json", LIST));
        Profile goverlay;
        goverlay.wayland = true;
        QJsonObject entry = list.entry("battlenet");
        const Imported options = importedOptions(entry, {"PROTON_LOCAL_SHADER_CACHE=1"}, goverlay);
        QVERIFY(options.profile.localShaderCache);
        // a game that never had it does not start with it all of a sudden
        QVERIFY(!options.profile.wayland);
        entry["goverlay"] = "global";
        QVERIFY(importedOptions(entry, {}, goverlay).profile.wayland);
        QVERIFY(options.profile.gamePerformance);
        QVERIFY(options.profile.discordBridge);
        QVERIFY(options.profile.arguments.empty());
        QCOMPARE(options.notes.size(), 1);
    }

    void keepsUnknownVariablesAsTyped() {
        Profile profile;
        const QStringList others = applyLaunchWords(
            profile, {"DXVK_ASYNC=1", "PROTON_ENABLE_WAYLAND=0", "gamemoderun", "MANGOHUD=1"});
        QCOMPARE(others, QStringList{"gamemoderun"});
        QVERIFY(profile.variables == std::vector<std::string>{"DXVK_ASYNC=1"});
        QVERIFY(profile.overlay);
    }

    void readsGoverlay() {
        const QString config = write("goverlay/gameconfig/Deep Rock/bgmod.conf",
                                     "[Config]\nGOVERLAY_MANGOHUD=1\nGOVERLAY_TWEAKS=1\n"
                                     "GOVERLAY_VKBASALT=1\n"
                                     "[Wrappers]\ngame-performance=1\nprime-run=0\n"
                                     "[Env]\nPROTON_DISCORD_BRIDGE=1\nMANGOHUD_CONFIGFILE=/x\n"
                                     "VKBASALT_CONFIG_FILE=/y\n");
        write("goverlay/gameconfig/Deep Rock/MangoHud.conf",
              "gpu_stats\nfps\nfont_size=20\nfps_limit=144,60\nram=0\n");
        write("goverlay/gameconfig/games.index",
              "# v1\nDeep Rock\tDeep Rock\tsteam\t2605790\t\t/a\t/a\t0\t1\n"
              "Celeste\tCeleste\tsteam\t504230\t\t/b\t/b\t0\t0\n");
        const auto games = goverlaySteamGames(dir->filePath("goverlay"));
        QCOMPARE(games.size(), 1);
        QCOMPARE(games["2605790"], config);
        const Imported imported = goverlayProfile(config).value();
        const Profile &profile = imported.profile;
        QCOMPARE(imported.notes, QStringList{"vkBasalt filters left out"});
        QVERIFY(profile.overlay && profile.gamePerformance && profile.discordBridge);
        QCOMPARE(profile.fpsLimit, 144);
        QCOMPARE(profile.hudTextSize, 20);
        QVERIFY(profile.hud.gpuLoad && profile.hud.fps && !profile.hud.ram);
        QVERIFY(profile.variables.empty());

        write("goverlay/gameconfig/Deep Rock/goverlay-profile.conf", "[Profile]\nENABLED=0\n");
        QVERIFY(goverlaySteamGames(dir->filePath("goverlay")).isEmpty());
    }

    void readsSteam() {
        const QString other = dir->filePath("other");
        write("steam/steamapps/libraryfolders.vdf",
              "\"libraryfolders\"\n{\n\"0\" { \"path\" \"" + dir->filePath("steam").toUtf8() +
                  "\" }\n\"1\" { \"path\" \"" + other.toUtf8() + "\" }\n}\n");
        write("steam/steamapps/appmanifest_1.acf",
              "\"AppState\" { \"appid\" \"1\" \"name\" \"Proton 11\" \"installdir\" \"P\" }");
        write("steam/steamapps/common/P/toolmanifest.vdf", "");
        write("other/steamapps/appmanifest_4150720.acf",
              "\"AppState\"\n{\n\"appid\" \"4150720\"\n\"name\" \"Say \\\"hi\\\"\"\n"
              "\"installdir\" \"Hi\"\n}\n");
        write("steam/userdata/7/config/localconfig.vdf",
              "\"UserLocalConfigStore\" { \"Software\" { \"Valve\" { \"Steam\" { \"apps\" { "
              "\"4150720\" { \"LastPlayed\" \"1797911173\" \"Playtime\" \"90\" } } } } } }");
        const QList<Game> games = steamGames(dir->filePath("steam"));
        QCOMPARE(games.size(), 1);
        QCOMPARE(games[0].title, "Say \"hi\"");
        QCOMPARE(games[0].profileKey(), "steam-4150720");
        QCOMPARE(games[0].playedSeconds, 5400);
        QVERIFY(games[0].lastPlayed.isValid());
    }

    void survivesBrokenVdf() {
        for (const char *text : {"", "{", "\"a", "\"a\" {", "\"a\" }", "} }", "\"a\" \"b"})
            parseVdf(text);
        QVERIFY(parseVdf(QByteArray("\"a\"{").repeated(100000)).inside.size() == 1);
    }

    /** A prefix with both launchers and their games, as they leave them. */
    void makeLaunchers() {
        const QString c = "p/drive_c/";
        write(c + "Program Files/HoYoPlay/launcher.exe", "");
        write(c + "Program Files/HoYoPlay/1.20.1.392/ico/hkrpg_global.ico", "");
        write(c + "Program Files/HoYoPlay/games/Star Rail Games/StarRail.exe", "game");
        write(c + "Program Files/HoYoPlay/games/Star Rail Games/Crash.exe", "");
        write(c + "Program Files/HoYoPlay/games/Star Rail Games/StarRail_Data/x", "");
        write("p/user.reg",
              "WINE REGISTRY Version 2\n\n[Software\\\\Cognosphere\\\\HYP\\\\1_0] 1796952909\n"
              "\"InstallPath\"=\"C:\\\\Program Files\\\\HoYoPlay\"\n\n"
              "[Software\\\\Cognosphere\\\\HYP\\\\1_0\\\\hkrpg_global] 1794734298\n"
              "\"GameInstallPath\"=\"C:\\\\Program Files\\\\HoYoPlay\\\\games\\\\Star Rail "
              "Games\"\n\n"
              "[Software\\\\Cognosphere\\\\HYP\\\\1_0\\\\nap_global] 1794734298\n"
              "\"GameInstallPath\"=\"C:\\\\Gone\"\n\n[Software\\\\Cognosphere\\\\Star Rail] 1\n"
              "\"InstallPath\"=\"C:\\\\nonsense\"\n");
        write(c + "Program Files (x86)/Battle.net/Battle.net.exe", "");
        write(c + "Program Files (x86)/Battle.net/Battle.net Launcher.exe", "");
        write("wow/_forever_/Wow.exe", QByteArray(500, 'x'));
        write("wow/_forever_/BlizzardError.exe", "x");
        QDir().mkpath(dir->filePath("p/dosdevices"));
        QFile::link("/", dir->filePath("p/dosdevices/z:"));
        write(c + "ProgramData/Battle.net/Agent/product.db",
              product("agent", "C:/x", "") +
                  product("wowf", ("Z:" + dir->filePath("wow")).toUtf8(), "_forever_"));
        write(c + "users/me/AppData/Roaming/Battle.net/Battle.net.config",
              R"({"Games": {"wowf": {"LastPlayed": "1795703467"}, "battle_net": {},
                  "fenris": {"LastPlayed": "1795000000"}}})");
    }

    void findsLaunchersAndTheirGames() {
        makeLaunchers();
        const QString prefix = dir->filePath("p");
        const QList<LauncherInstall> found = launchersIn(prefix);
        QCOMPARE(found.size(), 2);

        const LauncherInstall &hoyo = found[0];
        QCOMPARE(hoyo.name, "HoYoPlay");
        QCOMPARE(hoyo.games.size(), 2);
        QCOMPARE(hoyo.games[0].title, "Honkai: Star Rail");
        QVERIFY(hoyo.games[0].installed);
        QVERIFY(hoyo.games[0].program.endsWith("Star Rail Games/StarRail.exe"));
        QVERIFY(hoyo.games[0].icon.endsWith("1.20.1.392/ico/hkrpg_global.ico"));
        QCOMPARE(hoyo.games[1].title, "Zenless Zone Zero");
        QVERIFY(!hoyo.games[1].installed);

        const LauncherInstall &battle = found[1];
        QCOMPARE(battle.games.size(), 2);
        QCOMPARE(battle.games[0].title, "Diablo IV");
        QVERIFY(!battle.games[0].installed);
        const InsideGame &wow = battle.games[1];
        QCOMPARE(wow.title, "World of Warcraft: Forever");
        QVERIFY(wow.installed);
        QVERIFY(wow.program.endsWith("Battle.net/Battle.net.exe"));
        QCOMPARE(wow.arguments, QStringList{"--exec=launch_uid wowf"});
        QCOMPARE(wow.watch, ("z:" + dir->filePath("wow") + "/_forever_").toLower());
        QVERIFY(wow.icon.endsWith("_forever_/Wow.exe"));
        QVERIFY(wow.lastPlayed.isValid());

        // half a list is read as far as it goes
        for (int size = 0; size < 60; ++size) {
            write("p/drive_c/ProgramData/Battle.net/Agent/product.db",
                  product("wowf", "Z:/x", "_forever_").left(size));
            launchersIn(prefix);
        }
        QVERIFY(launchersIn(dir->filePath("nothing")).isEmpty());
    }

    void putsGamesInsideTheirLauncher() {
        makeLaunchers();
        const QByteArray prefix = dir->filePath("p").toUtf8();
        // the way to the game through a link, in a prefix of its own
        QFile::link(dir->filePath("p/drive_c/Program Files/HoYoPlay/games/Star Rail Games"),
                    dir->filePath("rail"));
        write("data/faugus-launcher/games.json",
              R"([{"gameid": "hoyo", "title": "Hoyo", "runner": "GE", "prefix": ")" + prefix +
                  R"(", "path": ")" + prefix + R"(/drive_c/Program Files/HoYoPlay/launcher.exe"},
                  {"gameid": "rail", "title": "My Rail", "playtime": 60, "prefix": "/own", "path": ")" +
                  dir->filePath("rail").toUtf8() + R"(/StarRail.exe"},
                  {"gameid": "wow", "title": "WoW", "launch_arguments": "game-performance",
                   "runner": "GE", "prefix": ")" +
                  prefix + R"(", "path": ")" + prefix +
                  R"(/drive_c/Program Files (x86)/Battle.net/Battle.net Launcher.exe"},
                  {"gameid": "other", "title": "Other", "prefix": "/o", "path": "/o.exe"}])");
        const Places places{dir->filePath("data"), dir->filePath("config"), dir->path()};
        QVERIFY(addPlayRecord(places.config, "wow:wowf", 100, QDateTime::currentDateTime()));
        QVERIFY(addPlayRecord(places.config, "wow:wowf", 20, QDateTime::currentDateTime()));
        const Collection all = readCollection(places);
        QCOMPARE(all.launchers.size(), 2);
        QHash<QString, Game> games;
        for (const Game &game : all.games)
            games[game.id] = game;
        QVERIFY(games["hoyo"].isLauncher() && games["wow"].isLauncher());
        QCOMPARE(games["wow"].title, "Battle.net");
        // the one with an entry keeps it, and is not there twice
        QCOMPARE(games["rail"].launcher, "hoyo");
        QCOMPARE(games["rail"].title, "My Rail");
        QCOMPARE(games["rail"].prefix, "/own");
        QVERIFY(!games.contains("hoyo:hkrpg_global"));
        QCOMPARE(games["other"].launcher, "");
        const Game wow = games["wow:wowf"];
        QCOMPARE(wow.launcher, "wow");
        QCOMPARE(wow.playedSeconds, 120);
        QCOMPARE(wow.prefix, dir->filePath("p"));
        QVERIFY(isProfileKey(wow.profileKey().toStdString()));

        const Folders folders{dir->filePath("profiles").toStdString(), {}, {}};
        adoptOptions(all, places, folders, true);
        QVERIFY(loadProfile(folders, "wow:wowf")->profile.gamePerformance);

        write("data/Steam/compatibilitytools.d/GE/proton", "");
        const UmuLaunch launch = umuLaunch(wow, {}, places.protonFolders());
        QCOMPARE(launch.problem, "");
        QCOMPARE(launch.command.last(), "--exec=launch_uid wowf");
        QVERIFY(umuLaunch(games["wow:fenris"], {}, places.protonFolders())
                    .problem.contains("PLAY-NOT-INSTALLED"));
    }

    void readsReleases() {
        const QList<ProtonRelease> releases = readReleases(RELEASES);
        QCOMPARE(releases.size(), 1);
        QCOMPARE(releases[0].version, "good");
        QCOMPARE(releases[0].archive, QUrl("https://x/p"));
        QCOMPARE(releases[0].bytes, 4);
        QVERIFY(readReleases("nonsense").isEmpty());
    }

    void putsAProtonInPlace_data() {
        QTest::addColumn<bool>("damaged");
        QTest::addColumn<bool>("holdsProton");
        QTest::addColumn<QString>("code");
        QTest::newRow("good") << false << true << "";
        QTest::newRow("damaged") << true << true << "PROTON-DAMAGED";
        QTest::newRow("something else") << false << false << "PROTON-UNKNOWN";
    }

    void putsAProtonInPlace() {
        QFETCH(bool, damaged);
        QFETCH(bool, holdsProton);
        QFETCH(QString, code);
        write(holdsProton ? "made/GE-11/proton" : "made/GE-11/readme", "new");
        QCOMPARE(QProcess::execute("tar", {"-czf", dir->filePath("p.tar.gz"), "-C",
                                           dir->filePath("made"), "GE-11"}),
                 0);
        QByteArray sum = QCryptographicHash::hash(bytesOf(dir->filePath("p.tar.gz")),
                                                  QCryptographicHash::Sha512);
        if (damaged)
            sum[0] = char(~sum[0]);
        write("p.sum", sum.toHex() + "  p.tar.gz\n");
        const ProtonRelease release{"GE-11", QUrl::fromLocalFile(dir->filePath("p.tar.gz")),
                                    QUrl::fromLocalFile(dir->filePath("p.sum")), 0};
        write("tools/Proton-GE Latest/proton", "old");

        QNetworkAccessManager network;
        for (const QString &latest : {QString("Proton-GE Latest"), QString()}) {
            ProtonDownload download(release, dir->filePath("tools"), &network);
            QSignalSpy finished(&download, &ProtonDownload::finished);
            download.start(latest);
            QVERIFY(finished.wait(5000));
            const QString problem = finished[0][0].toString();
            QVERIFY2(code.isEmpty() ? problem.isEmpty() : problem.contains(code),
                     qPrintable(problem));
        }
        const bool good = code.isEmpty();
        // the one that was there stays unless all went well
        QCOMPARE(bytesOf(dir->filePath("tools/Proton-GE Latest/proton")), good ? "new" : "old");
        QCOMPARE(QFile::exists(dir->filePath("tools/GE-11/proton")), good);
        QVERIFY(QDir(dir->filePath("tools"))
                    .entryList({".synaelle*"}, QDir::Dirs | QDir::Hidden)
                    .isEmpty());
        if (good)
            QVERIFY(bytesOf(dir->filePath("tools/Proton-GE Latest/compatibilitytool.vdf"))
                        .contains("\"Proton-GE Latest\""));
    }

    void seesAFolderInUse() {
        write("proc/7/cmdline", QByteArray("python3\0/t/GE/proton\0", 22));
        QVERIFY(folderInUse("/t/GE", dir->filePath("proc")));
        QVERIFY(!folderInUse("/t/G", dir->filePath("proc")));
    }

    void writesAShortcutThatSurvivesOddNames() {
        Game game;
        game.id = "a$b`c\"d\\e%f";
        game.title = "Two\nlines";
        const QString path = write("s.desktop", shortcutText(game, "/opt/my apps/run").toUtf8());
        QCOMPARE(QProcess::execute("desktop-file-validate", {path}), 0);
        const QByteArray text = bytesOf(path);
        QVERIFY(text.contains("Name=Two lines\n"));
        // read back in the two steps a desktop takes, the file first and then the command
        QByteArray command = text.mid(text.indexOf("Exec=") + 5);
        command = command.left(command.indexOf('\n')).replace("\\\\", "\\");
        const std::vector<std::string> words = shellWords(command.toStdString());
        QCOMPARE(words.size(), size_t(3));
        QCOMPARE(words[0], "/opt/my apps/run");
    }

    void givesGachaGamesTheirOwnProton() {
        FaugusDefaults defaults;
        defaults.runner = "Proton-CachyOS Latest";
        Game game;
        const auto runner = [&](const QString &title, const QString &path, const QString &chosen) {
            game.title = title;
            game.path = path;
            game.runner = chosen;
            return runnerOf(game, defaults);
        };
        QCOMPARE(runner("Genshin Impact", "/g/GenshinImpact.exe", "Default"), "DW-Proton Latest");
        QCOMPARE(runner("Mine", "/g/Wuthering Waves/launcher.exe", ""), "DW-Proton Latest");
        QCOMPARE(runner("GODDESS OF VICTORY: NIKKE", "/g/a.exe", ""), "DW-Proton Latest");
        QCOMPARE(runner("SEVENDAYS", "/g/Game.exe", "Default"), "Proton-CachyOS Latest");
        QCOMPARE(runner("World of Warcraft", "/g/Battle.net.exe", ""), "Proton-CachyOS Latest");
        // what the person chose stays
        QCOMPARE(runner("Genshin Impact", "/g/GenshinImpact.exe", "Proton-GE Latest"),
                 "Proton-GE Latest");
    }

    void startsAGameTheWayFaugusDoes() {
        const QString exe = write("game/Game.exe", "");
        write("tools/Proton-GE Latest/proton", "");
        Game game;
        game.id = "battlenet";
        game.path = exe;
        game.prefix = "/prefix";
        game.runner = "Default";
        const FaugusDefaults defaults{"Proton-GE Latest", {}, {}};
        const QStringList tools = {dir->filePath("tools")};
        const UmuLaunch launch = umuLaunch(game, defaults, tools);
        QCOMPARE(launch.problem, "");
        QCOMPARE(launch.command, (QStringList{"umu-run", exe}));
        const auto variables =
            QMap<QString, QString>({launch.variables[0], launch.variables[1], launch.variables[2]});
        // what Faugus's own code gave for this game
        QCOMPARE(variables["GAMEID"], "umu-faugus5dd8f7d6");
        QCOMPARE(variables["PROTONPATH"], dir->filePath("tools/Proton-GE Latest"));

        game.runner = "Gone";
        QVERIFY(umuLaunch(game, defaults, tools).problem.contains("PLAY-NO-PROTON"));
        game.path = "/none.exe";
        QVERIFY(umuLaunch(game, defaults, tools).problem.contains("PLAY-NOT-FOUND"));
    }
};

QTEST_GUILESS_MAIN(LibraryTest)
#include "library_test.moc"
