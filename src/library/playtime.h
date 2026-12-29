// SPDX-License-Identifier: MIT
// How long the games inside a launcher were played. The Faugus list has no
// place for them, so this file does.

#pragma once

#include <QDateTime>
#include <QString>

struct PlayRecord {
    qint64 seconds = 0;
    /** Invalid when it was never played. */
    QDateTime last;
};

/** `config` is the person's folder for settings. */
PlayRecord playRecord(const QString &config, const QString &key);

/** False when it could not be saved. */
bool addPlayRecord(const QString &config, const QString &key, qint64 seconds,
                   const QDateTime &ended);
