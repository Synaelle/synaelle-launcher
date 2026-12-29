// SPDX-License-Identifier: MIT
// The right side of the window: one game, or the global profile.

#pragma once

#include "window/options.h"
#include "window/store.h"

#include <QWidget>

#include <optional>

class QPushButton;
class QStackedWidget;

class Page : public QWidget {
    Q_OBJECT

public:
    explicit Page(Store *store, QWidget *parent = nullptr);

    /** Shows a game, or the global profile for an empty key. */
    void open(const QString &key);
    QString key() const { return shown; }
    /** Drawn again in the colours of another look. */
    void refresh();
    void setCovers(bool on);

signals:
    void globalWanted();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    enum Tab { Options, Overlay, ProtonTab, TabCount };

    QWidget *header();
    QWidget *tabs();
    QWidget *protonPage();
    QWidget *footer();
    void change(const OptionPage::Change &change);
    void openTab(int tab);
    void showMenu();
    void showRunning();
    void tool(const QStringList &command);
    void runFile();
    void pickIcon();
    void pickCover();
    void makeShortcut();
    void report(ListProblem problem);

    Store *store;
    QString shown;
    bool covers = false;
    /** What Copy from Global replaced and what it put there, until another
     * game is opened. */
    struct Copied {
        Profile before;
        Profile after;
    };
    std::optional<Copied> copied;

    QLabel *icon;
    ShortLabel *title;
    QLabel *detail;
    QToolButton *more;
    QPushButton *play;
    QList<QPushButton *> tabButtons;
    QPushButton *copyGlobal;
    QPushButton *globalLink;
    QStackedWidget *pages;
    LaunchOptions *launch;
    HudOptions *hud;
    Choice *runner;
    ShortLabel *prefix;
    QWidget *foot;
    QLabel *footName;
    ShortLabel *line;
};
