// SPDX-License-Identifier: MIT
// The list of games at the side, each with its icon and a line of what
// matters about it.

#pragma once

#include "library/game.h"

#include <QAbstractListModel>
#include <QHash>
#include <QListView>
#include <QPixmap>

/** One line of the list, ready to draw. */
struct GameLine {
    QString key;
    QString title;
    QString detail;
    QString icon;
    bool bad = false;
};

/** The picture of a game, or the usual one when it has none. */
QPixmap gameIcon(const QString &path, int size, qreal ratio);

class GameList : public QListView {
    Q_OBJECT

public:
    explicit GameList(QWidget *parent = nullptr);

    void show(const QList<GameLine> &lines, const QString &chosen);
    QString chosen() const;
    /** Moves the choice up or down. */
    void step(int by);

signals:
    /** Only when the person picks one. */
    void picked(const QString &key);
    void played(const QString &key);

protected:
    void currentChanged(const QModelIndex &now, const QModelIndex &before) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    class Lines;
    Lines *lines;
    bool filling = false;
};
