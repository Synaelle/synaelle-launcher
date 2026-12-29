// SPDX-License-Identifier: MIT
// The commands, see commands.h.

#include "app/commands.h"

#include "library/collection.h"
#include "library/playtime.h"
#include "library/session.h"
#include "library/umu.h"
#include "profile/text.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QTextStream>

#include <algorithm>

namespace {

constexpr const char *USAGE = "synaelle-launcher                  the window\n"
                              "synaelle-launcher list             the games found\n"
                              "synaelle-launcher import           take over their options\n"
                              "synaelle-launcher import --dry-run show what that would do\n"
                              "synaelle-launcher play GAME        start a game of your own\n";

QTextStream &out() {
    static QTextStream stream(stdout);
    return stream;
}

QTextStream &err() {
    static QTextStream stream(stderr);
    return stream;
}

int listGames() {
    const Collection collection = readCollection(Places::ofUser());
    if (collection.list.problem == ListProblem::Unreadable) {
        err() << "The Faugus list cannot be read (" << problemCode(collection.list.problem)
              << ")\n";
        return 1;
    }
    const auto lines = [](const char *title, const QList<Game> &games) {
        out() << title << "\n";
        for (const Game &game : games) {
            out() << "  " << game.profileKey() << "  " << game.title;
            if (game.playedSeconds >= 3600)
                out() << "  " << game.playedSeconds / 3600 << " h";
            if (game.source == Source::Faugus && !QFile::exists(game.path))
                out() << "  file missing";
            out() << "\n";
        }
    };
    lines("Games", collection.games);
    lines("Steam", collection.steam);
    return 0;
}

int importOptions(bool dryRun) {
    const Places places = Places::ofUser();
    bool written = true;
    for (const Adopted &game :
         adoptOptions(readCollection(places), places, Folders::ofUser(), !dryRun)) {
        out() << game.key
              << (game.kept      ? "  kept\n"
                  : game.written ? "  imported\n"
                                 : "  not written (IMPORT-NOT-WRITTEN)\n");
        for (const QString &note : game.notes)
            out() << "    " << note << "\n";
        if (dryRun && !game.kept) {
            for (const std::string &text : split(profileText(game.profile), '\n'))
                out() << "    " << QString::fromStdString(text) << "\n";
        }
        written = written && game.written;
    }
    return written ? 0 : 1;
}

int play(const QString &id) {
    const Places places = Places::ofUser();
    const Collection collection = readCollection(places);
    const auto game = std::ranges::find(collection.games, id, &Game::id);
    if (game == collection.games.end()) {
        err() << "No such game (PLAY-NO-GAME)\n";
        return 1;
    }
    const UmuLaunch launch = umuLaunch(*game, collection.defaults, places.protonFolders());
    if (!launch.problem.isEmpty()) {
        err() << launch.problem << "\n";
        return 1;
    }
    const Played played = playGame(sessionFolder(), *game, launch,
                                   QCoreApplication::applicationDirPath() + "/soverlay");
    if (!played.started) {
        err() << "Already running (PLAY-RUNNING)\n";
        return 1;
    }
    if (played.seconds > 0) {
        const QDateTime now = QDateTime::currentDateTime();
        const ListProblem problem =
            game->source != Source::Inside
                ? addPlayTime(collection.install.list, id, played.seconds, now)
            : addPlayRecord(places.config, id, played.seconds, now) ? ListProblem::None
                                                                    : ListProblem::NotWritten;
        if (problem != ListProblem::None)
            err() << "Play time not saved (" << problemCode(problem) << ")\n";
    }
    return played.code;
}

} // namespace

int runCommand(const QStringList &words) {
    if (words == QStringList{"list"})
        return listGames();
    if (words == QStringList{"import"} || words == QStringList{"import", "--dry-run"})
        return importOptions(words.size() == 2);
    if (words.size() == 2 && words.first() == "play")
        return play(words.last());
    if (words == QStringList{"--version"}) {
        out() << "synaelle-launcher " APP_VERSION "\n";
        return 0;
    }
    err() << USAGE;
    return 2;
}
