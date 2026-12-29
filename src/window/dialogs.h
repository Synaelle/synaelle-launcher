// SPDX-License-Identifier: MIT
// The windows that open over the main one.

#pragma once

#include "window/prefs.h"
#include "window/store.h"

#include <QString>

#include <functional>

class QWidget;

/** Says one thing, with a button to close it. */
void tell(QWidget *parent, const QString &text);

/** Asks before something is lost. Escape and Enter both keep it. */
bool confirmed(QWidget *parent, const QString &title, const QString &text, const QString &action);

/** Asks for a new game and adds it. Gives its id, empty when nothing was added. */
QString addGame(QWidget *parent, Store *store, const Prefs &prefs, const QString &file = {});

/** Offers the launchers this app knows. Gives the id of the one that was
 * added, empty when none was. */
QString showLaunchers(QWidget *parent, Store *store, const Prefs &prefs);

void showPrefixes(QWidget *parent, Store *store, const Prefs &prefs);
void showProton(QWidget *parent, Store *store);
void showReleases(QWidget *parent, Store *store);

/** Calls `apply` with each change as it is made. */
void showSettings(QWidget *parent, Store *store, Prefs prefs,
                  const std::function<void(const Prefs &)> &apply);
