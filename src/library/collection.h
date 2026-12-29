// SPDX-License-Identifier: MIT
// Every game of the person, with the options they start with here.

#pragma once

#include "library/faugus.h"
#include "library/launchers.h"
#include "profile/files.h"

#include <QList>
#include <QStringList>

/** The folders games and other launchers are looked for in. */
struct Places {
    QString data;
    QString config;
    QString home;
    /** Where the system lists running programs. */
    QString processes = QStringLiteral("/proc");

    static Places ofUser();

    QString steam() const { return data + QStringLiteral("/Steam"); }
    QString goverlay() const { return data + QStringLiteral("/goverlay"); }
    /** Where Proton versions are, the person's own first. */
    QStringList protonFolders() const;
};

/** A launcher that is in the list, with games of its own. */
struct Launcher {
    /** The `gameid` of its entry. */
    QString id;
    QString kind;
    QString name;
};

struct Collection {
    FaugusInstall install;
    FaugusList list;
    FaugusDefaults defaults;
    /** Those of the Faugus list, then the others found inside its launchers. */
    QList<Game> games;
    QList<Game> steam;
    QList<Launcher> launchers;
};

Collection readCollection(const Places &places);

/** What happened to the options of one game. */
struct Adopted {
    QString key;
    bool kept = false;
    bool written = true;
    Profile profile;
    QStringList notes;
};

/** Gives every game without options here the ones it has elsewhere, or else
 * a copy of the global ones. Options set here are never replaced. With
 * `write` false nothing is saved. */
QList<Adopted> adoptOptions(const Collection &collection, const Places &places,
                            const Folders &folders, bool write);
