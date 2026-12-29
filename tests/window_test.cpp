// SPDX-License-Identifier: MIT
// The real window with lists of its own: what is clicked must reach the
// files soverlay and Faugus read, and nothing else.

#include "window/controls.h"
#include "window/gamelist.h"
#include "window/look.h"
#include "window/mainwindow.h"
#include "window/options.h"
#include "window/page.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class WindowTest : public QObject {
    Q_OBJECT

    std::unique_ptr<QTemporaryDir> home;
    std::unique_ptr<Store> store;
    std::unique_ptr<MainWindow> window;
    Folders folders;

    QString write(const QString &name, const QByteArray &bytes) {
        const QString path = home->filePath(name);
        QDir().mkpath(QFileInfo(path).path());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size())
            qFatal("could not write %s", qPrintable(path));
        return path;
    }

    Profile saved(const std::string &key) { return loadProfile(folders, key).value().profile; }

    QAbstractButton *button(const QString &text) {
        for (auto *each : window->findChildren<QPushButton *>()) {
            if (each->isVisible() &&
                (each->text().trimmed() == text || each->accessibleName() == text))
                return each;
        }
        qFatal("no button %s", qPrintable(text));
    }

    template <typename Control> Control *control(const QString &name) {
        for (auto *each : window->findChildren<Control *>()) {
            if (each->accessibleName() == name)
                return each;
        }
        qFatal("no control %s", qPrintable(name));
    }

    void typeInto(const QString &name, const QString &text) {
        auto *field = control<QLineEdit>(name);
        field->setFocus();
        field->selectAll();
        QTest::keyClicks(field, text);
        QTest::keyClick(field, Qt::Key_Return);
    }

    void choose(const QString &title) {
        auto *list = window->findChild<GameList *>();
        for (int row = 0; row < list->model()->rowCount(); ++row) {
            const QModelIndex index = list->model()->index(row, 0);
            if (index.data().toString() == title)
                list->setCurrentIndex(index);
        }
        QCOMPARE(window->findChild<Page *>()->accessibleName(), title);
    }

private slots:
    void init() {
        home = std::make_unique<QTemporaryDir>();
        qputenv("XDG_CONFIG_HOME", home->filePath("config").toUtf8());
        const QByteArray exe = write("one.exe", "").toUtf8();
        write("data/faugus-launcher/games.json",
              R"([{"gameid": "one", "title": "One", "path": ")" + exe +
                  R"(", "prefix": "/p", "runner": "GE", "last_played": "2026-12-01T10:00:00.000"},
                  {"gameid": "two", "title": "Two", "path": "/gone.exe", "prefix": "/p",
                   "runner": "GE", "wayland": true}])");
        write("data/Steam/compatibilitytools.d/GE/proton", "PROTON_ENABLE_WAYLAND");
        write("data/Steam/steamapps/appmanifest_4150720.acf",
              "\"AppState\" { \"appid\" \"4150720\" \"name\" \"Pukey\" \"installdir\" \"P\" }");
        QDir().mkpath(home->filePath("proc"));
        const Places places{home->filePath("data"), home->filePath("config"), home->path(),
                            home->filePath("proc")};
        folders = {home->filePath("profiles").toStdString(), home->filePath("hud").toStdString(),
                   home->filePath("logs").toStdString()};
        applyLook("dark");
        store = std::make_unique<Store>(places, folders, home->filePath("sessions"));
        window = std::make_unique<MainWindow>(store.get(), Prefs::load());
        window->show();
        QVERIFY(QTest::qWaitForWindowExposed(window.get()));
    }

    void cleanup() {
        window.reset();
        store.reset();
    }

    void givesEveryGameItsOwnOptions() {
        QVERIFY(QFile::exists(home->filePath("profiles/one.conf")));
        QVERIFY(saved("two").wayland);
        QVERIFY(!saved("one").wayland);
        QVERIFY(QFile::exists(home->filePath("profiles/steam-4150720.conf")));
    }

    void savesWhatIsTyped() {
        choose("One");
        typeInto("FPS limit", "90");
        QCOMPARE(saved("one").fpsLimit, 90);
        QCOMPARE(saved("two").fpsLimit, 0);
        QCOMPARE(saved(GLOBAL_KEY).fpsLimit, 0);
        typeInto("Variables", "A=1 nonsense B='two words'");
        QVERIFY(saved("one").variables == (std::vector<std::string>{"A=1", "B=two words"}));
        typeInto("FPS limit", "0");
        QCOMPARE(control<QLineEdit>("FPS limit")->text(), "");
    }

    void copiesFromGlobalAndBack() {
        choose("One");
        typeInto("FPS limit", "90");
        control<Switch>("Fast cores only")->click();
        QCOMPARE(saved("one").fastCores, true);
        button("Copy from Global")->click();
        QCOMPARE(saved("one").fpsLimit, 0);
        // it belongs to the game and stays
        QCOMPARE(saved("one").fastCores, true);
        button("Undo copy")->click();
        QCOMPARE(saved("one").fpsLimit, 90);
        // the arrow beside one option puts back only that one
        for (auto *row : window->findChildren<Row *>()) {
            if (row->undo->isVisible())
                row->undo->click();
        }
        QCOMPARE(saved("one").fpsLimit, 0);
    }

    void undoesOnlyTheCopy() {
        choose("One");
        typeInto("FPS limit", "90");
        typeInto("Arguments", "-old");
        button("Copy from Global")->click();
        QCOMPARE(saved("one").fpsLimit, 0);
        // typed and left without Enter: the click on the button ends it
        auto *field = control<QLineEdit>("Arguments");
        field->setFocus();
        QTest::keyClicks(field, "-new");
        QTest::mouseClick(button("Undo copy"), Qt::LeftButton);
        QCOMPARE(saved("one").fpsLimit, 90);
        QCOMPARE(saved("one").arguments, "-new");
    }

    void clearsTheLimit() {
        choose("One");
        typeInto("FPS limit", "90");
        auto *field = control<QLineEdit>("FPS limit");
        field->setFocus();
        field->selectAll();
        QTest::keyClick(field, Qt::Key_Backspace);
        QTest::keyClick(field, Qt::Key_Return);
        QCOMPARE(saved("one").fpsLimit, 0);
    }

    void leavesAGameThatIsGone() {
        choose("One");
        QCOMPARE(store->remove(*store->game("one")), ListProblem::None);
        QCOMPARE(window->findChild<Page *>()->accessibleName(), "Two");
        QCOMPARE(store->remove(*store->game("two")), ListProblem::None);
        QCOMPARE(window->findChild<Page *>()->key(), "");
        typeInto("FPS limit", "30");
        QCOMPARE(saved(GLOBAL_KEY).fpsLimit, 30);
        QCOMPARE(saved("one").fpsLimit, 0);
    }

    void keepsAGameCalledGlobalApart() {
        QCOMPARE(store->add({"Global", home->filePath("one.exe"), "/p", "GE"}).id, "global");
        choose("Global");
        typeInto("FPS limit", "45");
        QCOMPARE(saved("own:global").fpsLimit, 45);
        QCOMPARE(saved(GLOBAL_KEY).fpsLimit, 0);
    }

    void keepsTheIconWhenFaugusIsOpen() {
        QImage picture(8, 8, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QCOMPARE(store->setIcon(*store->game("one"), picture), ListProblem::None);
        const QString icon = store->game("one")->icon;
        write("proc/9/cmdline", QByteArray("python3\0-m\0faugus.launcher\0", 28));
        picture.fill(Qt::blue);
        QCOMPARE(store->setIcon(*store->game("one"), picture), ListProblem::FaugusRunning);
        QCOMPARE(QImage(icon).pixelColor(0, 0), QColor(Qt::red));
    }

    void saysALastingProblemOnce() {
        write("data/faugus-launcher/games.json", "[{");
        // the window's own answer is a message box, which would wait for a person
        disconnect(store.get(), &Store::failed, window.get(), nullptr);
        QSignalSpy failed(store.get(), &Store::failed);
        store->reload();
        store->reload();
        QCOMPARE(failed.size(), 1);
    }

    void quitsDuringADownload() {
        store->downloadProton({"x", QUrl("http://127.0.0.1:9/x"), QUrl("http://127.0.0.1:9/s"), 1},
                              {});
        QVERIFY(store->protonDownload());
        window.reset();
        store.reset();
        QCOMPARE(QDir(home->filePath("data/Steam/compatibilitytools.d"))
                     .entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot),
                 QStringList{"GE"});
    }

    void changesTheGlobalProfileAlone() {
        button("Global profile")->click();
        typeInto("FPS limit", "60");
        QCOMPARE(saved(GLOBAL_KEY).fpsLimit, 60);
        QCOMPARE(saved("one").fpsLimit, 0);
        QVERIFY(!control<Switch>("Fast cores only")->isVisible());
        choose("One");
        QVERIFY(button("Copy from Global")->isVisible());
    }

    void showsOnlyWhatTheProtonKnows() {
        choose("One");
        QVERIFY(control<Switch>("Wayland")->isVisible());
        QVERIFY(!control<Switch>("HDR")->isVisible());
        QVERIFY(!control<Switch>("DLSS upgrade")->isVisible());
    }

    void saysWhyAGameCannotStart() {
        choose("Two");
        QVERIFY(!button("Play")->isEnabled());
        choose("One");
        QVERIFY(button("Play")->isEnabled());
    }

    void keepsSteamApart() {
        auto *list = window->findChild<GameList *>();
        QCOMPARE(list->model()->rowCount(), 2);
        button("Steam")->click();
        QCOMPARE(list->model()->rowCount(), 1);
        choose("Pukey");
        typeInto("Search", "nothing like it");
        QCOMPARE(list->model()->rowCount(), 0);
    }

    void showsALauncherWithItsGames() {
        const QString client = "wine/drive_c/Program Files (x86)/Battle.net/";
        write(client + "Battle.net.exe", "");
        write(client + "Battle.net Launcher.exe", "");
        write("wine/drive_c/users/me/AppData/Roaming/Battle.net/Battle.net.config",
              R"({"Games": {"wowf": {"LastPlayed": "1795703467"}}})");
        const QList<LauncherInstall> found = store->foundLaunchers({home->filePath("wine")});
        QCOMPARE(found.size(), 1);
        write("data/Steam/compatibilitytools.d/Proton-GE Latest/proton", "");
        QCOMPARE(store->addLauncher(found.first()), ListProblem::None);
        QVERIFY(store->foundLaunchers({home->filePath("wine")}).isEmpty());
        QCOMPARE(store->game("battlenet")->runner, "Proton-GE Latest");

        button("Battle.net")->click();
        auto *list = window->findChild<GameList *>();
        QCOMPARE(list->model()->rowCount(), 2);
        // the launcher itself comes first
        QCOMPARE(list->model()->index(0, 0).data().toString(), "Battle.net");
        choose("World of Warcraft: Forever");
        QVERIFY(button("Open Battle.net")->isEnabled());
        typeInto("FPS limit", "100");
        QCOMPARE(saved("battlenet:wowf").fpsLimit, 100);
        QCOMPARE(saved("battlenet").fpsLimit, 0);

        QCOMPARE(store->remove(*store->game("battlenet")), ListProblem::None);
        QCOMPARE(list->model()->rowCount(), 2);
        QCOMPARE(window->findChild<Page *>()->accessibleName(), "One");
    }

    void installsALauncher() {
        write("data/Steam/compatibilitytools.d/DW-Proton Latest/proton", "");
        const QString prefix = home->filePath("new/hoyoplay");
        // what the setup of the launcher leaves, made by a stand-in for umu
        const QString umu = write(
            "bin/umu-run", "#!/bin/sh\ncd \"$WINEPREFIX\"\n"
                           "mkdir -p 'drive_c/Program Files/HoYoPlay'\n"
                           ": > 'drive_c/Program Files/HoYoPlay/launcher.exe'\n"
                           "printf '%s\\n' '[Software\\\\Cognosphere\\\\HYP\\\\1_0] 1' "
                           "'\"InstallPath\"=\"C:\\\\Program Files\\\\HoYoPlay\"' > user.reg\n"
                           "echo \"$PROTONPATH $1\" > ../seen\n");
        QFile::setPermissions(umu, QFile::permissions(umu) | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", home->filePath("bin").toUtf8() + ':' + path);
        QSignalSpy added(store.get(), &Store::launcherAdded);
        store->installLauncher(launcherKinds().first(), "/setup.exe", prefix);
        QVERIFY(store->installing("hoyoplay"));
        QVERIFY(added.wait(8000));
        qputenv("PATH", path);
        QVERIFY(!store->installing("hoyoplay"));
        QCOMPARE(added[0][0].toString(), "hoyoplay");
        QCOMPARE(store->game("hoyoplay")->prefix, prefix);
        QCOMPARE(store->game("hoyoplay")->runner, "DW-Proton Latest");
        QFile seen(home->filePath("new/seen"));
        QVERIFY(seen.open(QIODevice::ReadOnly));
        QVERIFY(seen.readAll().contains("DW-Proton Latest /setup.exe"));
    }

    void givesUpOnASetupThatWasClosed() {
        write("data/Steam/compatibilitytools.d/DW-Proton Latest/proton", "");
        const QString umu = write("bin/umu-run", "#!/bin/sh\nexit 0\n");
        QFile::setPermissions(umu, QFile::permissions(umu) | QFile::ExeOwner);
        const QByteArray path = qgetenv("PATH");
        qputenv("PATH", home->filePath("bin").toUtf8() + ':' + path);
        store->installLauncher(launcherKinds().first(), "/setup.exe", home->filePath("new/hoyo"));
        qputenv("PATH", path);
        QVERIFY(store->installing("hoyoplay"));
        QTRY_VERIFY_WITH_TIMEOUT(!store->installing("hoyoplay"), 25000);
    }

    void addsAndRemovesInTheFaugusList() {
        button("Global profile")->click();
        typeInto("FPS limit", "60");
        const Added added = store->add({"New One", home->filePath("one.exe"), "/p", "GE"});
        QCOMPARE(added.id, "new-one");
        QCOMPARE(saved("new-one").fpsLimit, 60);
        choose("New One");
        QCOMPARE(store->remove(*store->game("new-one")), ListProblem::None);
        QVERIFY(!store->game("new-one"));

        write("proc/9/cmdline", QByteArray("python3\0-m\0faugus.launcher\0", 28));
        QCOMPARE(store->add({"Other", "/x.exe", "/p", "GE"}).problem, ListProblem::FaugusRunning);
        QCOMPARE(store->remove(*store->game("one")), ListProblem::FaugusRunning);
        QCOMPARE(store->games("games", {}).size(), 2);
    }

    void staysWholeInASmallWindow() {
        choose("One");
        typeInto("FPS limit", "90");
        window->resize(window->minimumSize());
        QTest::qWait(20);
        for (auto *each : window->findChildren<QPushButton *>()) {
            if (each->isVisible() && !each->visibleRegion().isEmpty())
                QVERIFY2(each->width() >= each->fontMetrics().horizontalAdvance(each->text()),
                         qPrintable(each->text()));
        }
    }
};

int main(int argc, char **argv) {
    // before the application: it is where the choices of the window are kept
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion");
    loadFonts();
    WindowTest test;
    return QTest::qExec(&test, argc, argv);
}
#include "window_test.moc"
