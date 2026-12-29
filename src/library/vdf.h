// SPDX-License-Identifier: MIT
// Steam's text format, in which it keeps its libraries and installed games.

#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>

/** One name with either a text or more names inside it. */
struct VdfNode {
    QString text;
    /** Names are in small letters, since Steam spells them both ways. */
    QMap<QString, VdfNode> inside;

    /** The node inside, an empty one when there is none. */
    VdfNode operator[](const QString &name) const { return inside.value(name.toLower()); }
};

/** Reads a whole file. Broken text gives what could be read before the break. */
VdfNode parseVdf(const QByteArray &bytes);
