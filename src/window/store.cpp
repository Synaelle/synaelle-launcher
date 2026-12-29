// SPDX-License-Identifier: MIT
// The games and options behind the window, see store.h.

#include "window/store.h"

#include "library/session.h"
#include "library/umu.h"
#include "profile/machine.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QLocale>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <csignal>

#include <utility>

namespace {

// in seconds
constexpr int SETUP_PATIENCE = 15;

} // namespace

Store::Store(Places places, Folders folders, QString sessions, QObject *parent)
    : QObject(parent), places(std::move(places)), folders(std::move(folders)),
      sessions(std::move(sessions)), timer(new QTimer(this)) {
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &Store::look);
    timer->start();
    // a launcher waiting for its Proton
    connect(this, &Store::releasesRead, this,
            [this](const QString &name, const QList<ProtonRelease> &releases) {
                const auto maker = std::ranges::find(protonMakers(), name, &ProtonMaker::name);
                const bool wanted = std::ranges::any_of(setups, [&](const Setup &setup) {
                    return setup.process == 0 && setup.kind.runner == maker->latest;
                });
                if (!wanted || download)
                    return;
                if (!releases.isEmpty())
                    return downloadProton(releases.first(), maker->latest);
                setups.removeIf([](const Setup &setup) { return setup.process == 0; });
                emit failed(tr("The Proton it needs cannot be downloaded (PROTON-LIST)"));
            });
}

// before the network it uses, which is older and would go first
Store::~Store() {
    delete download;
}

void Store::reload() {
    all = readCollection(places);
    QString failure;
    for (const Adopted &game : adoptOptions(all, places, folders, true)) {
        if (!game.written)
            failure = tr("Options cannot be saved (OPTIONS-NOT-WRITTEN)");
    }
    if (all.list.problem == ListProblem::Unreadable)
        failure = explained(all.list.problem);
    playing = runningGames(sessions);
    emit reloaded();
    // closing the message brings the window back to the front, which reads the
    // lists again: a lasting problem would never stop being announced
    if (failure != std::exchange(lastFailure, failure) && !failure.isEmpty())
        emit failed(failure);
}

QString Store::placeOf(const Game &game) {
    return game.source == Source::Steam ? QStringLiteral("steam")
           : game.launcher.isEmpty()    ? QStringLiteral("games")
                                        : game.launcher;
}

const Game *Store::launcherOf(const Game &game) const {
    for (const Game &each : all.games) {
        if (each.isLauncher() && each.id == game.launcher)
            return &each;
    }
    return nullptr;
}

QList<Game> Store::games(const QString &place, const QString &search) const {
    QList<Game> found;
    for (const QList<Game> *list : {&all.games, &all.steam}) {
        for (const Game &game : *list) {
            if (!game.hidden && placeOf(game) == place &&
                game.title.contains(search, Qt::CaseInsensitive))
                found << game;
        }
    }
    std::ranges::sort(found, [](const Game &a, const Game &b) {
        if (a.isLauncher() != b.isLauncher())
            return a.isLauncher();
        if (a.lastPlayed != b.lastPlayed)
            // one that was never played has no date, which sorts before all others
            return a.lastPlayed.isValid() &&
                   (!b.lastPlayed.isValid() || a.lastPlayed > b.lastPlayed);
        return a.title.localeAwareCompare(b.title) < 0;
    });
    return found;
}

const Game *Store::game(const QString &key) const {
    for (const QList<Game> *list : {&all.games, &all.steam}) {
        for (const Game &game : *list) {
            if (game.profileKey() == key)
                return &game;
        }
    }
    return nullptr;
}

Profile Store::options(const QString &key) const {
    for (const std::string &name : {key.isEmpty() ? GLOBAL_KEY : key.toStdString(), GLOBAL_KEY}) {
        if (const auto found = loadProfile(folders, name))
            return found->profile;
    }
    return {};
}

void Store::setOptions(const QString &key, const Profile &profile) {
    if (!saveProfile(folders, key.isEmpty() ? GLOBAL_KEY : key.toStdString(), profile))
        emit failed(tr("Options cannot be saved (OPTIONS-NOT-WRITTEN)"));
    emit optionsChanged(key);
}

QString Store::obstacle(const Game &game) const {
    if (game.source == Source::Steam)
        return {};
    return umuLaunch(game, all.defaults, places.protonFolders()).problem;
}

void Store::play(const Game &game) {
    if (const QString problem = obstacle(game); !problem.isEmpty()) {
        emit failed(problem);
        return;
    }
    const bool started =
        game.source == Source::Steam
            ? QProcess::startDetached("steam", {"steam://rungameid/" + game.id})
            : QProcess::startDetached(QCoreApplication::applicationFilePath(), {"play", game.id});
    if (!started)
        emit failed(tr("The game cannot be started (PLAY-FAILED)"));
    QTimer::singleShot(200, this, &Store::look);
}

bool Store::launcherInTheWay(const Game &game) const {
    const Game *launcher = launcherOf(game);
    return !game.watch.isEmpty() && launcher && running(launcher->profileKey());
}

void Store::playAfterLauncher(const Game &game) {
    waiting = game.profileKey();
    stop(*launcherOf(game));
}

void Store::installLauncher(const LauncherKind &kind, const QString &file, const QString &prefix) {
    dropSetup(kind.id);
    setups << Setup{kind, file, prefix};
    continueSetups();
}

QString Store::setupPath(const QString &kind) const {
    // beside the other things that can be made again
    return QFileInfo(QString::fromStdString(folders.hud)).path() + '/' + kind + "-setup.exe";
}

void Store::dropSetup(const QString &kind) {
    setups.removeIf([&](const Setup &each) { return each.kind.id == kind; });
    // one that was fetched here, the person's own file is elsewhere
    QFile::remove(setupPath(kind));
    emit installChanged();
}

void Store::continueSetups() {
    for (Setup &setup : setups) {
        Game any;
        any.prefix = setup.prefix;
        any.runner = setup.kind.runner;
        if (setup.process != 0 || setup.fetching || download)
            continue;
        if (protonPath(any).isEmpty()) {
            for (const ProtonMaker &maker : protonMakers()) {
                if (maker.latest == setup.kind.runner)
                    readReleasesOf(maker);
            }
            break;
        }
        if (setup.file.isEmpty()) {
            setup.fetching = true;
            fetchSetup(setup);
            continue;
        }
        QDir().mkpath(setup.prefix);
        setup.process = runTool(any, {setup.file});
    }
    emit installChanged();
}

void Store::fetchSetup(const Setup &setup) {
    if (!network)
        network = new QNetworkAccessManager(this);
    const QString kind = setup.kind.id;
    const QString path = setupPath(kind);
    QDir().mkpath(QFileInfo(path).path());
    QNetworkRequest request(setup.kind.setup);
    request.setHeader(QNetworkRequest::UserAgentHeader, "synaelle-launcher");
    request.setTransferTimeout(30000);
    QNetworkReply *reply = network->get(request);
    auto *file = new QSaveFile(path, reply);
    const bool open = file->open(QIODevice::WriteOnly);
    connect(reply, &QNetworkReply::readyRead, this,
            [reply, file] { file->write(reply->readAll()); });
    const auto find = [this, kind] {
        return std::ranges::find_if(setups,
                                    [&](const Setup &each) { return each.kind.id == kind; });
    };
    connect(reply, &QNetworkReply::downloadProgress, this, [=, this](qint64 got, qint64 all) {
        const auto each = find();
        const int percent = all > 0 ? int(got * 100 / all) : 0;
        if (each != setups.end() && std::exchange(each->fetched, percent) != percent)
            emit installChanged();
    });
    connect(reply, &QNetworkReply::finished, this, [=, this] {
        reply->deleteLater();
        const auto each = find();
        if (each == setups.end())
            return;
        each->fetching = false;
        const bool whole = open && reply->error() == QNetworkReply::NoError && file->commit();
        QFile made(path);
        // a page with an apology is not a program
        if (!whole || !made.open(QIODevice::ReadOnly) || made.read(2) != "MZ") {
            const QString name = each->kind.name;
            dropSetup(kind);
            emit failed(tr("The setup of %1 cannot be downloaded (SETUP-DOWNLOAD)").arg(name));
            return;
        }
        each->file = path;
        continueSetups();
    });
}

QString Store::installState(const QString &kind) const {
    const auto setup =
        std::ranges::find_if(setups, [&](const Setup &each) { return each.kind.id == kind; });
    if (setup == setups.end())
        return {};
    if (setup->process != 0)
        return tr("Finish the setup in its window");
    if (setup->fetching)
        return tr("Downloading the setup, %1%").arg(setup->fetched);
    if (!download)
        return tr("Waiting");
    return download->percent() < 0
               ? tr("Unpacking %1").arg(setup->kind.runner)
               : tr("Downloading %1, %2%").arg(setup->kind.runner).arg(download->percent());
}

bool Store::installing(const QString &kind) const {
    return std::ranges::any_of(setups, [&](const Setup &each) { return each.kind.id == kind; });
}

ListProblem Store::addLauncher(const LauncherInstall &install) {
    const auto kind = std::ranges::find(launcherKinds(), install.kind, &LauncherKind::id);
    const Added added = add({install.name, install.program, install.prefix, kind->runner});
    if (added.problem == ListProblem::None)
        emit launcherAdded(added.id);
    return added.problem;
}

QList<LauncherInstall> Store::foundLaunchers(const QStringList &prefixes) const {
    QList<LauncherInstall> found;
    for (const QString &prefix : prefixes) {
        for (const LauncherInstall &install : launchersIn(prefix)) {
            const bool listed = std::ranges::any_of(all.launchers, [&](const Launcher &launcher) {
                const Game *entry = game(launcher.id);
                return launcher.kind == install.kind && entry &&
                       QFileInfo(entry->prefix).canonicalFilePath() ==
                           QFileInfo(prefix).canonicalFilePath();
            });
            if (!listed)
                found << install;
        }
    }
    return found;
}

void Store::stop(const Game &game) {
    stopGame(sessions, game.profileKey());
}

void Store::killAll() {
    for (const QString &key : runningGames(sessions))
        stopGame(sessions, key);
    const QSet<qint64> asked = winePrograms();
    // asked first, so Wine still saves its registry
    for (const qint64 pid : asked)
        ::kill(pid_t(pid), SIGTERM);
    QTimer::singleShot(2000, this, [asked] {
        // only what was there, a game started since stays
        for (const qint64 pid : winePrograms() & asked)
            ::kill(pid_t(pid), SIGKILL);
    });
}

void Store::look() {
    // a setup says nothing when it is done, so what it makes is looked for
    const QList<Setup> waitedFor = setups;
    for (const Setup &setup : waitedFor) {
        const QList<LauncherInstall> found = foundLaunchers({setup.prefix});
        const auto install = std::ranges::find(found, setup.kind.id, &LauncherInstall::kind);
        if (install != found.end()) {
            dropSetup(setup.kind.id);
            const ListProblem problem = addLauncher(*install);
            if (problem != ListProblem::None)
                emit failed(explained(problem));
        } else if (setup.process != 0 &&
                   !QFileInfo::exists("/proc/" + QString::number(setup.process))) {
            // Wine writes its registry a little after the program has ended
            const auto same = std::ranges::find_if(
                setups, [&](const Setup &each) { return each.kind.id == setup.kind.id; });
            if (++same->missed > SETUP_PATIENCE)
                dropSetup(setup.kind.id);
        }
    }
    QSet<QString> now = runningGames(sessions);
    if (now == playing)
        return;
    const bool ended = !(playing - now).isEmpty();
    playing = std::move(now);
    emit runningChanged();
    // the time of a game is added when it ends
    if (ended)
        reload();
    if (const Game *next = game(waiting); next && !launcherInTheWay(*next)) {
        waiting.clear();
        play(*next);
    }
}

ListProblem Store::writable() const {
    return faugusRunning(places.processes) ? ListProblem::FaugusRunning : ListProblem::None;
}

Added Store::add(const NewGame &game) {
    if (const ListProblem problem = writable(); problem != ListProblem::None)
        return {problem, {}};
    // read again: the copy here can be older than the file
    const Added added = addFaugusGame(readFaugusList(all.install.list), game);
    if (added.problem != ListProblem::None)
        return added;
    Profile start = options({});
    start.fastCores = false;
    Game made;
    made.id = added.id;
    setOptions(made.profileKey(), start);
    if (const QImage picture = programIcon(game.path); !picture.isNull())
        setIcon(made, picture);
    reload();
    return added;
}

ListProblem Store::change(const Game &game, const QJsonObject &fields) {
    if (const ListProblem problem = writable(); problem != ListProblem::None)
        return problem;
    const ListProblem problem = changeFaugusGame(readFaugusList(all.install.list), game.id, fields);
    reload();
    return problem;
}

ListProblem Store::remove(const Game &game) {
    if (const ListProblem problem = writable(); problem != ListProblem::None)
        return problem;
    const ListProblem problem = removeFaugusGame(readFaugusList(all.install.list), game.id);
    reload();
    return problem;
}

ListProblem Store::setIcon(const Game &game, const QImage &picture) {
    // asked before the old picture is replaced
    if (const ListProblem problem = writable(); problem != ListProblem::None)
        return problem;
    // where Faugus keeps them, so both show the same one
    const QString icons = QFileInfo(all.install.list).path() + "/icons";
    const QString path = icons + '/' + game.id + ".png";
    const QImage smaller =
        picture.width() > 256 || picture.height() > 256
            ? picture.scaled(256, 256, Qt::KeepAspectRatio, Qt::SmoothTransformation)
            : picture;
    QSaveFile file(path);
    if (!QDir().mkpath(icons) || !file.open(QIODevice::WriteOnly) || !smaller.save(&file, "PNG") ||
        !file.commit())
        return ListProblem::NotWritten;
    return change(game, {{"icon", path}});
}

QString Store::protonPath(const Game &game) const {
    const bool usual = game.runner.isEmpty() || game.runner == QLatin1String("Default");
    return protonFolder(usual ? all.defaults.runner : game.runner, places.protonFolders());
}

QStringList Store::prefixFolders(const QString &forNew) const {
    QStringList found = {forNew};
    for (const QString &folder : {all.defaults.prefixes, places.home + "/Faugus"}) {
        if (!folder.isEmpty() && !found.contains(folder))
            found << folder;
    }
    return found;
}

qint64 Store::runTool(const Game &game, const QStringList &command) {
    QProcess tool;
    QProcessEnvironment environment = QProcessEnvironment::systemEnvironment();
    environment.insert("WINEPREFIX", game.prefix);
    environment.insert("PROTONPATH", protonPath(game));
    environment.insert("PROTON_VERB", protonVerb(game.prefix, protonPath(game)));
    environment.insert("GAMEID", game.id.isEmpty() ? "umu-default" : umuId(game.id));
    // umu opens the window of winetricks for this id and no program
    if (command == QStringList{"winetricks"}) {
        environment.insert("GAMEID", "winetricks-gui");
        environment.insert("STORE", "none");
    }
    tool.setProcessEnvironment(environment);
    tool.setProgram("umu-run");
    tool.setArguments(command == QStringList{"winetricks"} ? QStringList{""} : command);
    tool.setWorkingDirectory(places.home);
    qint64 process = 0;
    if (!tool.startDetached(&process))
        emit failed(tr("umu-run is not installed (TOOL-NO-UMU)"));
    return process;
}

QString Store::logPath(const Game &game) const {
    return QString::fromStdString(folders.logs) + '/' + game.profileKey() + ".log";
}

void Store::readReleasesOf(const ProtonMaker &maker) {
    if (!network)
        network = new QNetworkAccessManager(this);
    QNetworkRequest request(maker.releases);
    request.setHeader(QNetworkRequest::UserAgentHeader, "synaelle-launcher");
    request.setTransferTimeout(20000);
    QNetworkReply *reply = network->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name = maker.name] {
        reply->deleteLater();
        emit releasesRead(name, reply->error() == QNetworkReply::NoError
                                    ? readReleases(reply->readAll())
                                    : QList<ProtonRelease>());
    });
}

void Store::downloadProton(const ProtonRelease &release, const QString &latest) {
    if (download)
        return;
    if (!network)
        network = new QNetworkAccessManager(this);
    download = new ProtonDownload(release, places.protonFolders().first(), network, this);
    connect(download, &ProtonDownload::progressed, this, &Store::downloadChanged);
    connect(download, &ProtonDownload::finished, this, [this](const QString &problem) {
        download->deleteLater();
        download = nullptr;
        emit downloadChanged();
        // a game waiting for this Proton can start now
        emit reloaded();
        if (!problem.isEmpty()) {
            setups.removeIf([](const Setup &setup) { return setup.process == 0; });
            emit failed(problem);
        }
        continueSetups();
    });
    emit downloadChanged();
    download->start(latest);
}

QString playedTime(const Game &game) {
    if (game.playedSeconds >= 3600)
        return Store::tr("%1 h").arg(qRound(game.playedSeconds / 3600.0));
    if (game.playedSeconds > 0)
        return Store::tr("%1 min").arg(qMax<qint64>(1, game.playedSeconds / 60));
    return {};
}

QString playedDay(const Game &game) {
    if (!game.lastPlayed.isValid())
        return {};
    const QDate day = game.lastPlayed.date();
    // in the language of the window, which can differ from that of the system
    return QLocale(QLocale::English)
        .toString(day, day.year() == QDate::currentDate().year() ? "d MMM" : "d MMM yyyy");
}

QString explained(ListProblem problem) {
    QString sentence;
    switch (problem) {
    case ListProblem::None:
        return {};
    case ListProblem::NotFound:
        sentence = Store::tr("The game list is gone");
        break;
    case ListProblem::Unreadable:
        sentence = Store::tr("The Faugus game list cannot be read");
        break;
    case ListProblem::FaugusRunning:
        sentence = Store::tr("Close Faugus first");
        break;
    case ListProblem::ChangedOnDisk:
        sentence = Store::tr("Another program changed the list, try again");
        break;
    case ListProblem::NoTitle:
        sentence = Store::tr("The name needs a letter or a number");
        break;
    case ListProblem::NotWritten:
        sentence = Store::tr("The game list cannot be saved");
        break;
    }
    return sentence + " (" + problemCode(problem) + ')';
}

QString soverlayPath() {
    return QCoreApplication::applicationDirPath() + "/soverlay";
}
