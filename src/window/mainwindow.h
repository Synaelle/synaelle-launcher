// SPDX-License-Identifier: MIT
// The main window: the games at the side, one of them on the page.

#pragma once

#include "window/prefs.h"
#include "window/store.h"

#include <QHash>
#include <QWidget>

class GameList;
class Page;
class QLabel;
class QLineEdit;
class QPushButton;
class QSystemTrayIcon;
class PlaceBar;

class MainWindow : public QWidget {
    Q_OBJECT

public:
    MainWindow(Store *store, Prefs prefs);

protected:
    bool event(QEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    void dragEnterEvent(QDragEnterEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    QWidget *side();
    void fill();
    void openPlace(const QString &id);
    void showPlaces();
    void showAddMenu(QWidget *button);
    void openGame(const QString &key);
    void openGlobal();
    void add(const QString &file = {});
    void applyPrefs(const Prefs &next);
    void showTray();

    Store *store;
    Prefs prefs;
    /** The place that is open, see Store::games. */
    QString place = QStringLiteral("games");
    /** The game last open in each tab, to come back to it. */
    QHash<QString, QString> chosen;

    PlaceBar *places;
    QLineEdit *search;
    QLabel *searchIcon;
    GameList *list;
    QPushButton *global;
    Page *page;
    QSystemTrayIcon *tray = nullptr;
};
