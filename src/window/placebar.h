// SPDX-License-Identifier: MIT
// The places games come from, side by side at the top: the person's own,
// Steam, and each launcher. Each is an icon with its name as a tooltip.

#pragma once

#include <QFrame>
#include <QPixmap>

class QHBoxLayout;
class QPushButton;

struct PlaceTab {
    QString id;
    QString name;
    QPixmap icon;
};

class PlaceBar : public QFrame {
    Q_OBJECT

public:
    explicit PlaceBar(QWidget *parent = nullptr);

    void show(const QList<PlaceTab> &places, const QString &open);

signals:
    /** Only when the person picks one. */
    void picked(const QString &id);

private:
    QHBoxLayout *line;
};
