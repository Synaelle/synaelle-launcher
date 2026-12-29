// SPDX-License-Identifier: MIT
// The few choices about the launcher itself.

#pragma once

#include <QByteArray>
#include <QString>

struct Prefs {
    /** "dark", "black" or "light". */
    QString theme = QStringLiteral("dark");
    /** Where the prefix of a new game goes. */
    QString prefixes;
    /** The Proton of a new game, the one of Faugus when empty. */
    QString runner;
    bool tray = false;
    /** Shows the tall picture of a game on its page when it has one. */
    bool covers = false;
    QByteArray geometry;

    static Prefs load();
    void save() const;
};
