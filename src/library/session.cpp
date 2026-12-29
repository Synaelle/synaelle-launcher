// A game being played, see session.h.

#include "library/session.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// passed on to everything a game starts, which is how all of it is found again
const QByteArray MARK = "SYNAELLE_LAUNCHER_GAME";
constexpr int PATIENCE_MS = 5000;

QByteArray readAll(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

/** Signals everything the game started, and says whether there was anything.
 * Signal 0 only looks. */
bool signalGame(const QByteArray &mark, int signal) {
    bool found = false;
    const QDir processes(QStringLiteral("/proc"));
    for (const QString &name : processes.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isProcess = false;
        const pid_t pid = name.toInt(&isProcess);
        if (isProcess && readAll(processes.filePath(name + "/environ")).split('\0').contains(mark))
            found = kill(pid, signal) == 0 || found;
    }
    return found;
}

// a number can belong to another program by now
pid_t keeper(const QString &folder, const QString &key) {
    const pid_t pid = readAll(folder + '/' + key).toInt();
    const QList<QByteArray> words =
        readAll(QStringLiteral("/proc/%1/cmdline").arg(pid)).split('\0');
    return pid > 0 && words.contains("play") && words.contains(key.toUtf8()) ? pid : 0;
}

[[noreturn]] void become(const Game &game, const UmuLaunch &launch, const QString &soverlay,
                         const sigset_t &watched) {
    sigprocmask(SIG_SETMASK, &watched, nullptr);
    for (const auto &[name, value] : launch.variables)
        qputenv(name.toUtf8().constData(), value.toUtf8());
    qputenv(MARK.constData(), game.profileKey().toUtf8());
    if (chdir(QFile::encodeName(launch.folder).constData()) != 0)
        fprintf(stderr, "game folder: %s\n", strerror(errno));
    QList<QByteArray> words = {QFile::encodeName(soverlay), "run", game.profileKey().toUtf8()};
    for (const QString &word : launch.command)
        words << QFile::encodeName(word);
    QList<char *> arguments;
    for (QByteArray &word : words)
        arguments << word.data();
    arguments << nullptr;
    execv(arguments.first(), arguments.data());
    fprintf(stderr, "soverlay: %s (PLAY-NO-SOVERLAY)\n", strerror(errno));
    _exit(127);
}

} // namespace

QString sessionFolder() {
    return QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) +
           QStringLiteral("/synaelle-launcher");
}

QSet<QString> runningGames(const QString &folder) {
    QSet<QString> games;
    for (const QString &key : QDir(folder).entryList(QDir::Files)) {
        if (keeper(folder, key) != 0)
            games << key;
    }
    return games;
}

void stopGame(const QString &folder, const QString &key) {
    if (const pid_t pid = keeper(folder, key); pid != 0)
        kill(pid, SIGTERM);
}

Played playGame(const QString &folder, const Game &game, const UmuLaunch &launch,
                const QString &soverlay) {
    const QString key = game.profileKey();
    if (keeper(folder, key) != 0)
        return {0, 0, false};
    QDir().mkpath(folder);
    const QString note = folder + '/' + key;
    if (QSaveFile file(note); file.open(QIODevice::WriteOnly)) {
        file.write(QByteArray::number(getpid()));
        file.commit();
    }

    // taken one at a time below instead of ending this process
    sigset_t watched;
    sigset_t before;
    sigemptyset(&watched);
    for (const int signal : {SIGTERM, SIGINT, SIGHUP, SIGCHLD})
        sigaddset(&watched, signal);
    sigprocmask(SIG_BLOCK, &watched, &before);

    QElapsedTimer time;
    time.start();
    const pid_t child = fork();
    if (child == 0)
        become(game, launch, soverlay, before);

    const QByteArray mark = MARK + '=' + key.toUtf8();
    QElapsedTimer stopping;
    int status = 0;
    while (child > 0 && waitpid(child, &status, WNOHANG) == 0) {
        const timespec moment{1, 0};
        const int signal = sigtimedwait(&watched, nullptr, &moment);
        if (signal > 0 && signal != SIGCHLD && !stopping.isValid()) {
            stopping.start();
            signalGame(mark, SIGTERM);
        } else if (stopping.isValid() && stopping.hasExpired(PATIENCE_MS)) {
            signalGame(mark, SIGKILL);
        }
    }
    // Wine's own services end a little later: they still save the registry,
    // where some games keep their settings
    while (stopping.isValid() && signalGame(mark, 0)) {
        if (stopping.hasExpired(PATIENCE_MS))
            signalGame(mark, SIGKILL);
        QThread::msleep(100);
    }
    sigprocmask(SIG_SETMASK, &before, nullptr);
    QFile::remove(note);
    const int code = child < 0 ? 126 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + SIGTERM;
    return {code, time.elapsed() / 1000, true};
}
