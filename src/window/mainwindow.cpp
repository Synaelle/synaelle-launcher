// The main window, see mainwindow.h.

#include "window/mainwindow.h"

#include "window/controls.h"
#include "window/dialogs.h"
#include "window/gamelist.h"
#include "window/look.h"
#include "window/page.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDragEnterEvent>
#include <QFileInfo>
#include <QKeyEvent>
#include <QMenu>
#include <QMimeData>
#include <QPushButton>
#include <QShortcut>
#include <QSystemTrayIcon>
#include <QUrl>
#include <QVBoxLayout>

#include <utility>

MainWindow::MainWindow(Store *store, Prefs prefs) : store(store), prefs(std::move(prefs)) {
    setWindowTitle("Synaelle Launcher");
    setMinimumSize(760, 520);
    resize(1240, 800);
    restoreGeometry(this->prefs.geometry);
    setAcceptDrops(true);

    auto *all = new QHBoxLayout(this);
    all->setContentsMargins(0, 0, 0, 0);
    all->setSpacing(0);
    all->addWidget(side());
    page = new Page(store);
    page->setCovers(this->prefs.covers);
    all->addWidget(page, 1);

    connect(page, &Page::globalWanted, this, &MainWindow::openGlobal);
    connect(store, &Store::reloaded, this, [this] {
        fill();
        // a game can be gone from its list by now
        const QList<Game> games = this->store->games(source, {});
        if (page->key().isEmpty() || this->store->game(page->key()))
            page->open(page->key());
        else if (!games.isEmpty())
            openGame(games.first().profileKey());
        else
            openGlobal();
    });
    connect(store, &Store::optionsChanged, this, &MainWindow::fill);
    connect(store, &Store::runningChanged, this, &MainWindow::fill);
    // after the lists are read, so the message never hides an empty window
    connect(
        store, &Store::failed, this, [this](const QString &message) { tell(this, message); },
        Qt::QueuedConnection);
    connect(new QShortcut(QKeySequence::Find, this), &QShortcut::activated, search,
            [this] { search->setFocus(); });

    store->reload();
    const QList<Game> games = store->games(source, {});
    if (!games.isEmpty())
        openGame(games.first().profileKey());
    else
        openGlobal();
    list->setFocus();
    showTray();
}

QWidget *MainWindow::side() {
    auto *box = new QWidget;
    box->setObjectName("side");
    box->setAttribute(Qt::WA_StyledBackground);
    box->setFixedWidth(300);
    auto *all = new QVBoxLayout(box);
    all->setContentsMargins(0, 0, 1, 0);
    all->setSpacing(0);

    auto *top = new QVBoxLayout;
    top->setContentsMargins(14, 14, 14, 10);
    top->setSpacing(10);
    sources = new Segments(tr("Source"), {tr("Games"), "Steam"});
    connect(sources, &Segments::picked, this, [this](int index) {
        source = Source(index);
        search->clear();
        fill();
        const QList<Game> games = store->games(source, {});
        if (store->game(chosen[index]))
            openGame(chosen[index]);
        else if (!games.isEmpty())
            openGame(games.first().profileKey());
    });
    sources->pick(0);
    top->addWidget(sources);
    auto *line = new QHBoxLayout;
    line->setSpacing(6);
    search = new QLineEdit;
    search->setPlaceholderText(tr("Search"));
    search->setAccessibleName(tr("Search"));
    search->setTextMargins(26, 0, 0, 0);
    searchIcon = new QLabel(search);
    searchIcon->setPixmap(lucide("search", colors().textMuted));
    searchIcon->setAttribute(Qt::WA_TransparentForMouseEvents);
    searchIcon->move(11, 10);
    search->installEventFilter(this);
    connect(search, &QLineEdit::textChanged, this, [this] {
        fill();
        // the first match is ready for Enter
        const QList<Game> games = store->games(source, search->text());
        if (!search->text().isEmpty() && !games.isEmpty() && list->chosen().isEmpty())
            openGame(games.first().profileKey());
    });
    line->addWidget(search, 1);
    QToolButton *plus = iconButton("plus", tr("Add game"));
    connect(plus, &QToolButton::clicked, this, [this] { add(); });
    line->addWidget(plus);
    top->addLayout(line);
    all->addLayout(top);

    auto *middle = new QHBoxLayout;
    middle->setContentsMargins(8, 0, 4, 0);
    list = new GameList;
    connect(list, &GameList::picked, this, &MainWindow::openGame);
    connect(list, &GameList::played, this, [this](const QString &key) {
        const Game *game = store->game(key);
        if (game && !store->running(key))
            store->play(*game);
    });
    middle->addWidget(list);
    all->addLayout(middle, 1);

    auto *places = new QFrame;
    places->setObjectName("places");
    auto *rows = new QVBoxLayout(places);
    rows->setContentsMargins(8, 8, 8, 8);
    rows->setSpacing(0);
    const auto place = [&](const QString &icon, const QString &name, auto open) {
        auto *made = new QPushButton("  " + name);
        made->setProperty("place", true);
        made->setProperty("lucide", icon);
        made->setIconSize({18, 18});
        made->setIcon(lucide(icon, colors().textMuted));
        connect(made, &QPushButton::clicked, this, open);
        rows->addWidget(made);
        return made;
    };
    global = place("globe", tr("Global profile"), [this] { openGlobal(); });
    global->setCheckable(true);
    place("folder", tr("Prefixes"), [this] { showPrefixes(this, this->store, this->prefs); });
    place("flask-conical", "Proton", [this] {
        showProton(this, this->store);
        page->open(page->key());
    });
    place("settings", tr("Settings"), [this] {
        showSettings(this, this->store, this->prefs,
                     [this](const Prefs &next) { applyPrefs(next); });
    });
    all->addWidget(places);
    return box;
}

void MainWindow::fill() {
    QList<GameLine> lines;
    for (const Game &game : store->games(source, search->text())) {
        const QString key = game.profileKey();
        GameLine line{key, game.title, {}, game.icon, false};
        const Profile options = store->options(key);
        QStringList facts;
        if (store->running(key)) {
            facts << tr("Running");
        } else if (game.source == Source::Faugus && !QFileInfo::exists(game.path)) {
            facts << tr("File missing");
            line.bad = true;
        } else {
            if (const QString time = playedTime(game); !time.isEmpty())
                facts << time;
            if (options.fpsLimit > 0)
                facts << tr("%1 FPS").arg(options.fpsLimit);
            if (options.overlay)
                facts << "MangoHud";
            if (facts.isEmpty())
                facts << (game.lastPlayed.isValid() ? playedDay(game) : tr("Not played"));
        }
        line.detail = facts.join(" • ");
        lines << line;
    }
    list->show(lines, page ? page->key() : QString());
}

void MainWindow::openGame(const QString &key) {
    if (!store->game(key))
        return;
    chosen[int(source)] = key;
    page->open(key);
    global->setChecked(false);
    if (list->chosen() != key)
        fill();
}

void MainWindow::openGlobal() {
    page->open({});
    global->setChecked(true);
    fill();
}

void MainWindow::add(const QString &file) {
    const QString id = addGame(this, store, prefs, file);
    if (id.isEmpty())
        return;
    source = Source::Faugus;
    sources->pick(0);
    search->clear();
    // its options can be under another name than its id
    for (const Game &game : store->games(source, {})) {
        if (game.id == id)
            openGame(game.profileKey());
    }
}

void MainWindow::applyPrefs(const Prefs &next) {
    const bool recolor = next.theme != prefs.theme;
    const bool covers = next.covers != prefs.covers;
    const QByteArray geometry = prefs.geometry;
    prefs = next;
    prefs.geometry = geometry;
    prefs.save();
    if (recolor) {
        applyLook(prefs.theme);
        refreshIcons(this);
        searchIcon->setPixmap(lucide("search", colors().textMuted));
        fill();
        page->refresh();
    }
    if (covers)
        page->setCovers(prefs.covers);
    showTray();
}

void MainWindow::showTray() {
    if (!prefs.tray || !QSystemTrayIcon::isSystemTrayAvailable()) {
        delete tray;
        tray = nullptr;
        QApplication::setQuitOnLastWindowClosed(true);
        return;
    }
    if (tray)
        return;
    tray = new QSystemTrayIcon(windowIcon(), this);
    tray->setToolTip("Synaelle Launcher");
    auto *menu = new QMenu(this);
    const auto open = [this] {
        show();
        raise();
        activateWindow();
    };
    menu->addAction(tr("Open"), this, open);
    menu->addAction(tr("Quit"), qApp, &QApplication::quit);
    tray->setContextMenu(menu);
    connect(tray, &QSystemTrayIcon::activated, this, [open](QSystemTrayIcon::ActivationReason why) {
        if (why == QSystemTrayIcon::Trigger)
            open();
    });
    tray->show();
    QApplication::setQuitOnLastWindowClosed(false);
}

bool MainWindow::event(QEvent *event) {
    // Faugus or Steam may have changed their lists while another window was in front
    if (event->type() == QEvent::WindowActivate && isVisible() &&
        !QApplication::activeModalWidget())
        store->reload();
    return QWidget::event(event);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event) {
    if (watched == search && event->type() == QEvent::KeyPress) {
        switch (static_cast<QKeyEvent *>(event)->key()) {
        case Qt::Key_Down:
            list->step(1);
            return true;
        case Qt::Key_Up:
            list->step(-1);
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter:
            if (const Game *game = store->game(list->chosen());
                game && !store->running(game->profileKey()))
                store->play(*game);
            return true;
        case Qt::Key_Escape:
            search->clear();
            return true;
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void MainWindow::closeEvent(QCloseEvent *event) {
    prefs.geometry = saveGeometry();
    prefs.save();
    QWidget::closeEvent(event);
}

void MainWindow::dragEnterEvent(QDragEnterEvent *event) {
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void MainWindow::dropEvent(QDropEvent *event) {
    const QList<QUrl> files = event->mimeData()->urls();
    if (!files.isEmpty() && files.first().isLocalFile())
        add(files.first().toLocalFile());
}
