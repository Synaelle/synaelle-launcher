// SPDX-License-Identifier: MIT
// The window, or one command when there are words after the name.

#include "app/commands.h"
#include "library/session.h"
#include "window/look.h"
#include "window/mainwindow.h"

#include <QApplication>
#include <QStyleFactory>

int main(int argc, char **argv) {
    if (argc > 1) {
        // no window to draw, so none of what that needs is started
        const QCoreApplication app(argc, argv);
        return runCommand(QCoreApplication::arguments().mid(1));
    }
    QApplication::setApplicationName("synaelle-launcher");
    QApplication::setApplicationDisplayName("Synaelle Launcher");
    QApplication::setApplicationVersion(APP_VERSION);
    QApplication::setDesktopFileName("synaelle-launcher");
    const QApplication app(argc, argv);
    // built into Qt and drawn the same on every desktop
    QApplication::setStyle(QStyleFactory::create("Fusion"));
    QApplication::setWindowIcon(QIcon::fromTheme("synaelle-launcher", QIcon(":/app.svg")));
    loadFonts();
    const Prefs prefs = Prefs::load();
    applyLook(prefs.theme);
    Store store(Places::ofUser(), Folders::ofUser(), sessionFolder());
    MainWindow window(&store, prefs);
    window.show();
    return QApplication::exec();
}
