// SPDX-License-Identifier: MIT
// A game being played, see session.h.

#include "library/session.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QSaveFile>
#include <QStandardPaths>
#include <QThread>

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <sys/wait.h>
#include <unistd.h>

namespace {

// passed on to everything a game starts, which is how all of it is found again
const QByteArray MARK = "SYNAELLE_LAUNCHER_GAME";
constexpr int PATIENCE_MS = 5000;
/** How long a game its launcher starts can be out of sight, as when it starts again. */
constexpr int GONE_MS = 5000;
/** How long to wait for one, an update or a sign-in can come first. */
constexpr int PATIENCE_START_MS = 120000;

QByteArray readAll(const QString &path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
}

struct Process {
    pid_t parent = 0;
    QByteArray program;
    QByteArray command;
    QList<QByteArray> variables;

    /** Wine lets go of what it starts, so its programs have no parent to tell. */
    bool isWine() const {
        return QFileInfo(QFile::decodeName(program)).fileName().startsWith("wine");
    }

    QByteArray variable(const QByteArray &name) const {
        for (const QByteArray &each : variables) {
            if (each.startsWith(name + '='))
                return each.mid(name.size() + 1);
        }
        return {};
    }
};

QHash<pid_t, Process> processes() {
    QHash<pid_t, Process> all;
    const QDir folder(QStringLiteral("/proc"));
    for (const QString &name : folder.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isProcess = false;
        const pid_t pid = name.toInt(&isProcess);
        const QByteArray variables = isProcess ? readAll(folder.filePath(name + "/environ")) : "";
        // those of other people cannot be read and are none of ours
        if (variables.isEmpty())
            continue;
        const QByteArray state = readAll(folder.filePath(name + "/stat"));
        Process process;
        // after the name, which can hold blanks and brackets
        process.parent = state.mid(state.lastIndexOf(')') + 2).split(' ').value(1).toInt();
        process.program = QFile::encodeName(QFile::symLinkTarget(folder.filePath(name + "/exe")));
        process.command = readAll(folder.filePath(name + "/cmdline"));
        process.variables = variables.split('\0');
        all.insert(pid, process);
    }
    return all;
}

/** Whether a command is that of the game a launcher started. */
bool isWatched(const Game &game, const QByteArray &command) {
    if (game.watch.isEmpty())
        return false;
    // the launcher names it in what it is told, the game is the program itself
    const QByteArray program = command.split('\0').first().replace('\\', '/').toLower();
    return program.contains(game.watch.toUtf8());
}

bool isWatchedRunning(const Game &game) {
    return std::ranges::any_of(
        processes(), [&](const Process &process) { return isWatched(game, process.command); });
}

/** Signals what belongs to the game, and says whether there was anything.
 * Signal 0 only looks. `ours` keeps what was found before, since a program
 * loses its tie to the game when the one that started it ends first. A browser the game opened
 * carries its mark too, but stands on its own and stays. So do the services of Wine while another
 * game runs in the same prefix, as they serve both. */
bool signalGame(pid_t child, const Game &game, int signal, QSet<pid_t> &ours) {
    const QByteArray key = game.profileKey().toUtf8();
    const QByteArray program = QFile::encodeName(QFileInfo(game.path).fileName());
    const QHash<pid_t, Process> all = processes();

    QByteArray prefix;
    for (const Process &process : all) {
        if (process.variable(MARK) == key && prefix.isEmpty())
            prefix = process.variable("WINEPREFIX");
    }
    const bool shared = !prefix.isEmpty() && std::ranges::any_of(all, [&](const Process &process) {
        const QByteArray other = process.variable(MARK);
        return !other.isEmpty() && other != key && process.variable("WINEPREFIX") == prefix;
    });

    bool found = false;
    for (auto process = all.begin(); process != all.end(); ++process) {
        // a launcher that was open already started it without our mark
        const bool started = isWatched(game, process->command);
        if (process->variable(MARK) != key && !started)
            continue;
        pid_t above = process.key();
        while (above != child && all.contains(above))
            above = all[above].parent;
        if (started)
            ours << process.key();
        else if (process->isWine() ? !shared || process->command.contains(program) : above == child)
            ours << process.key();
        if (ours.contains(process.key()))
            found = kill(process.key(), signal) == 0 || found;
    }
    return found;
}

// a number can belong to another program by now
pid_t keeper(const QString &folder, const QString &key) {
    const QList<QByteArray> note = readAll(folder + '/' + key).split('\n');
    const pid_t pid = note.first().toInt();
    const QList<QByteArray> words =
        readAll(QStringLiteral("/proc/%1/cmdline").arg(pid)).split('\0');
    return pid > 0 && words.contains("play") && words.contains(note.value(1)) ? pid : 0;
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

bool stillRuns(qint64 pid) {
    const QByteArray state = readAll(QStringLiteral("/proc/%1/stat").arg(pid));
    // after the name, which can hold blanks and brackets
    return !state.isEmpty() && state.mid(state.lastIndexOf(')') + 2, 1) != "Z";
}

QSet<qint64> winePrograms() {
    static const QSet<QString> LOADERS = {
        "wine", "wine64", "wine-preloader", "wine64-preloader", "wineserver", "winedevice.exe"};
    QSet<qint64> found;
    const QHash<pid_t, Process> all = processes();
    for (auto process = all.begin(); process != all.end(); ++process) {
        if (LOADERS.contains(QFileInfo(QFile::decodeName(process->program)).fileName()))
            found << process.key();
    }
    return found;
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
        file.write(QByteArray::number(getpid()) + '\n' + game.id.toUtf8());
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

    QElapsedTimer stopping;
    QSet<pid_t> ours;
    int status = 0;
    bool ended = child < 0;
    // for a game its launcher starts: when it was seen first and last, and
    // when the launcher let go
    const bool watching = !game.watch.isEmpty();
    qint64 seenFirst = -1;
    qint64 seenLast = -1;
    qint64 endedAt = 0;
    while (true) {
        if (!ended && waitpid(child, &status, WNOHANG) != 0) {
            ended = true;
            endedAt = time.elapsed();
        }
        if (watching && isWatchedRunning(game)) {
            seenLast = time.elapsed();
            if (seenFirst < 0)
                seenFirst = seenLast;
        }
        const qint64 now = time.elapsed();
        const bool over = !watching            ? ended
                          : stopping.isValid() ? ended && seenLast < now - 1000
                          : seenFirst >= 0 ? now - seenLast > GONE_MS
                                           // an open launcher answers the call and starts it later
                                           : ended && now - endedAt > PATIENCE_START_MS;
        if (over)
            break;
        const timespec moment{1, 0};
        const int signal = sigtimedwait(&watched, nullptr, &moment);
        if (signal > 0 && signal != SIGCHLD && !stopping.isValid()) {
            stopping.start();
            signalGame(child, game, SIGTERM, ours);
        } else if (stopping.isValid() && stopping.hasExpired(PATIENCE_MS)) {
            signalGame(child, game, SIGKILL, ours);
        }
    }
    const qint64 played = !watching ? time.elapsed() : seenFirst >= 0 ? seenLast - seenFirst : 0;
    // Wine's own services end a little later: they still save the registry,
    // where some games keep their settings
    while (stopping.isValid() && signalGame(child, game, 0, ours)) {
        if (stopping.hasExpired(PATIENCE_MS))
            signalGame(child, game, SIGKILL, ours);
        QThread::msleep(100);
    }
    sigprocmask(SIG_SETMASK, &before, nullptr);
    QFile::remove(note);
    const int code = child < 0 ? 126 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + SIGTERM;
    return {code, played / 1000, true};
}
