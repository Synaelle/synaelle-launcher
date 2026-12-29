// SPDX-License-Identifier: MIT
// The list of games, see gamelist.h.

#include "window/gamelist.h"

#include "library/tools.h"
#include "window/look.h"

#include <QDateTime>
#include <QFileInfo>
#include <QImageReader>
#include <QKeyEvent>
#include <QPainter>
#include <QScrollBar>
#include <QStyledItemDelegate>

#include <algorithm>
#include <utility>

namespace {

constexpr int LINE_HEIGHT = 54;
constexpr int ICON_SIZE = 32;

class LineDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &, const QModelIndex &) const override {
        return {100, LINE_HEIGHT};
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option,
               const QModelIndex &index) const override {
        const Palette &c = colors();
        const bool chosen = option.state & QStyle::State_Selected;
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        const QRect line = option.rect.adjusted(0, 1, 0, -1);
        if (chosen || option.state & QStyle::State_MouseOver) {
            painter->setBrush(chosen ? c.selection : mixed(c.bg, c.text, 0.06));
            painter->drawRoundedRect(line, 6, 6);
        }
        // only for someone moving with the keyboard
        if (chosen && option.state & QStyle::State_HasFocus &&
            option.state & QStyle::State_KeyboardFocusChange) {
            painter->setPen(QPen(c.accent, 1.5));
            painter->setBrush(Qt::NoBrush);
            painter->drawRoundedRect(QRectF(line).adjusted(1, 1, -1, -1), 6, 6);
        }
        painter->drawPixmap(line.left() + 8, line.top() + (line.height() - ICON_SIZE) / 2,
                            index.data(Qt::DecorationRole).value<QPixmap>());

        QFont font = option.font;
        font.setWeight(chosen ? QFont::DemiBold : QFont::Normal);
        painter->setFont(font);
        painter->setPen(c.text);
        const QRect text = line.adjusted(8 + ICON_SIZE + 12, 6, -10, -6);
        const auto shortened = [&](const QString &all) {
            return painter->fontMetrics().elidedText(all, Qt::ElideRight, text.width());
        };
        painter->drawText(text, Qt::AlignTop | Qt::AlignLeft,
                          shortened(index.data(Qt::DisplayRole).toString()));
        font.setWeight(QFont::Normal);
        font.setPixelSize(13);
        painter->setFont(font);
        painter->setPen(index.data(Qt::UserRole + 1).toBool() ? c.danger : c.textMuted);
        painter->drawText(text, Qt::AlignBottom | Qt::AlignLeft,
                          shortened(index.data(Qt::UserRole + 2).toString()));
        painter->restore();
    }
};

} // namespace

QPixmap gameIcon(const QString &path, int size, qreal ratio) {
    QImage image;
    if (path.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive)) {
        image = programIcon(path);
    } else if (!path.isEmpty()) {
        QImageReader reader(path);
        // Steam's pictures do not always hold what their name says
        reader.setDecideFormatFromContent(true);
        // an .ico holds the same picture in several sizes
        do {
            if (const QImage next = reader.read(); next.width() > image.width())
                image = next;
        } while (reader.jumpToNextImage());
    }
    if (image.isNull())
        return lucide("app-window", colors().textMuted, size);
    const int wanted = qRound(size * ratio);
    // a tiny one keeps its size in the middle instead of being blown up
    const int drawn = qMin(wanted, qRound(qMax(image.width(), 32) * ratio));
    image = image.scaled(drawn, drawn, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QPixmap pixmap(wanted, wanted);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.drawImage((wanted - image.width()) / 2, (wanted - image.height()) / 2, image);
    painter.end();
    pixmap.setDevicePixelRatio(ratio);
    return pixmap;
}

class GameList::Lines : public QAbstractListModel {
public:
    using QAbstractListModel::QAbstractListModel;

    void fill(const QList<GameLine> &next, qreal nextRatio) {
        beginResetModel();
        games = next;
        if (nextRatio != ratio)
            icons.clear();
        // a changed icon keeps the name of the one before it
        icons.removeIf([](auto icon) { return changedAt(icon.key()) != icon.value().second; });
        ratio = nextRatio;
        endResetModel();
    }

    /** Drawn again in the colours of another look. */
    void forgetIcons() { icons.clear(); }

    int rowOf(const QString &key) const {
        const auto found = std::ranges::find(games, key, &GameLine::key);
        return found == games.end() ? -1 : int(found - games.begin());
    }

    QString key(int row) const { return row >= 0 && row < games.size() ? games[row].key : ""; }

    int rowCount(const QModelIndex &parent = {}) const override {
        return parent.isValid() ? 0 : int(games.size());
    }

    QVariant data(const QModelIndex &index, int role) const override {
        const GameLine &game = games[index.row()];
        switch (role) {
        case Qt::DisplayRole:
            return game.title;
        case Qt::AccessibleDescriptionRole:
        case Qt::UserRole + 2:
            return game.detail;
        case Qt::UserRole + 1:
            return game.bad;
        case Qt::DecorationRole:
            if (!icons.contains(game.icon))
                icons.insert(game.icon,
                             {gameIcon(game.icon, ICON_SIZE, ratio), changedAt(game.icon)});
            return icons.value(game.icon).first;
        default:
            return {};
        }
    }

private:
    QList<GameLine> games;
    qreal ratio = 1;
    /** Each with the time of its file. */
    mutable QHash<QString, std::pair<QPixmap, QDateTime>> icons;

    static QDateTime changedAt(const QString &path) { return QFileInfo(path).lastModified(); }
};

GameList::GameList(QWidget *parent) : QListView(parent), lines(new Lines(this)) {
    setModel(lines);
    setItemDelegate(new LineDelegate(this));
    setMouseTracking(true);
    setUniformItemSizes(true);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    setVerticalScrollMode(ScrollPerPixel);
    setEditTriggers(NoEditTriggers);
    setAccessibleName(tr("Games"));
    connect(this, &QListView::doubleClicked, this,
            [this](const QModelIndex &index) { emit played(lines->key(index.row())); });
}

void GameList::show(const QList<GameLine> &next, const QString &chosen) {
    filling = true;
    if (property("look").toInt() != int(colors().bg.rgb())) {
        setProperty("look", int(colors().bg.rgb()));
        lines->forgetIcons();
    }
    const int scrolled = verticalScrollBar()->value();
    lines->fill(next, devicePixelRatioF());
    setCurrentIndex(lines->index(lines->rowOf(chosen)));
    verticalScrollBar()->setValue(scrolled);
    filling = false;
}

QString GameList::chosen() const {
    return lines->key(currentIndex().row());
}

void GameList::step(int by) {
    const int row = qBound(0, currentIndex().row() + by, lines->rowCount() - 1);
    setCurrentIndex(lines->index(row));
}

void GameList::currentChanged(const QModelIndex &now, const QModelIndex &before) {
    QListView::currentChanged(now, before);
    if (!filling && now.isValid())
        emit picked(lines->key(now.row()));
}

void GameList::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        emit played(chosen());
    else
        QListView::keyPressEvent(event);
}
