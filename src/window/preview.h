// SPDX-License-Identifier: MIT
// What MangoHud will look like, drawn with sample numbers.

#pragma once

#include "profile/profile.h"

#include <QWidget>

class HudPreview : public QWidget {
    Q_OBJECT

public:
    explicit HudPreview(QWidget *parent = nullptr);

    void show(const Profile &profile);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return width * 9 / 16; }
    QSize sizeHint() const override { return {560, 315}; }
    QSize minimumSizeHint() const override { return {260, 146}; }

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    Profile profile;
};
