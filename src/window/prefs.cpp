// SPDX-License-Identifier: MIT
// Reading and writing the choices, see prefs.h.

#include "window/prefs.h"

#include <QDir>
#include <QSettings>
#include <QStandardPaths>

namespace {

// a name of its own: the Faugus fork that was called synaelle-launcher before
// left a config.json in the same folder
QString file() {
    return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
           QStringLiteral("/synaelle-launcher/window.conf");
}

} // namespace

Prefs Prefs::load() {
    const QSettings settings(file(), QSettings::IniFormat);
    Prefs prefs;
    prefs.theme = settings.value("theme", prefs.theme).toString();
    prefs.prefixes =
        settings.value("prefixes", QDir::homePath() + QStringLiteral("/Games/synaelle")).toString();
    prefs.runner = settings.value("runner").toString();
    prefs.tray = settings.value("tray", false).toBool();
    prefs.covers = settings.value("covers", false).toBool();
    prefs.geometry = settings.value("geometry").toByteArray();
    return prefs;
}

void Prefs::save() const {
    QSettings settings(file(), QSettings::IniFormat);
    settings.setValue("theme", theme);
    settings.setValue("prefixes", prefixes);
    settings.setValue("runner", runner);
    settings.setValue("tray", tray);
    settings.setValue("covers", covers);
    settings.setValue("geometry", geometry);
}
