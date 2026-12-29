// SPDX-License-Identifier: MIT
// The palettes and the style sheet built from them, see look.h.

#include "window/look.h"

#include <QApplication>
#include <QFile>
#include <QFontDatabase>
#include <QPainter>
#include <QPalette>
#include <QSvgRenderer>

namespace {

const Palette DARK{
    QColor(0x0E0D0D), QColor(0x161414), QColor(0x1F1C1B), QColor(0x2E2A28), QColor(0x706761),
    QColor(0xE6DFD8), QColor(0x9A918A), QColor(0x5F5752), QColor(0xE44C3E), QColor(0xEA5A4C),
    QColor(0xEF6E61), QColor(0x140B09), QColor(0xFF7A5C), QColor(0xD9A441), QColor(0x3A1915),
};

const Palette LIGHT{
    QColor(0xF1EFEA), QColor(0xFBFAF7), QColor(0xE5E2DB), QColor(0xCBC6BC), QColor(0x867F77),
    QColor(0x161413), QColor(0x5E5853), QColor(0x9C958C), QColor(0xC1271B), QColor(0xC1271B),
    QColor(0x9A1D13), QColor(0xFFF6F0), QColor(0xA3341F), QColor(0x8A5A00), QColor(0xF5D5CE),
};

Palette black() {
    Palette palette = DARK;
    palette.bg = QColor(0, 0, 0);
    palette.surface = QColor(0x0C0B0B);
    palette.surface2 = QColor(0x161413);
    palette.border = QColor(0x272422);
    palette.borderStrong = QColor(0x786F69);
    palette.selection = QColor(0x311512);
    return palette;
}

Palette current = DARK;

} // namespace

const Palette &colors() {
    return current;
}

QColor mixed(const QColor &a, const QColor &b, qreal amount) {
    const auto channel = [&](int from, int to) { return qRound(from + (to - from) * amount); };
    return QColor(channel(a.red(), b.red()), channel(a.green(), b.green()),
                  channel(a.blue(), b.blue()));
}

void loadFonts() {
    for (const char *file : {"HankenGrotesk-Regular", "HankenGrotesk-SemiBold",
                             "UbuntuMono-Regular", "UbuntuMono-Bold"})
        QFontDatabase::addApplicationFont(
            QStringLiteral(":/fonts/%1.ttf").arg(QLatin1String(file)));
}

QPixmap lucide(const QString &name, const QColor &color, int size) {
    QFile file(QStringLiteral(":/icons/%1.svg").arg(name));
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // Lucide draws with currentColor, which only a browser knows
    const QByteArray svg = file.readAll().replace("currentColor", color.name().toLatin1());
    const qreal ratio = qApp->devicePixelRatio();
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    QSvgRenderer(svg).render(&painter, QRectF(0, 0, size, size));
    return pixmap;
}

void applyLook(const QString &theme) {
    current = theme == QLatin1String("light")   ? LIGHT
              : theme == QLatin1String("black") ? black()
                                                : DARK;
    const Palette &c = current;

    QPalette palette;
    palette.setColor(QPalette::Window, c.surface);
    palette.setColor(QPalette::WindowText, c.text);
    palette.setColor(QPalette::Base, c.surface);
    palette.setColor(QPalette::AlternateBase, c.surface2);
    palette.setColor(QPalette::Text, c.text);
    palette.setColor(QPalette::PlaceholderText, c.textMuted);
    palette.setColor(QPalette::Button, c.surface2);
    palette.setColor(QPalette::ButtonText, c.text);
    palette.setColor(QPalette::Highlight, c.selection);
    palette.setColor(QPalette::HighlightedText, c.text);
    palette.setColor(QPalette::Link, c.accentText);
    palette.setColor(QPalette::ToolTipBase, c.surface2);
    palette.setColor(QPalette::ToolTipText, c.text);
    palette.setColor(QPalette::Accent, c.accent);
    for (const auto role : {QPalette::Text, QPalette::WindowText, QPalette::ButtonText})
        palette.setColor(QPalette::Disabled, role, c.textFaint);
    QApplication::setPalette(palette);

    QFont font(QStringLiteral("Hanken Grotesk"));
    font.setPixelSize(15);
    QApplication::setFont(font);

    // named here too: KDE gives buttons and labels a font of its own
    QString sheet = QStringLiteral(R"(
        QWidget { font-family: "Hanken Grotesk"; font-size: 15px; }
        #side { background: @bg; border-right: 1px solid @border; }
        #page, #page QScrollArea, #scrolled, QDialog { background: @surface; }
        QScrollArea { border: 0; }
        QLabel[muted="true"] { color: @muted; font-size: 13px; }
        QLabel[warning="true"] { color: @warning; font-size: 13px; }
        QLabel[bad="true"] { color: @danger; font-size: 13px; }
        QLabel[heading="true"] { font-weight: 600; }
        QLabel[title="true"] { font-size: 24px; font-weight: 600; }
        QLabel[mono="true"] { font-family: "Ubuntu Mono"; font-size: 15px; }
        QFrame[row="true"] { border: 0; border-bottom: 1px solid @border; }
        #foot { background: @bg; border-top: 1px solid @border; }
        #tabs { border-bottom: 1px solid @border; }
        #places { border-top: 1px solid @border; }

        QPushButton {
            height: 38px; padding: 0 16px; border: 2px solid transparent; border-radius: 6px;
            background: @surface2; color: @text; font-weight: 600;
        }
        QPushButton:hover { background: @hover; }
        QPushButton:pressed { background: @pressed; }
        QPushButton:disabled { color: @faint; }
        QPushButton:focus { border-color: @accent; }
        QPushButton[primary="true"] { background: @accent; color: @on; }
        QPushButton[primary="true"]:hover { background: @bright; }
        QPushButton[primary="true"]:focus { border-color: @text; }
        QPushButton[primary="true"]:disabled { background: @surface2; color: @faint; }
        QPushButton#play { height: 44px; min-width: 112px; font-size: 17px; }
        QPushButton[small="true"] { height: 28px; padding: 0 12px; font-size: 14px; }
        QPushButton[link="true"] { height: 28px; padding: 0 2px; background: transparent; color: @link; font-weight: 400; }
        QPushButton[link="true"]:hover { color: @text; }
        QPushButton[place="true"] {
            height: 34px; padding: 0 8px; text-align: left; background: transparent; font-weight: 400;
        }
        QPushButton[place="true"]:hover { background: @surface2; }
        QPushButton[place="true"]:checked { background: @selection; }
        QPushButton[tab="true"] {
            height: 38px; padding: 2px 0 0 0; border: 0; border-bottom: 2px solid transparent;
            border-radius: 0; background: transparent; color: @muted;
        }
        QPushButton[tab="true"]:hover { color: @text; }
        QPushButton[tab="true"]:checked { color: @text; border-bottom-color: @accent; }
        QPushButton[tab="true"]:focus { color: @link; }

        QToolButton {
            min-width: 34px; max-width: 34px; min-height: 34px; max-height: 34px;
            border: 2px solid transparent; border-radius: 6px; background: transparent;
        }
        QToolButton:hover { background: @surface2; }
        QToolButton:focus { border-color: @accent; }
        QToolButton::menu-indicator { image: none; }
        QToolButton[undo="true"] { min-width: 22px; max-width: 22px; min-height: 22px; max-height: 22px; }

        #segments { background: @surface2; border-radius: 6px; }
        #side #segments { background: @surface; }
        #segments QPushButton {
            height: 28px; padding: 0 8px; margin: 3px; border: 1px solid transparent; border-radius: 4px;
            background: transparent; color: @muted;
        }
        #segments QPushButton:hover { color: @text; }
        #segments QPushButton:checked { background: @selection; color: @text; border-color: @accent; }
        #segments QPushButton:focus { border-color: @text; }

        QLineEdit, QComboBox {
            height: 36px; padding: 0 10px; border: 1px solid @strong; border-radius: 6px;
            background: @surface; color: @text; selection-background-color: @selection;
            selection-color: @text;
        }
        QLineEdit:focus, QComboBox:focus { border-color: @accent; }
        QLineEdit[mono="true"] { font-family: "Ubuntu Mono"; }
        QComboBox::drop-down { width: 30px; border: 0; }
        QComboBox::down-arrow { image: none; }
        QComboBox QAbstractItemView {
            background: @surface2; border: 1px solid @strong; padding: 4px; outline: 0;
            selection-background-color: @selection;
        }
        QComboBox QAbstractItemView::item { min-height: 32px; padding: 0 8px; border-radius: 4px; }

        QListView { background: transparent; border: 0; outline: 0; }
        QSlider { min-height: 24px; }
        QSlider::groove:horizontal { height: 3px; background: @strong; border-radius: 1px; }
        QSlider::handle:horizontal {
            width: 14px; height: 14px; margin: -6px 0; border-radius: 7px; background: @accent;
        }
        QSlider::handle:horizontal:focus { background: @bright; }

        QMenu { background: @surface2; border: 1px solid @strong; border-radius: 8px; padding: 4px; }
        QMenu::item { padding: 7px 20px 7px 12px; border-radius: 4px; color: @text; }
        QMenu::item:selected { background: @selection; }
        QToolTip { background: @surface2; color: @text; border: 1px solid @strong; padding: 4px; }
        QScrollBar:vertical { width: 12px; background: transparent; }
        QScrollBar::handle:vertical {
            background: @faint; border: 3px solid transparent; border-radius: 6px; min-height: 36px;
            background-clip: padding;
        }
        QScrollBar::add-line, QScrollBar::sub-line { height: 0; width: 0; }
        QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
    )");
    const QList<QPair<QString, QColor>> values{
        {"@surface2", c.surface2},
        {"@surface", c.surface},
        {"@selection", c.selection},
        {"@strong", c.borderStrong},
        {"@border", c.border},
        {"@bright", c.accentPressed},
        {"@bg", c.bg},
        {"@muted", c.textMuted},
        {"@faint", c.textFaint},
        {"@text", c.text},
        {"@accent", c.accent},
        {"@link", c.accentText},
        {"@on", c.accentOn},
        {"@danger", c.danger},
        {"@warning", c.warning},
        {"@hover", mixed(c.surface2, c.text, 0.1)},
        {"@pressed", mixed(c.surface2, c.text, 0.16)},
    };
    for (const auto &[name, color] : values)
        sheet.replace(name, color.name());
    qApp->setStyleSheet(sheet);
}
