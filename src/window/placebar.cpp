// SPDX-License-Identifier: MIT
// The places games come from, see placebar.h.

#include "window/placebar.h"

#include <QHBoxLayout>
#include <QPushButton>

namespace {

// with more of them there is no room left for a name
constexpr int NAMED = 5;

} // namespace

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
        const bool chosen = place.id == open;
        // two alone have room for both names
        const bool named = places.size() <= 2 || (chosen && places.size() <= NAMED);
        auto *button = new QPushButton(named ? "  " + place.name : QString());
        button->setIcon(QIcon(place.icon));
        button->setIconSize({20, 20});
        button->setCheckable(true);
        button->setChecked(chosen);
        button->setAccessibleName(place.name);
        button->setToolTip(place.name);
        connect(button, &QPushButton::clicked, this, [this, id = place.id] { emit picked(id); });
        line->addWidget(button, chosen ? 2 : 1);
        // at once, or the bar is empty for a moment
        button->show();
    }
}
