// SPDX-License-Identifier: MIT
// A menu entry for a game, see shortcut.h.

#include "library/shortcut.h"

namespace {

// every value of the file reads a backslash as the start of something special
QString value(QString text) {
    return text.replace('\\', "\\\\").replace('\n', ' ').replace('\r', ' ');
}

// the command has rules of its own under that one
QString word(QString text) {
    for (const char special : {'\\', '"', '`', '$'})
        text.replace(QLatin1Char(special), QStringLiteral("\\") + QLatin1Char(special));
    return '"' + text.replace('%', "%%") + '"';
}

} // namespace

QString shortcutText(const Game &game, const QString &program) {
    return "[Desktop Entry]\nType=Application\nName=" + value(game.title) +
           "\nExec=" + value(word(program) + " play " + word(game.id)) +
           "\nIcon=" + value(game.icon) + "\nCategories=Game;\n";
}
