// SPDX-License-Identifier: MIT
// What the window shows: the games, their options and which of them run.
// Every change is on disk at once, where soverlay reads it.

#pragma once

#include "library/collection.h"
#include "library/releases.h"
#include "library/tools.h"

#include <QObject>
#include <QSet>

class QNetworkAccessManager;
class QTimer;

class Store : public QObject {
    Q_OBJECT

public:
    Store(Places places, Folders folders, QString sessions, QObject *parent = nullptr);

    ~Store() override;

    /** Reads every list again, and gives new games their first options. */
    void reload();

    const Collection &collection() const { return all; }
    /** Those of one place: "games", "steam", or the id of a launcher, which
     * then comes first itself. */
    QList<Game> games(const QString &place, const QString &search) const;
    /** Where a game is shown. */
    static QString placeOf(const Game &game);
    /** The launcher a game belongs to, null when it stands alone. */
    const Game *launcherOf(const Game &game) const;
    /** Null when it is gone. */
    const Game *game(const QString &key) const;

    /** The options of a game, or the global ones for an empty key. */
    Profile options(const QString &key) const;
    void setOptions(const QString &key, const Profile &profile);

    bool running(const QString &key) const { return playing.contains(key); }
    /** Why a game cannot start, empty when it can. */
    QString obstacle(const Game &game) const;
    void play(const Game &game);
    void stop(const Game &game);
    /** Ends every game started here and every Wine program, also those of
     * other launchers. */
    void killAll();
    /** Whether an open launcher would start this game with its own options. */
    bool launcherInTheWay(const Game &game) const;
    /** Closes the launcher of a game first, then plays it. */
    void playAfterLauncher(const Game &game);

    /** Sets up a launcher in a new prefix, and brings it into the list once it
     * is there. The Proton it runs best with is downloaded first when it is
     * missing, and so is the setup file when `file` is empty. */
    void installLauncher(const LauncherKind &kind, const QString &file, const QString &prefix);
    /** What is happening, for the person to read. Empty when nothing is. */
    QString installState(const QString &kind) const;
    bool installing(const QString &kind) const;
    ListProblem addLauncher(const LauncherInstall &install);

    /** The launchers set up on this computer that are not in the list. */
    QList<LauncherInstall> foundLaunchers(const QStringList &prefixes) const;

    /** Adds a game with a copy of the global options. */
    Added add(const NewGame &game);
    ListProblem change(const Game &game, const QJsonObject &fields);
    ListProblem remove(const Game &game);
    /** Keeps `picture` as the icon of a game. */
    ListProblem setIcon(const Game &game, const QImage &picture);

    QList<Proton> protons() const { return protonVersions(places.protonFolders()); }
    /** The Proton a game starts with, empty when it is not installed. */
    QString protonPath(const Game &game) const;
    /** Every folder prefixes are in, the one for new ones first. */
    QStringList prefixFolders(const QString &forNew) const;
    /** Runs a program in a prefix, the way a game would. Gives its process, 0
     * when it could not start. */
    qint64 runTool(const Game &game, const QStringList &command);
    QString logPath(const Game &game) const;

    /** Asks a maker for its versions. Answers with releasesRead. */
    void readReleasesOf(const ProtonMaker &maker);
    /** One at a time. `latest` is the folder to replace, or empty. */
    void downloadProton(const ProtonRelease &release, const QString &latest);
    /** The one going on, or null. */
    ProtonDownload *protonDownload() const { return download; }

signals:
    /** The lists were read again. */
    void reloaded();
    void optionsChanged(const QString &key);
    void runningChanged();
    /** Empty when the maker could not be reached. */
    void releasesRead(const QString &maker, const QList<ProtonRelease> &releases);
    /** A launcher came into the list, with the id of its entry. */
    void launcherAdded(const QString &id);
    /** A setup went on, ended or began. */
    void installChanged();
    /** A download went on, ended or began. */
    void downloadChanged();
    /** A sentence for the person, with its code. */
    void failed(const QString &message);

private:
    ListProblem writable() const;
    void look();

    Places places;
    Folders folders;
    QString sessions;
    Collection all;
    QSet<QString> playing;
    struct Setup {
        LauncherKind kind;
        QString file;
        QString prefix;
        /** Its process once it runs. */
        qint64 process = 0;
        /** Rounds of looking since it ended with nothing to show. */
        int missed = 0;
        /** Of the setup file, in percent. */
        int fetched = 0;
        bool fetching = false;
    };
    void continueSetups();
    void fetchSetup(const Setup &setup);
    void dropSetup(const QString &kind);
    QString setupPath(const QString &kind) const;
    QList<Setup> setups;
    /** The game waiting for its launcher to close. */
    QString waiting;
    QTimer *timer;
    /** Said once, not again each time the lists are read. */
    QString lastFailure;
    QNetworkAccessManager *network = nullptr;
    ProtonDownload *download = nullptr;
};

/** How long a game was played, empty when it never was. */
QString playedTime(const Game &game);

/** The day it was last played, empty when it never was. */
QString playedDay(const Game &game);

/** What a problem with the list means, with its code. */
QString explained(ListProblem problem);

/** The soverlay installed beside this program. */
QString soverlayPath();
