// SPDX-License-Identifier: MIT
// The places games come from, see placebar.h.

#include "window/placebar.h"

#include <QHBoxLayout>
#include <QPushButton>

PlaceBar::PlaceBar(QWidget *parent) : QFrame(parent), line(new QHBoxLayout(this)) {
    setObjectName("segments");
    setFixedHeight(42);
    line->setContentsMargins(0, 0, 0, 0);
    line->setSpacing(0);
}

void PlaceBar::show(const QList<PlaceTab> &places, const QString &open) {
    while (QLayoutItem *item = line->takeAt(0)) {
        // the click on one of them can be what leads here
        item->widget()->hide();
        item->widget()->deleteLater();
        delete item;
    }
    for (const PlaceTab &place : places) {
        auto *button = new QPushButton;
        button->setIcon(QIcon(place.icon));
        button->setIconSize({22, 22});
        button->setCheckable(true);
        button->setChecked(place.id == open);
        button->setAccessibleName(place.name);
        button->setToolTip(place.name);
        connect(button, &QPushButton::clicked, this, [this, id = place.id] { emit picked(id); });
        line->addWidget(button, 1);
        // at once, or the bar is empty for a moment
        button->show();
    }
}
