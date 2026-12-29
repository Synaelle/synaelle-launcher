// SPDX-License-Identifier: MIT
// Launchers for Windows that bring games of their own, HoYoPlay and
// Battle.net, and the games found inside them. Only read, never written.

#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

#include <optional>

struct LauncherKind {
    /** Also the name of its folder when it gets a prefix here. */
    QString id;
    QString name;
    /** Its makers' own address that always leads to the newest setup file. */
    QUrl setup;
    /** The Proton it runs best with, as Faugus names it. */
    QString runner;
};

const QList<LauncherKind> &launcherKinds();

struct InsideGame {
    /** The launcher's own name for it, such as "wowf". */
    QString id;
    QString title;
    bool installed = false;
    /** What starts it: the game itself, or its launcher with `arguments`. */
    QString program;
    QStringList arguments;
    /** Part of the command of the running game, when it is not `program`
     * that runs. In small letters and with plain slashes. */
    QString watch;
    /** A picture, or a program that holds one. */
    QString icon;
    QDateTime lastPlayed;
};

struct LauncherInstall {
    QString kind;
    QString name;
    QString prefix;
    QString program;
    QList<InsideGame> games;
};

/** The launchers set up in a prefix, with their games. */
QList<LauncherInstall> launchersIn(const QString &prefix);

/** Where a path of Windows is on this computer, empty when its drive is unknown. */
QString hostPath(const QString &prefix, const QString &windowsPath);
