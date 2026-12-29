// SPDX-License-Identifier: MIT
// The Proton versions and Wine prefixes on this computer, and the pictures
// inside Windows programs.

#pragma once

#include <QImage>
#include <QList>
#include <QString>
#include <QStringList>

struct Proton {
    /** The name Faugus and Steam know it by, that of its folder. */
    QString name;
    QString path;
    QString version;
    /** Installed by the package manager, which is the one to remove it. */
    bool system = false;
};

/** The name to write in the Faugus list, which has its own for the one of CachyOS. */
QString runnerName(const Proton &proton);

QList<Proton> protonVersions(const QStringList &folders);

/** Whether a Proton version reads an environment variable. */
bool protonReads(const QString &protonPath, const QString &variable);

/** Whether a program is running in a prefix. `processes` is /proc. */
bool prefixInUse(const QString &prefix, const QString &processes = QStringLiteral("/proc"));

/** The folders inside `folders` that Wine has set up. */
QStringList winePrefixes(const QStringList &folders);

/** The largest picture in a Windows program, null when it has none or
 * icoutils is not installed. */
QImage programIcon(const QString &path);
