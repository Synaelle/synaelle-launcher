// SPDX-License-Identifier: MIT
// The times of games inside launchers, see playtime.h.

#include "library/playtime.h"

#include <QSettings>

namespace {

QString file(const QString &config) {
    return config + QStringLiteral("/synaelle-launcher/played.conf");
}

} // namespace

PlayRecord playRecord(const QString &config, const QString &key) {
    const QSettings records(file(config), QSettings::IniFormat);
    return {records.value(key + "/seconds").toLongLong(),
            QDateTime::fromString(records.value(key + "/last").toString(), Qt::ISODate)};
}

bool addPlayRecord(const QString &config, const QString &key, qint64 seconds,
                   const QDateTime &ended) {
    QSettings records(file(config), QSettings::IniFormat);
    records.setValue(key + "/seconds", playRecord(config, key).seconds + seconds);
    records.setValue(key + "/last", ended.toString(Qt::ISODate));
    records.sync();
    return records.status() == QSettings::NoError;
}
