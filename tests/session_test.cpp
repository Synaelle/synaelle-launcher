// The real launcher playing a script in place of umu: a game must be found
// while it runs, stop with all it started, and have its time counted.

#include "library/faugus.h"
#include "library/session.h"

#include <QDir>
#include <QFile>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

class SessionTest : public QObject {
    Q_OBJECT

    QTemporaryDir home;
    QString list;
    QString sessions;

    void write(const QString &name, const QByteArray &bytes, bool program = false) {
        const QString path = home.filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            qFatal("could not write %s", qPrintable(path));
        if (program)
            file.setPermissions(file.permissions() | QFile::ExeOwner);
    }

    void start(QProcess &process, const QStringList &words) {
        QProcessEnvironment environment;
        environment.insert("HOME", home.path());
        environment.insert("XDG_RUNTIME_DIR", home.filePath("run"));
        environment.insert("PATH", home.filePath("bin") + ":/usr/bin");
        process.setProcessEnvironment(environment);
        process.start(LAUNCHER, words);
    }

    bool alive(const QString &pidFile) {
        QFile file(home.filePath(pidFile));
        return file.open(QIODevice::ReadOnly) &&
               QFile::exists("/proc/" + QString::fromLatin1(file.readAll().trimmed()));
    }

private slots:
    void initTestCase() {
        QDir().mkpath(home.filePath("run"));
        QFile::setPermissions(home.filePath("run"),
                              QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        sessions = home.filePath("run/synaelle-launcher");
        list = home.filePath(".local/share/faugus-launcher/games.json");
        write("games/Game.exe", "");
        write(".local/share/Steam/compatibilitytools.d/GE/proton", "");
        write(".local/share/faugus-launcher/games.json",
              R"([{"gameid": "one", "title": "One", "path": "~/games/Game.exe", "prefix": "~/p",
                   "runner": "GE", "playtime": 100}])");
        // a game with a helper of its own that ignores a polite request
        write(
            "bin/umu-run",
            "#!/bin/sh\necho $$ > ~/game.pid\n"
            "sh -c 'trap \"\" TERM; echo $$ > ~/helper.pid; while :; do sleep 0.2; done' &\n"
            // a browser it opened, which then stands on its own
            "(setsid sh -c 'echo $$ > ~/browser.pid; sleep 30' &)\n"
            // and one that saves something on its way out, as Wine does
            "sh -c 'trap \"sleep 0.6; echo yes > ~/saved; exit\" TERM; while :; do sleep 0.1; "
            "done' &\n"
            "if [ -e ~/short ]; then sleep 1.2; kill -9 $(cat ~/helper.pid) $!; exit 3; fi\nwait\n",
            true);
    }

    void countsTheTimeAndPassesTheCode() {
        write("short", "");
        QProcess launcher;
        start(launcher, {"play", "one"});
        QTRY_COMPARE(runningGames(sessions), QSet<QString>{"one"});
        QVERIFY(launcher.waitForFinished(8000));
        QCOMPARE(launcher.exitCode(), 3);
        QVERIFY(runningGames(sessions).isEmpty());
        const Game game = readFaugusList(list).games().first();
        QVERIFY(game.playedSeconds > 100 && game.playedSeconds < 105);
        QVERIFY(game.lastPlayed.isValid());
        QFile::remove(home.filePath("short"));
    }

    void stopsEverythingTheGameStarted() {
        QProcess launcher;
        start(launcher, {"play", "one"});
        QTRY_VERIFY(alive("helper.pid") && alive("game.pid"));

        QProcess second;
        start(second, {"play", "one"});
        QVERIFY(second.waitForFinished(5000));
        QVERIFY(second.readAllStandardError().contains("PLAY-RUNNING"));

        stopGame(sessions, "one");
        QVERIFY(launcher.waitForFinished(12000));
        QTRY_VERIFY(!alive("helper.pid") && !alive("game.pid"));
        QVERIFY(runningGames(sessions).isEmpty());
        QVERIFY(QFile::exists(home.filePath("saved")));
        QVERIFY(alive("browser.pid"));
    }

    void forgetsANoteLeftBehind() {
        write("run/synaelle-launcher/one",
              QByteArray::number(QCoreApplication::applicationPid()) + "\none");
        QVERIFY(runningGames(sessions).isEmpty());
        // another program has that number now and must be left alone
        stopGame(sessions, "one");
        QVERIFY(true);
    }
};

QTEST_GUILESS_MAIN(SessionTest)
#include "session_test.moc"
