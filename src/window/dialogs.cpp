// SPDX-License-Identifier: MIT
// The smaller windows, see dialogs.h.

#include "window/dialogs.h"

#include "window/controls.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QFileDialog>
#include <QHash>
#include <QLocale>
#include <QMenu>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <filesystem>
#include <sys/stat.h>

namespace {

class Box : public QDialog {
public:
    Box(QWidget *parent, const QString &title, int width) : QDialog(parent) {
        setWindowTitle(title);
        setMinimumWidth(width);
        all = new QVBoxLayout(this);
        all->setContentsMargins(22, 20, 22, 20);
        all->setSpacing(0);
    }

    QPushButton *addButtons(const QString &action, const QString &other) {
        auto *line = new QHBoxLayout;
        line->setContentsMargins(0, 18, 0, 0);
        line->addStretch();
        auto *cancel = new QPushButton(other);
        connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
        line->addWidget(cancel);
        auto *accept = new QPushButton(action);
        accept->setProperty("primary", true);
        connect(accept, &QPushButton::clicked, this, &QDialog::accept);
        line->addWidget(accept);
        all->addLayout(line);
        cancel->setAutoDefault(true);
        return accept;
    }

    QVBoxLayout *all;
};

QLabel *wrapped(const QString &text) {
    auto *label = new QLabel(text);
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    return label;
}

QString shortened(QString path) {
    if (path.startsWith(QDir::homePath() + '/'))
        path.replace(0, QDir::homePath().size(), "~");
    return path;
}

/** The space a folder takes on disk, links not followed. */
qint64 sizeOf(const QString &folder) {
    namespace fs = std::filesystem;
    qint64 bytes = 0;
    std::error_code error;
    const auto options = fs::directory_options::skip_permission_denied;
    for (fs::recursive_directory_iterator file(folder.toStdString(), options, error), end;
         !error && file != end; file.increment(error)) {
        if (QThread::currentThread()->isInterruptionRequested())
            return 0;
        struct stat info{};
        if (lstat(file->path().c_str(), &info) == 0)
            bytes += qint64(info.st_blocks) * 512;
    }
    return bytes;
}

/** A line of a list with a name, what is known about it, and room for buttons. */
QHBoxLayout *addLine(QVBoxLayout *lines, const QString &name, const QString &detail) {
    auto *row = new QFrame;
    row->setProperty("row", true);
    auto *line = new QHBoxLayout(row);
    line->setContentsMargins(0, 9, 0, 9);
    auto *names = new QVBoxLayout;
    names->setSpacing(1);
    auto *title = new ShortLabel(name);
    title->setTextFormat(Qt::PlainText);
    names->addWidget(title);
    auto *under = new ShortLabel(detail);
    under->setProperty("muted", true);
    under->setTextFormat(Qt::PlainText);
    names->addWidget(under);
    line->addLayout(names, 1);
    lines->addWidget(row);
    return line;
}

QVBoxLayout *addList(Box &box) {
    auto *inside = new QWidget;
    inside->setObjectName("scrolled");
    auto *lines = new QVBoxLayout(inside);
    lines->setContentsMargins(0, 0, 8, 0);
    lines->setSpacing(0);
    auto *area = new QScrollArea;
    area->setWidget(inside);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setMinimumHeight(340);
    box.all->addWidget(area);
    return lines;
}

QString gamesText(const QStringList &titles) {
    return titles.isEmpty() ? Store::tr("No games") : titles.join(", ");
}

void fillRunners(QComboBox *choice, Store *store, const QString &chosen) {
    for (const Proton &version : store->protons())
        choice->addItem(version.name, runnerName(version));
    // never another one in silence: it would set up the prefix its own way
    if (!chosen.isEmpty() && choice->findData(chosen) < 0)
        choice->insertItem(0, Store::tr("%1 • not installed").arg(chosen), chosen);
    choice->setCurrentIndex(qMax(0, choice->findData(chosen)));
}

/** The newest setup file of a launcher among the downloads. */
QString downloadedSetup(const LauncherKind &kind) {
    const QDir downloads(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
    for (const QFileInfo &file : downloads.entryInfoList({"*.exe"}, QDir::Files, QDir::Time)) {
        const QString name = file.fileName();
        if (name.startsWith(kind.name, Qt::CaseInsensitive) &&
            (name.contains("setup", Qt::CaseInsensitive) ||
             name.contains("install", Qt::CaseInsensitive)))
            return file.filePath();
    }
    return {};
}

} // namespace

void tell(QWidget *parent, const QString &text) {
    Box box(parent, "Synaelle Launcher", 380);
    box.all->addWidget(wrapped(text));
    auto *line = new QHBoxLayout;
    line->setContentsMargins(0, 18, 0, 0);
    line->addStretch();
    auto *close = new QPushButton(Store::tr("Close"));
    QObject::connect(close, &QPushButton::clicked, &box, &QDialog::accept);
    line->addWidget(close);
    box.all->addLayout(line);
    box.exec();
}

bool confirmed(QWidget *parent, const QString &title, const QString &text, const QString &action) {
    Box box(parent, title, 400);
    box.all->addWidget(wrapped(title + "\n\n" + text));
    box.addButtons(action, Store::tr("Cancel"))->setAutoDefault(false);
    return box.exec() == QDialog::Accepted;
}

QString addGame(QWidget *parent, Store *store, const Prefs &prefs, const QString &start) {
    Box box(parent, Store::tr("Add game"), 560);
    auto *name = new QLineEdit;
    name->setMinimumWidth(340);
    auto *file = new QLineEdit(start);
    file->setAccessibleName(Store::tr("File"));
    auto *browse = new QPushButton(Store::tr("Browse"));
    auto *fileBox = new QWidget;
    fileBox->setMinimumWidth(340);
    auto *fileLine = new QHBoxLayout(fileBox);
    fileLine->setContentsMargins(0, 0, 0, 0);
    fileLine->addWidget(file, 1);
    fileLine->addWidget(browse);

    auto *prefix = new Choice(Store::tr("Prefix"));
    prefix->setMinimumWidth(340);
    prefix->addItem(Store::tr("New"));
    for (const QString &path : winePrefixes(store->prefixFolders(prefs.prefixes)))
        prefix->addItem(shortened(path), path);
    auto *runner = new Choice(Store::tr("Proton"));
    runner->setMinimumWidth(340);
    fillRunners(runner, store,
                prefs.runner.isEmpty() ? store->collection().defaults.runner : prefs.runner);

    box.all->addWidget(new Row(Store::tr("File"), fileBox));
    box.all->addWidget(new Row(Store::tr("Name"), name));
    box.all->addWidget(new Row(Store::tr("Prefix"), prefix));
    box.all->addWidget(new Row(Store::tr("Proton"), runner));
    QLabel *problem = styledLabel({}, "bad");
    problem->setMinimumHeight(30);
    box.all->addWidget(problem);
    QPushButton *add = box.addButtons(Store::tr("Add"), Store::tr("Cancel"));

    const auto check = [&] {
        add->setEnabled(!name->text().trimmed().isEmpty() && QFileInfo(file->text()).isFile());
    };
    const auto suggest = [&] {
        // the folder says more than names such as Launcher.exe
        if (name->text().isEmpty() && !file->text().isEmpty())
            name->setText(QFileInfo(file->text()).dir().dirName());
        check();
    };
    QObject::connect(name, &QLineEdit::textChanged, &box, check);
    QObject::connect(file, &QLineEdit::textChanged, &box, check);
    QObject::connect(file, &QLineEdit::editingFinished, &box, suggest);
    QObject::connect(browse, &QPushButton::clicked, &box, [&] {
        const QString chosen = QFileDialog::getOpenFileName(
            &box, Store::tr("Add game"), QDir::homePath(),
            Store::tr("Games (*.exe *.msi *.bat *.sh *.x86_64 *.AppImage);;All files (*)"));
        if (!chosen.isEmpty()) {
            file->setText(chosen);
            suggest();
        }
    });
    suggest();
    browse->setAutoDefault(false);
    add->setDefault(true);

    QString id;
    QObject::disconnect(add, nullptr, &box, nullptr);
    QObject::connect(add, &QPushButton::clicked, &box, [&] {
        const QString title = name->text().trimmed();
        const bool windows =
            QStringList{"exe", "msi", "bat"}.contains(QFileInfo(file->text()).suffix().toLower());
        QString folder = prefix->currentData().toString();
        if (folder.isEmpty() && windows) {
            QStringList taken;
            // a prefix is only there once its game has run
            for (const Game &game : store->collection().games)
                taken << QFileInfo(game.prefix).fileName();
            taken << QDir(prefs.prefixes).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
            folder = prefs.prefixes + '/' + faugusId(title, taken);
        }
        const Added added =
            store->add({title, QFileInfo(file->text()).absoluteFilePath(), windows ? folder : "",
                        windows ? runner->currentData().toString() : "Linux-Native"});
        id = added.id;
        if (added.problem == ListProblem::None)
            box.accept();
        else
            problem->setText(explained(added.problem));
    });
    return box.exec() == QDialog::Accepted ? id : QString();
}

QString showLaunchers(QWidget *parent, Store *store, const Prefs &prefs) {
    Box box(parent, Store::tr("Add launcher"), 600);
    struct Line {
        LauncherKind kind;
        QLabel *detail;
        QPushButton *page;
        QPushButton *action;
    };
    QList<Line> lines;
    QString result;
    const auto prefixes = [&] {
        QStringList all = winePrefixes(store->prefixFolders(prefs.prefixes));
        for (const Game &game : store->collection().games) {
            if (!game.prefix.isEmpty() && !all.contains(game.prefix))
                all << game.prefix;
        }
        return all;
    };
    const auto setupState = [&](const LauncherKind &kind) {
        const ProtonDownload *download = store->protonDownload();
        if (!download)
            return Store::tr("Finish the setup in its window");
        return download->percent() < 0
                   ? Store::tr("Unpacking %1").arg(kind.runner)
                   : Store::tr("Downloading %1, %2%").arg(kind.runner).arg(download->percent());
    };
    const auto refresh = [&] {
        const QList<LauncherInstall> found = store->foundLaunchers(prefixes());
        for (const Line &line : lines) {
            const auto there = std::ranges::find(found, line.kind.id, &LauncherInstall::kind);
            const auto &listed = store->collection().launchers;
            const bool added =
                std::ranges::find(listed, line.kind.id, &Launcher::kind) != listed.end();
            const QString setup = downloadedSetup(line.kind);
            const bool installing = store->installing(line.kind.id);
            line.detail->setText(installing ? setupState(line.kind)
                                 : there != found.end()
                                     ? Store::tr("Found in %1").arg(shortened(there->prefix))
                                 : added            ? Store::tr("Added")
                                 : !setup.isEmpty() ? QFileInfo(setup).fileName()
                                                    : Store::tr("Not installed"));
            line.action->setText(there != found.end() ? Store::tr("Add")
                                 : !setup.isEmpty()   ? Store::tr("Install")
                                                      : Store::tr("Setup file"));
            line.action->setEnabled(!installing);
            line.action->setVisible(there != found.end() || !added);
            line.page->setVisible(there == found.end() && !added && !installing);
        }
    };
    for (const LauncherKind &kind : launcherKinds()) {
        QHBoxLayout *row = addLine(box.all, kind.name, {});
        Line line{kind, row->parentWidget()->findChildren<ShortLabel *>().last(),
                  new QPushButton(Store::tr("Download page")), new QPushButton};
        row->addWidget(line.page);
        row->addWidget(line.action);
        line.action->setMinimumWidth(110);
        QObject::connect(line.page, &QPushButton::clicked, &box,
                         [kind] { QDesktopServices::openUrl(kind.page); });
        QObject::connect(line.action, &QPushButton::clicked, &box, [&, kind] {
            for (const LauncherInstall &install : store->foundLaunchers(prefixes())) {
                if (install.kind != kind.id)
                    continue;
                const ListProblem problem = store->addLauncher(install);
                if (problem != ListProblem::None)
                    tell(&box, explained(problem));
                return;
            }
            QString setup = downloadedSetup(kind);
            if (setup.isEmpty())
                setup = QFileDialog::getOpenFileName(
                    &box, Store::tr("Setup file of %1").arg(kind.name), QDir::homePath(),
                    Store::tr("Windows programs (*.exe)"));
            if (setup.isEmpty())
                return;
            // a folder of its own, never one that is already in use
            QString folder = prefs.prefixes + '/' + kind.id;
            for (int number = 2; QFileInfo::exists(folder + "/drive_c"); ++number)
                folder = prefs.prefixes + '/' + kind.id + '-' + QString::number(number);
            store->installLauncher(kind, setup, folder);
            refresh();
        });
        lines << line;
    }
    auto *end = new QHBoxLayout;
    end->setContentsMargins(0, 18, 0, 0);
    end->addStretch();
    auto *close = new QPushButton(Store::tr("Close"));
    QObject::connect(close, &QPushButton::clicked, &box, &QDialog::reject);
    end->addWidget(close);
    box.all->addLayout(end);

    // a setup file can arrive in the downloads while this is open
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &box, refresh);
    timer.start(2000);
    QObject::connect(store, &Store::downloadChanged, &box, refresh);
    QObject::connect(store, &Store::launcherAdded, &box, [&](const QString &id) {
        result = id;
        box.accept();
    });
    refresh();
    box.exec();
    return result;
}

void showPrefixes(QWidget *parent, Store *store, const Prefs &prefs) {
    Box box(parent, Store::tr("Prefixes"), 640);
    QVBoxLayout *lines = addList(box);
    QList<QPair<QString, QPointer<QLabel>>> sizes;
    for (const QString &path : winePrefixes(store->prefixFolders(prefs.prefixes))) {
        QStringList titles;
        Game any;
        for (const Game &game : store->collection().games) {
            if (game.prefix == path || game.prefix.startsWith(path + '/')) {
                titles << game.title;
                any = game;
            }
        }
        any.id.clear();
        any.prefix = path;
        if (any.runner.isEmpty())
            any.runner = prefs.runner;

        QHBoxLayout *line = addLine(lines, shortened(path), gamesText(titles));
        QLabel *size = styledLabel(Store::tr("…"), "muted");
        line->addWidget(size);
        sizes << QPair(path, QPointer<QLabel>(size));
        auto *tools = new QPushButton(Store::tr("Tools"));
        line->addWidget(tools);
        QObject::connect(tools, &QPushButton::clicked, &box, [&box, tools, store, any] {
            QMenu menu(&box);
            for (const auto &[name, command] :
                 {QPair("Winetricks", "winetricks"), QPair("winecfg", "winecfg"),
                  QPair("Regedit", "regedit")}) {
                menu.addAction(name, &box, [&box, store, any, command = command] {
                    // umu would fetch a Proton of its own choice
                    if (store->protonPath(any).isEmpty())
                        tell(&box, Store::tr("Its Proton is not installed (TOOL-NO-PROTON)"));
                    else
                        store->runTool(any, {command});
                });
            }
            menu.exec(tools->mapToGlobal(QPoint(0, tools->height() + 4)));
        });
        QToolButton *open = iconButton("folder-open", Store::tr("Open folder"));
        QObject::connect(open, &QToolButton::clicked, &box,
                         [path] { QDesktopServices::openUrl(QUrl::fromLocalFile(path)); });
        line->addWidget(open);
        QToolButton *bin = iconButton("trash-2", Store::tr("Move to trash"));
        QObject::connect(bin, &QToolButton::clicked, &box, [&box, line, path, titles] {
            if (prefixInUse(path)) {
                tell(&box, Store::tr("Close the game that uses it first (PREFIX-IN-USE)"));
                return;
            }
            const QString lost = titles.isEmpty()
                                     ? Store::tr("Its files and saves go to the trash.")
                                     : Store::tr("Its files and saves go to the trash. Used by %1.")
                                           .arg(titles.join(", "));
            if (!confirmed(&box, Store::tr("Move %1 to the trash?").arg(shortened(path)), lost,
                           Store::tr("Move to trash")))
                return;
            if (QFile::moveToTrash(path))
                line->parentWidget()->hide();
            else
                tell(&box, Store::tr("The prefix cannot be moved (PREFIX-NOT-TRASHED)"));
        });
        line->addWidget(bin);
    }
    if (sizes.isEmpty())
        lines->addWidget(styledLabel(Store::tr("No prefixes"), "muted"));
    lines->addStretch();

    // some hold hundreds of gigabytes, so counting never holds up the window
    QStringList paths;
    for (const auto &[path, label] : sizes)
        paths << path;
    QThread *counting = QThread::create([paths, sizes] {
        for (qsizetype i = 0; i < paths.size(); ++i) {
            const qint64 bytes = sizeOf(paths[i]);
            if (QThread::currentThread()->isInterruptionRequested())
                return;
            QMetaObject::invokeMethod(qApp, [label = sizes[i].second, bytes] {
                if (label)
                    label->setText(QLocale(QLocale::English).formattedDataSize(bytes, 1));
            });
        }
    });
    counting->start();
    box.exec();
    counting->requestInterruption();
    counting->wait();
    delete counting;
}

void showProton(QWidget *parent, Store *store) {
    Box box(parent, "Proton", 560);
    QVBoxLayout *lines = addList(box);
    const QList<Proton> versions = store->protons();
    for (const Proton &version : versions) {
        QStringList titles;
        for (const Game &game : store->collection().games) {
            if (store->protonPath(game) == version.path)
                titles << game.title;
        }
        QHBoxLayout *line = addLine(lines, version.name,
                                    version.version + (version.system ? " • pacman" : "") + " • " +
                                        gamesText(titles));
        QToolButton *open = iconButton("folder-open", Store::tr("Open folder"));
        QObject::connect(open, &QToolButton::clicked, &box, [path = version.path] {
            QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        });
        line->addWidget(open);
        if (version.system)
            continue;
        QToolButton *bin = iconButton("trash-2", Store::tr("Move to trash"));
        QObject::connect(bin, &QToolButton::clicked, &box, [&box, line, version, titles] {
            if (folderInUse(version.path)) {
                tell(&box, Store::tr("Close the games that use it first (PROTON-IN-USE)"));
                return;
            }
            const QString lost = titles.isEmpty()
                                     ? Store::tr("No game here uses it, Steam games may.")
                                     : Store::tr("Used by %1.").arg(titles.join(", "));
            if (!confirmed(&box, Store::tr("Move %1 to the trash?").arg(version.name), lost,
                           Store::tr("Move to trash")))
                return;
            if (QFile::moveToTrash(version.path))
                line->parentWidget()->hide();
            else
                tell(&box, Store::tr("This Proton cannot be moved (PROTON-NOT-TRASHED)"));
        });
        line->addWidget(bin);
    }
    if (versions.isEmpty())
        lines->addWidget(styledLabel(Store::tr("No Proton installed"), "muted"));
    lines->addStretch();
    QPushButton *more = box.addButtons(Store::tr("Download"), Store::tr("Close"));
    more->setAutoDefault(false);
    if (box.exec() == QDialog::Accepted) {
        showReleases(parent, store);
        showProton(parent, store);
    }
}

void showReleases(QWidget *parent, Store *store) {
    Box box(parent, Store::tr("Download Proton"), 560);
    QStringList names;
    for (const ProtonMaker &maker : protonMakers())
        names << maker.name;
    auto *makers = new Segments(Store::tr("Made by"), names);
    box.all->addWidget(makers);
    box.all->addSpacing(8);
    QVBoxLayout *lines = addList(box);

    ProtonMaker maker;
    QHash<QString, QList<ProtonRelease>> known;
    // the button of each version, by the folder it replaces and its name
    QHash<QString, QPointer<QPushButton>> buttons;
    const auto keyOf = [](const QString &latest, const QString &version) {
        return latest + '/' + version;
    };

    const auto refresh = [&] {
        const ProtonDownload *download = store->protonDownload();
        const QString current =
            download ? keyOf(download->latest(), download->release().version) : QString();
        const QList<Proton> installed = store->protons();
        for (auto each = buttons.begin(); each != buttons.end(); ++each) {
            QPushButton *button = each.value();
            if (!button)
                continue;
            const QString latest = each.key().section('/', 0, 0);
            const QString version = each.key().section('/', 1);
            bool there = false;
            bool older = false;
            for (const Proton &proton : installed) {
                const bool same = proton.version == version;
                if (latest.isEmpty()) {
                    // the changing folder does not count as having this version for good
                    there = there || (same && !proton.system && !proton.name.endsWith("Latest"));
                } else if (proton.name == latest) {
                    there = same;
                    older = !same;
                }
            }
            const bool now = each.key() == current;
            button->setText(now && download->percent() < 0 ? Store::tr("Unpacking")
                            : now   ? Store::tr("Cancel %1%").arg(download->percent())
                            : there ? Store::tr("Installed")
                            : older ? Store::tr("Update")
                                    : Store::tr("Download"));
            button->setEnabled(now || (!there && !download));
        }
    };

    const auto show = [&] {
        while (QLayoutItem *item = lines->takeAt(0)) {
            delete item->widget();
            delete item;
        }
        buttons.clear();
        if (!known.contains(maker.name)) {
            lines->addWidget(styledLabel(Store::tr("Loading"), "muted"));
            lines->addStretch();
            return;
        }
        const QList<ProtonRelease> releases = known.value(maker.name);
        const auto add = [&](const ProtonRelease &release, const QString &latest) {
            const QString size = QLocale(QLocale::English).formattedDataSize(release.bytes, 0);
            QHBoxLayout *line = addLine(lines, latest.isEmpty() ? release.version : latest,
                                        latest.isEmpty() ? size : release.version + " • " + size);
            auto *button = new QPushButton;
            button->setMinimumWidth(130);
            QObject::connect(button, &QPushButton::clicked, &box, [store, release, latest] {
                if (store->protonDownload())
                    store->protonDownload()->cancel();
                else
                    store->downloadProton(release, latest);
            });
            line->addWidget(button);
            buttons.insert(keyOf(latest, release.version), button);
        };
        if (releases.isEmpty())
            lines->addWidget(
                styledLabel(Store::tr("The list cannot be loaded (PROTON-LIST)"), "bad"));
        else
            add(releases.first(), maker.latest);
        for (const ProtonRelease &release : releases)
            add(release, {});
        lines->addStretch();
        refresh();
    };

    const auto choose = [&](int index) {
        maker = protonMakers()[index];
        show();
        if (known.value(maker.name).isEmpty()) {
            known.remove(maker.name);
            show();
            store->readReleasesOf(maker);
        }
    };
    QObject::connect(makers, &Segments::picked, &box, choose);
    QObject::connect(store, &Store::releasesRead, &box,
                     [&](const QString &name, const QList<ProtonRelease> &releases) {
                         known.insert(name, releases);
                         if (name == maker.name)
                             show();
                     });
    QObject::connect(store, &Store::downloadChanged, &box, refresh);
    makers->pick(0);
    choose(0);
    box.exec();
}

void showSettings(QWidget *parent, Store *store, Prefs prefs,
                  const std::function<void(const Prefs &)> &apply) {
    Box box(parent, Store::tr("Settings"), 560);
    static const QStringList THEMES = {"dark", "black", "light"};
    auto *theme = new Segments(Store::tr("Theme"),
                               {Store::tr("Dark"), Store::tr("Black"), Store::tr("Light")});
    theme->setFixedWidth(260);
    theme->pick(int(THEMES.indexOf(prefs.theme)));
    QObject::connect(theme, &Segments::picked, &box, [&](int index) {
        prefs.theme = THEMES[index];
        apply(prefs);
        refreshIcons(&box);
    });
    box.all->addWidget(new Row(Store::tr("Theme"), theme));

    auto *folder = new QPushButton(shortened(prefs.prefixes));
    folder->setMinimumWidth(260);
    QObject::connect(folder, &QPushButton::clicked, &box, [&] {
        QDir().mkpath(prefs.prefixes);
        const QString chosen =
            QFileDialog::getExistingDirectory(&box, Store::tr("New prefixes"), prefs.prefixes);
        if (chosen.isEmpty())
            return;
        prefs.prefixes = chosen;
        folder->setText(shortened(chosen));
        apply(prefs);
    });
    box.all->addWidget(new Row(Store::tr("New prefixes"), folder));

    auto *runner = new Choice(Store::tr("Proton for new games"));
    runner->setMinimumWidth(260);
    fillRunners(runner, store,
                prefs.runner.isEmpty() ? store->collection().defaults.runner : prefs.runner);
    QObject::connect(runner, &QComboBox::activated, &box, [&] {
        prefs.runner = runner->currentData().toString();
        apply(prefs);
    });
    box.all->addWidget(new Row(Store::tr("Proton for new games"), runner));

    auto *covers = new Switch(Store::tr("Covers"));
    covers->setChecked(prefs.covers);
    QObject::connect(covers, &Switch::clicked, &box, [&](bool on) {
        prefs.covers = on;
        apply(prefs);
    });
    box.all->addWidget(new Row(Store::tr("Covers"), covers));

    auto *tray = new Switch(Store::tr("Tray icon"));
    tray->setChecked(prefs.tray);
    QObject::connect(tray, &Switch::clicked, &box, [&](bool on) {
        prefs.tray = on;
        apply(prefs);
    });
    box.all->addWidget(new Row(Store::tr("Tray icon"), tray));
    box.exec();
}
