// SPDX-License-Identifier: MIT
// The small controls, see controls.h.

#include "window/controls.h"

#include "window/look.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QPushButton>
#include <QStyle>
#include <QWheelEvent>

namespace {

constexpr const char *ICON = "lucide";

void drawFocus(QPainter &painter, const QRectF &around) {
    painter.setPen(QPen(colors().text, 1.5));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(around, 7, 7);
}

} // namespace

Switch::Switch(const QString &name, QWidget *parent) : QAbstractButton(parent) {
    setCheckable(true);
    setAccessibleName(name);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setFixedSize(sizeHint());
}

void Switch::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(isChecked() ? colors().accent : colors().borderStrong);
    painter.drawRoundedRect(QRectF(rect()), 6, 6);
    painter.setBrush(QColor(0xE6DFD8));
    painter.drawRoundedRect(QRectF(isChecked() ? 20 : 3, 3, 17, 17), 4, 4);
    if (hasFocus())
        drawFocus(painter, QRectF(rect()).adjusted(0.75, 0.75, -0.75, -0.75));
}

Tick::Tick(const QString &name, QWidget *parent) : QAbstractButton(parent) {
    setCheckable(true);
    setText(name);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
}

QSize Tick::sizeHint() const {
    return {30 + fontMetrics().horizontalAdvance(text()) + 2, 32};
}

void Tick::paintEvent(QPaintEvent *) {
    const Palette &c = colors();
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    const QRectF box(1.5, height() / 2.0 - 8.5, 17, 17);
    painter.setPen(QPen(hasFocus() ? c.text : isChecked() ? c.accent : c.borderStrong, 1.2));
    painter.setBrush(isChecked() ? c.accent : c.surface);
    painter.drawRoundedRect(box, 4, 4);
    if (isChecked()) {
        painter.setPen(QPen(c.accentOn, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        const QPointF corner = box.topLeft();
        painter.drawPolyline(QPolygonF({corner + QPointF(4.5, 8.8), corner + QPointF(7.4, 11.8),
                                        corner + QPointF(12.8, 5.6)}));
    }
    painter.setPen(c.text);
    painter.drawText(rect().adjusted(30, 0, 0, 0), Qt::AlignVCenter | Qt::AlignLeft, text());
}

Segments::Segments(const QString &name, const QStringList &choices, QWidget *parent)
    : QFrame(parent) {
    setObjectName("segments");
    setAccessibleName(name);
    setFixedHeight(38);
    auto *line = new QHBoxLayout(this);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(0);
    for (const QString &choice : choices) {
        auto *button = new QPushButton(choice);
        button->setCheckable(true);
        button->setAccessibleName(name + ' ' + choice);
        const int index = int(buttons.size());
        connect(button, &QPushButton::clicked, this, [this, index] {
            pick(index);
            emit picked(index);
        });
        buttons << button;
        line->addWidget(button, 1);
    }
}

void Segments::pick(int index) {
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setChecked(i == index);
}

Choice::Choice(const QString &name, QWidget *parent) : QComboBox(parent) {
    setAccessibleName(name);
    setFocusPolicy(Qt::StrongFocus);
}

void Choice::wheelEvent(QWheelEvent *event) {
    event->ignore();
}

void Choice::paintEvent(QPaintEvent *event) {
    QComboBox::paintEvent(event);
    QPainter painter(this);
    painter.drawPixmap(width() - 27, (height() - 16) / 2,
                       lucide("chevron-down", colors().textMuted, 16));
}

void ShortLabel::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setPen(palette().color(QPalette::WindowText));
    painter.drawText(rect(), int(alignment()),
                     fontMetrics().elidedText(text(), Qt::ElideRight, width()));
}

QLabel *styledLabel(const QString &text, const char *style, QWidget *parent) {
    auto *label = new QLabel(text, parent);
    label->setProperty(style, true);
    // names come from games and folders, never as markup
    label->setTextFormat(Qt::PlainText);
    return label;
}

QToolButton *iconButton(const QString &icon, const QString &name, QWidget *parent) {
    auto *button = new QToolButton(parent);
    button->setProperty(ICON, icon);
    button->setIconSize({18, 18});
    button->setToolTip(name);
    button->setAccessibleName(name);
    button->setFocusPolicy(Qt::StrongFocus);
    button->setIcon(lucide(icon, colors().textMuted));
    return button;
}

void refreshIcons(QWidget *root) {
    for (QAbstractButton *button : root->findChildren<QAbstractButton *>()) {
        const QString icon = button->property(ICON).toString();
        if (!icon.isEmpty())
            button->setIcon(lucide(icon, colors().textMuted, button->iconSize().width()));
    }
}

Row::Row(const QString &name, QWidget *control, const QString &warning, QWidget *parent)
    : QFrame(parent), label(new QLabel(name)), undo(iconButton("undo-2", tr("Reset to Global"))) {
    setProperty("row", true);
    setMinimumHeight(52);
    // a tall page leaves the room below the rows, not inside them
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto *line = new QHBoxLayout(this);
    line->setContentsMargins(0, 5, 0, 5);
    line->setSpacing(8);
    auto *names = new QVBoxLayout;
    names->setSpacing(0);
    label->setBuddy(control);
    names->addStretch();
    names->addWidget(label);
    if (!warning.isEmpty())
        names->addWidget(styledLabel(warning, "warning"));
    names->addStretch();
    line->addLayout(names);
    line->addStretch(1);
    undo->setProperty("undo", true);
    undo->setIconSize({14, 14});
    undo->hide();
    line->addWidget(undo);
    line->addWidget(control);
}
