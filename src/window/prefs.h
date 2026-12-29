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
    QByteArray geometry;

    static Prefs load();
    void save() const;
};
