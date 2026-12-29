// SPDX-License-Identifier: MIT
// The real soverlay program, starting a script in place of a game.

#include "profile/files.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

class SoverlayTest : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> home;
    QString game;

    struct Result {
        int code;
        QString out;
        QString err;
    };

    Result run(const QStringList &words, const QMap<QString, QString> &extra = {}) {
        QProcess process;
        QProcessEnvironment environment;
        environment.insert("HOME", home->path());
        environment.insert("PATH", home->filePath("bin") + ":/usr/bin");
        for (auto each = extra.begin(); each != extra.end(); ++each)
            environment.insert(each.key(), each.value());
        process.setProcessEnvironment(environment);
        process.start(SOVERLAY, words);
        if (!process.waitForFinished(10000))
            qFatal("soverlay did not finish");
        return {process.exitCode(), process.readAllStandardOutput(),
                process.readAllStandardError()};
    }

    void program(const QString &path, const QByteArray &script) {
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(script) != script.size())
            qFatal("could not write %s", qPrintable(path));
        file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

    void save(const std::string &key, const Profile &profile) {
        const Folders folders{
            (home->path() + "/.config/synaelle-launcher/profiles").toStdString(), {}, {}};
        QVERIFY(saveProfile(folders, key, profile));
    }

private slots:
    void init() {
        home = std::make_unique<QTemporaryDir>();
        game = home->filePath("My Game/game");
        program(game, "#!/bin/sh\necho \"wayland=$PROTON_ENABLE_WAYLAND limit=$MANGOHUD\"\n"
                      "for word; do echo \"[$word]\"; done\nexit 7\n");
        program(home->filePath("bin/game-performance"), "#!/bin/sh\necho faster\nexec \"$@\"\n");
    }

    void becomesTheGame() {
        const Result result = run({game, "one word", ""});
        QCOMPARE(result.code, 7);
        QCOMPARE(result.out, "wayland= limit=\n[one word]\n[]\n");
        QCOMPARE(result.err, "");
    }

    void givesEachSteamGameItsOwnOptions() {
        Profile first;
        first.wayland = true;
        save("steam-4150720", first);
        Profile second;
        second.gamePerformance = true;
        second.arguments = "-dx11";
        save("steam-632360", second);
        // the very same words, only Steam's number differs
        QCOMPARE(run({game}, {{"SteamAppId", "4150720"}}).out, "wayland=1 limit=\n");
        QCOMPARE(run({game}, {{"SteamAppId", "632360"}}).out, "faster\nwayland= limit=\n[-dx11]\n");
    }

    void fallsBackToTheGlobalProfile() {
        Profile global;
        global.wayland = true;
        save(GLOBAL_KEY, global);
        QCOMPARE(run({game}).out, "wayland=1 limit=\n");
        QCOMPARE(run({"run", "new-game", game}).out, "wayland=1 limit=\n");
        save("new-game", {});
        QCOMPARE(run({"run", "new-game", game}).out, "wayland= limit=\n");
    }

    void startsTheGameEvenWithBrokenOptions() {
        const std::string path =
            home->filePath(".config/synaelle-launcher/profiles/global.conf").toStdString();
        QVERIFY(writeFile(path, "format = 99\nwayland = true\n"));
        QCOMPARE(run({game}).out, "wayland= limit=\n");
        QVERIFY(writeFile(path, std::string("\0\xFF\n===\n", 7)));
        QCOMPARE(run({game}).code, 7);
        // nowhere to write the log or the settings of MangoHud
        QCOMPARE(run({game}, {{"XDG_STATE_HOME", "/proc"}, {"XDG_CACHE_HOME", "/proc"}}).code, 7);
    }

    void saysWhatIsMissing() {
        const Result result = run({"/no/such/game"});
        QCOMPARE(result.code, 127);
        QVERIFY(result.err.contains("LAUNCH-NOT-FOUND"));
        QCOMPARE(run({}).code, 2);
        QCOMPARE(run({"run", "../x", game}).code, 2);
    }

    void keepsSignInsOutOfTheLog() {
        Profile profile;
        profile.variables = {"TOKEN=secret-one"};
        save("shop", profile);
        run({"run", "shop", game, "-password=secret-two"});
        const auto log = readFile(
            home->filePath(".local/state/synaelle-launcher/launches/shop.log").toStdString());
        QVERIFY(log.has_value());
        QVERIFY(log->find("TOKEN") != std::string::npos);
        QVERIFY(log->find("secret") == std::string::npos);
    }

    void showsWithoutStarting() {
        const Result result = run({"--dry-run", "run", "x", game});
        QCOMPARE(result.code, 0);
        QVERIFY(result.out.contains("game: x"));
        QVERIFY(!result.out.contains("wayland="));
    }
};

QTEST_GUILESS_MAIN(SoverlayTest)
#include "soverlay_test.moc"
