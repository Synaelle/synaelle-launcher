// SPDX-License-Identifier: MIT
// One game or the global profile, see page.h.

#include "window/page.h"

#include "library/shortcut.h"
#include "library/umu.h"
#include "profile/machine.h"
#include "window/dialogs.h"
#include "window/gamelist.h"
#include "window/look.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QGuiApplication>
#include <QMenu>
#include <QPushButton>
#include <QSaveFile>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <algorithm>
#include <utility>

namespace {

QScrollArea *scrolled(QWidget *page) {
    auto *area = new QScrollArea;
    area->setWidget(page);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    return area;
}

QPushButton *button(const QString &name, const char *style = nullptr) {
    auto *made = new QPushButton(name);
    if (style)
        made->setProperty(style, true);
    return made;
}

/** The word to paste: the short one once soverlay is installed for everyone. */
QString soverlayWord() {
    const std::string installed = programPath("soverlay", qgetenv("PATH").toStdString());
    if (!installed.empty())
        return QStringLiteral("soverlay");
    const QString path = soverlayPath();
    return path.contains(' ') ? '"' + path + '"' : path;
}

} // namespace

Page::Page(Store *store, QWidget *parent) : QWidget(parent), store(store) {
    setObjectName("page");
    setAttribute(Qt::WA_StyledBackground);
    auto *all = new QVBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(header());
    all->addWidget(tabs());
    launch = new LaunchOptions;
    hud = new HudOptions;
    pages = new QStackedWidget;
    pages->addWidget(scrolled(launch));
    pages->addWidget(scrolled(hud));
    pages->addWidget(scrolled(protonPage()));
    all->addWidget(pages, 1);
    foot = footer();
    all->addWidget(foot);

    for (OptionPage *page : {static_cast<OptionPage *>(launch), static_cast<OptionPage *>(hud)}) {
        connect(page, &OptionPage::changed, this, &Page::change);
        connect(page, &OptionPage::reset, this, [this](const Field *field) {
            const Profile global = this->store->options({});
            change([&](Profile &profile) { field->copy(global, profile); });
        });
    }
    connect(store, &Store::runningChanged, this, &Page::showRunning);
    openTab(Options);
}

QWidget *Page::header() {
    auto *box = new QWidget;
    auto *line = new QHBoxLayout(box);
    line->setContentsMargins(32, 24, 32, 14);
    line->setSpacing(16);
    icon = new QLabel;
    icon->setFixedSize(64, 64);
    line->addWidget(icon);
    auto *names = new QVBoxLayout;
    names->setSpacing(2);
    title = new ShortLabel;
    title->setProperty("title", true);
    detail = styledLabel({}, "muted");
    names->addStretch();
    names->addWidget(title);
    names->addWidget(detail);
    names->addStretch();
    line->addLayout(names, 1);
    more = iconButton("ellipsis", tr("More"));
    connect(more, &QToolButton::clicked, this, &Page::showMenu);
    line->addWidget(more);
    play = button({}, "primary");
    play->setObjectName("play");
    connect(play, &QPushButton::clicked, this, [this] {
        const Game *game = this->store->game(shown);
        if (!game)
            return;
        if (this->store->running(shown)) {
            this->store->stop(*game);
        } else if (const Game *launcher = this->store->launcherOf(*game);
                   launcher && !game->installed) {
            this->store->play(*launcher);
        } else if (this->store->launcherInTheWay(*game)) {
            // the game gets what its launcher was started with
            const QString name = launcher->title;
            if (confirmed(this, tr("Restart %1?").arg(name),
                          tr("It is open, so %1 would not get its own options.").arg(game->title),
                          tr("Restart")))
                if (const Game *still = this->store->game(shown))
                    this->store->playAfterLauncher(*still);
        } else {
            this->store->play(*game);
        }
    });
    line->addWidget(play);
    return box;
}

QWidget *Page::tabs() {
    auto *box = new QFrame;
    box->setObjectName("tabs");
    auto *line = new QHBoxLayout(box);
    line->setContentsMargins(32, 0, 32, 0);
    line->setSpacing(26);
    for (int tab = 0; tab < TabCount; ++tab) {
        QPushButton *made = button({}, "tab");
        made->setCheckable(true);
        connect(made, &QPushButton::clicked, this, [this, tab] { openTab(tab); });
        tabButtons << made;
        line->addWidget(made);
    }
    line->addStretch(1);
    copyGlobal = button({}, "small");
    connect(copyGlobal, &QPushButton::clicked, this, [this] {
        if (copied) {
            const Copied back = *std::exchange(copied, std::nullopt);
            // an option changed since the copy keeps its newer value. The click
            // itself can cause one, by ending what was being typed
            change([&](Profile &profile) {
                const auto undo = [&](const Field *field) {
                    if (field->same(profile, back.after))
                        field->copy(back.before, profile);
                };
                std::ranges::for_each(OPTION_FIELDS, undo);
                std::ranges::for_each(HUD_FIELDS, undo);
            });
            return;
        }
        const Profile before = store->options(shown);
        Profile after = before;
        copyOptions(store->options({}), after);
        copied = Copied{before, after};
        change([&](Profile &profile) { profile = after; });
    });
    line->addWidget(copyGlobal);
    globalLink = button(tr("Global profile"), "link");
    connect(globalLink, &QPushButton::clicked, this, &Page::globalWanted);
    line->addWidget(globalLink);
    return box;
}

QWidget *Page::protonPage() {
    auto *box = new QWidget;
    box->setObjectName("scrolled");
    auto *all = new QVBoxLayout(box);
    all->setContentsMargins(32, 12, 32, 24);
    all->setSpacing(0);

    runner = new Choice(tr("Proton"));
    runner->setMinimumWidth(260);
    connect(runner, &QComboBox::activated, this, [this] {
        const Game *game = store->game(shown);
        const QString name = runner->currentData().toString();
        if (game && name != game->runner)
            report(store->change(*game, {{"runner", name}}));
        open(shown);
    });
    all->addWidget(new Row(tr("Proton"), runner));

    auto *place = new QWidget;
    auto *placeLine = new QHBoxLayout(place);
    placeLine->setContentsMargins(0, 0, 0, 0);
    prefix = new ShortLabel;
    prefix->setProperty("mono", true);
    prefix->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    prefix->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    placeLine->addWidget(prefix);
    auto *open = iconButton("folder-open", tr("Open prefix"));
    connect(open, &QToolButton::clicked, this, [this] {
        const Game *game = store->game(shown);
        if (!game)
            return;
        if (QFileInfo::exists(game->prefix))
            QDesktopServices::openUrl(QUrl::fromLocalFile(game->prefix));
        else
            tell(this, tr("The prefix is made the first time the game runs"));
    });
    placeLine->addWidget(open);
    all->addWidget(new Row(tr("Prefix"), place));

    auto *tools = new QWidget;
    auto *toolLine = new QHBoxLayout(tools);
    toolLine->setContentsMargins(0, 0, 0, 0);
    toolLine->setSpacing(8);
    QPushButton *file = button(tr("Run file"));
    connect(file, &QPushButton::clicked, this, &Page::runFile);
    toolLine->addWidget(file);
    for (const auto &[name, command] : {QPair("Winetricks", "winetricks"),
                                        QPair("winecfg", "winecfg"), QPair("Regedit", "regedit")}) {
        QPushButton *made = button(name);
        connect(made, &QPushButton::clicked, this, [this, command = command] { tool({command}); });
        toolLine->addWidget(made);
    }
    all->addWidget(new Row(tr("Tools"), tools));
    all->addStretch();
    return box;
}

QWidget *Page::footer() {
    auto *box = new QFrame;
    box->setObjectName("foot");
    auto *all = new QHBoxLayout(box);
    all->setContentsMargins(32, 9, 32, 9);
    all->setSpacing(16);
    footName = styledLabel({}, "muted");
    all->addWidget(footName);
    line = new ShortLabel;
    line->setProperty("mono", true);
    all->addWidget(line, 1);
    QPushButton *copy = button(tr("Copy"));
    connect(copy, &QPushButton::clicked, this, [this, copy] {
        QGuiApplication::clipboard()->setText(line->text());
        copy->setText(tr("Copied"));
        QTimer::singleShot(1200, copy, [copy] { copy->setText(tr("Copy")); });
    });
    all->addWidget(copy);
    return box;
}

void Page::open(const QString &key) {
    if (key != shown)
        copied.reset();
    shown = key;
    const Game *game = store->game(key);
    const bool own = game && game->source == Source::Faugus;
    const Profile global = store->options({});
    const Profile profile = store->options(key);

    for (QWidget *part : std::initializer_list<QWidget *>{icon, more, play, detail})
        part->setVisible(game);
    // one inside a launcher is only started from here
    foot->setVisible(game && game->source != Source::Inside);
    globalLink->setVisible(game && width() >= 640);
    title->setText(game ? game->title : tr("Global profile"));
    setAccessibleName(title->text());
    if (game) {
        const QImage cover = covers ? QImage(game->cover) : QImage();
        // a cover is as wide as two thirds of its height
        const QSize size = cover.isNull() ? QSize(64, 64) : QSize(96, 144);
        icon->setFixedSize(size);
        if (cover.isNull()) {
            icon->setPixmap(gameIcon(game->icon, 64, devicePixelRatioF()));
        } else {
            QPixmap picture = QPixmap::fromImage(cover.scaled(
                size * devicePixelRatioF(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
            picture.setDevicePixelRatio(devicePixelRatioF());
            icon->setPixmap(picture);
        }
        footName->setText(own ? tr("Other launchers") : tr("Steam launch options"));
        line->setText(soverlayWord() + (own ? " run " + game->profileKey() : " %command%"));
    }

    const bool windows = game && game->source != Source::Steam;
    const QString proton = windows ? store->protonPath(*game) : QString();
    const Subject subject{profile, game ? &global : nullptr, proton, !fastCores().empty()};
    launch->show(subject);
    hud->show(subject);

    const auto counted = [&](const QString &name, int count) {
        return game && count > 0 ? name + ' ' + QString::number(count) : name;
    };
    const int options = differences(OPTION_FIELDS, profile, global);
    const int overlay = differences(HUD_FIELDS, profile, global);
    tabButtons[Options]->setText(counted(tr("Options"), options));
    tabButtons[Overlay]->setText(counted("MangoHud", overlay));
    tabButtons[ProtonTab]->setText("Proton");
    tabButtons[ProtonTab]->setVisible(own);
    if (!own && pages->currentIndex() == ProtonTab)
        openTab(Options);
    copyGlobal->setText(copied ? tr("Undo copy") : tr("Copy from Global"));
    copyGlobal->setVisible(game && (copied || options + overlay > 0));

    if (own) {
        const QSignalBlocker quiet(runner);
        runner->clear();
        const QString usual = usualRunner(game->title, game->path, store->collection().defaults);
        runner->addItem(usual.isEmpty() ? tr("Default") : tr("Default • %1").arg(usual), "Default");
        for (const Proton &version : store->protons())
            runner->addItem(version.name, runnerName(version));
        const QString chosen = game->runner.isEmpty() ? "Default" : game->runner;
        if (chosen == QLatin1String("Linux-Native"))
            runner->addItem(tr("None, a Linux game"), chosen);
        else if (runner->findData(chosen) < 0)
            runner->addItem(tr("%1 • not installed").arg(chosen), chosen);
        runner->setCurrentIndex(runner->findData(chosen));
        QString place = game->prefix;
        if (place.startsWith(QDir::homePath() + '/'))
            place.replace(0, QDir::homePath().size(), "~");
        prefix->setText(place);
        prefix->setToolTip(game->prefix);
    }
    showRunning();
}

void Page::resizeEvent(QResizeEvent *event) {
    QWidget::resizeEvent(event);
    // the side has the same link, so a narrow page can do without
    globalLink->setVisible(!shown.isEmpty() && width() >= 640);
}

void Page::refresh() {
    refreshIcons(this);
    open(shown);
}

void Page::setCovers(bool on) {
    covers = on;
    open(shown);
}

void Page::showRunning() {
    const Game *game = store->game(shown);
    if (!game)
        return;
    const bool running = store->running(shown);
    const Game *launcher = store->launcherOf(*game);
    const bool open = launcher && !game->installed;
    const QString problem = running || open ? QString() : store->obstacle(*game);
    QStringList facts;
    if (open)
        facts << tr("Not installed");
    for (const QString &fact : {playedTime(*game), playedDay(*game)}) {
        if (!fact.isEmpty())
            facts << fact;
    }
    detail->setText(running              ? tr("Running")
                    : !problem.isEmpty() ? problem
                    : facts.isEmpty()    ? tr("Not played")
                                         : facts.join(" • "));
    detail->setProperty("bad", !problem.isEmpty());
    detail->setProperty("muted", problem.isEmpty());
    play->setText(running ? tr("Stop") : open ? tr("Open %1").arg(launcher->title) : tr("Play"));
    play->setProperty("primary", !running);
    play->setEnabled(problem.isEmpty());
    for (QWidget *changed : std::initializer_list<QWidget *>{detail, play}) {
        changed->style()->unpolish(changed);
        changed->style()->polish(changed);
    }
}

void Page::change(const OptionPage::Change &change) {
    Profile profile = store->options(shown);
    change(profile);
    store->setOptions(shown, profile);
    open(shown);
}

void Page::openTab(int tab) {
    pages->setCurrentIndex(tab);
    for (int i = 0; i < tabButtons.size(); ++i)
        tabButtons[i]->setChecked(i == tab);
}

void Page::showMenu() {
    const Game *game = store->game(shown);
    if (!game)
        return;
    const Game copy = *game;
    const bool own = copy.source == Source::Faugus;
    QMenu menu(this);
    menu.addAction(tr("Open folder"), this, [&copy, own] {
        // a launcher starts some, and their own program is where the icon is
        const QString program = copy.watch.isEmpty() ? copy.path : copy.icon;
        const QString folder = copy.source == Source::Steam ? copy.path : QFileInfo(program).path();
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    });
    if (own) {
        menu.addAction(tr("Change icon"), this, &Page::pickIcon);
        if (covers)
            menu.addAction(tr("Change cover"), this, &Page::pickCover);
        menu.addAction(tr("Create shortcut"), this, &Page::makeShortcut);
    }
    QAction *log = menu.addAction(tr("Last launch"), this, [this, &copy] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(store->logPath(copy)));
    });
    log->setEnabled(QFileInfo::exists(store->logPath(copy)));
    if (own) {
        menu.addAction(tr("Remove"), this, [this, &copy] {
            if (confirmed(this, tr("Remove %1?").arg(copy.title),
                          tr("Its files and its prefix stay."), tr("Remove")))
                report(store->remove(copy));
        });
    }
    menu.exec(
        more->mapToGlobal(QPoint(more->width() - menu.sizeHint().width(), more->height() + 4)));
}

void Page::tool(const QStringList &command) {
    const Game *game = store->game(shown);
    if (!game)
        return;
    if (store->protonPath(*game).isEmpty())
        tell(this, tr("%1 is not installed (TOOL-NO-PROTON)").arg(game->runner));
    else
        store->runTool(*game, command);
}

void Page::runFile() {
    const Game *game = store->game(shown);
    if (!game)
        return;
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Run file"), QFileInfo(game->path).path(),
        tr("Windows programs (*.exe *.msi *.bat *.reg);;All files (*)"));
    if (file.isEmpty())
        return;
    tool(file.endsWith(".reg", Qt::CaseInsensitive) ? QStringList{"regedit", file}
                                                    : QStringList{file});
}

void Page::pickIcon() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Change icon"), QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        tr("Pictures and programs (*.png *.jpg *.jpeg *.webp *.svg *.ico *.exe)"));
    const Game *game = store->game(shown);
    if (file.isEmpty() || !game)
        return;
    const QImage picture =
        file.endsWith(".exe", Qt::CaseInsensitive) ? programIcon(file) : QImage(file);
    if (picture.isNull())
        tell(this, tr("No picture in this file (ICON-UNREADABLE)"));
    else
        report(store->setIcon(*game, picture));
}

void Page::pickCover() {
    const QString file = QFileDialog::getOpenFileName(
        this, tr("Change cover"),
        QStandardPaths::writableLocation(QStandardPaths::PicturesLocation),
        tr("Pictures (*.png *.jpg *.jpeg *.webp)"));
    const Game *game = store->game(shown);
    if (file.isEmpty() || !game)
        return;
    if (QImage(file).isNull())
        tell(this, tr("No picture in this file (COVER-UNREADABLE)"));
    else
        report(store->change(*game, {{"cover", file}}));
}

void Page::makeShortcut() {
    const Game *game = store->game(shown);
    if (!game)
        return;
    const QString folder =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/applications";
    QSaveFile file(folder + "/synaelle-launcher." + game->id + ".desktop");
    const QByteArray text = shortcutText(*game, QCoreApplication::applicationFilePath()).toUtf8();
    const bool saved = QDir().mkpath(folder) && file.open(QIODevice::WriteOnly) &&
                       file.write(text) == text.size() && file.commit();
    tell(this, saved ? tr("%1 is in the application menu").arg(game->title)
                     : tr("The shortcut cannot be saved (SHORTCUT-NOT-WRITTEN)"));
}

void Page::report(ListProblem problem) {
    if (problem != ListProblem::None)
        tell(this, explained(problem));
}
