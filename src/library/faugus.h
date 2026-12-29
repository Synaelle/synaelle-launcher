// SPDX-License-Identifier: MIT
// The game list of Faugus Launcher, read and added to where it is. Faugus
// drops every field it does not know when it saves, so nothing of ours is
// written there, and it rewrites the whole list from memory, so the list is
// left alone while it runs.

#pragma once

#include "library/game.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>

/** What went wrong, as a short word that also makes the error code. */
enum class ListProblem {
    None,
    NotFound,
    Unreadable,
    FaugusRunning,
    ChangedOnDisk,
    NoTitle,
    NotWritten,
};

/** The code a person can send back, such as LIST-FAUGUS-RUNNING. */
QString problemCode(ListProblem problem);

struct FaugusList {
    ListProblem problem = ListProblem::None;
    QString path;
    /** Every entry whole, with the fields only Faugus uses. */
    QJsonArray entries;
    /** The file as it was read, to notice another program writing to it. */
    QByteArray bytes;

    QList<Game> games() const;
    QJsonObject entry(const QString &id) const;
};

/** The settings of Faugus that a launch needs. */
struct FaugusDefaults {
    QString runner;
    QString prefixes;
    /** NAME=value for every game. */
    QStringList variables;
};

/** A copy of Faugus on this computer, the original or a fork. */
struct FaugusInstall {
    QString name;
    QString list;
    QString config;
};

/** The installs that have a list, the one to use first. `data` and `config`
 * are the person's data and config folders. */
QList<FaugusInstall> faugusInstalls(const QString &data, const QString &config);

FaugusList readFaugusList(const QString &path);
FaugusDefaults readFaugusDefaults(const QString &configPath);

/** Whether a window or tray icon of Faugus is open. `processes` is /proc. */
bool faugusRunning(const QString &processes = QStringLiteral("/proc"));

struct NewGame {
    QString title;
    QString path;
    QString prefix;
    QString runner;
};

/** The id Faugus would give a title, with a number when `taken` has it already. */
QString faugusId(const QString &title, const QStringList &taken);

/** The list to use when no Faugus is installed, where it would look for one. */
FaugusInstall usualFaugusInstall(const QString &data, const QString &config);

// Each of these writes the whole list again. The caller has checked that
// Faugus is not running. The list as it was before is kept beside it as
// `.before-synaelle`.

struct Added {
    ListProblem problem = ListProblem::None;
    QString id;
};

Added addFaugusGame(const FaugusList &list, const NewGame &game);
/** Replaces some fields of a game and leaves the others. */
ListProblem changeFaugusGame(const FaugusList &list, const QString &id, const QJsonObject &fields);
/** Takes a game off the list. Its files and its prefix stay. */
ListProblem removeFaugusGame(const FaugusList &list, const QString &id);

/** Adds time to a game. Safe while Faugus runs: its own games report their
 * time the same way, from another process, and it reads them again. */
ListProblem addPlayTime(const QString &path, const QString &id, qint64 seconds,
                        const QDateTime &ended);
