// SPDX-License-Identifier: MIT
// The small controls the window is made of.

#pragma once

#include <QAbstractButton>
#include <QCheckBox>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>

class QPushButton;

/** An on or off switch. */
class Switch : public QAbstractButton {
    Q_OBJECT

public:
    explicit Switch(const QString &name, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {40, 23}; }

protected:
    void paintEvent(QPaintEvent *event) override;
};

/** A box to tick, with its name beside it. */
class Tick : public QAbstractButton {
    Q_OBJECT

public:
    explicit Tick(const QString &name, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
};

/** A few choices side by side with one picked. */
class Segments : public QFrame {
    Q_OBJECT

public:
    Segments(const QString &name, const QStringList &choices, QWidget *parent = nullptr);
    /** -1 leaves none picked. */
    void pick(int index);

signals:
    /** Only when the person picks one. */
    void picked(int index);

private:
    QList<QPushButton *> buttons;
};

/** A list to pick from that a scrolling page cannot change by accident. */
class Choice : public QComboBox {
    Q_OBJECT

public:
    explicit Choice(const QString &name, QWidget *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
};

/** Text that ends with an ellipsis when there is no room for all of it. */
class ShortLabel : public QLabel {
    Q_OBJECT

public:
    using QLabel::QLabel;
    QSize minimumSizeHint() const override { return {40, QLabel::minimumSizeHint().height()}; }

protected:
    void paintEvent(QPaintEvent *event) override;
};

/** A label drawn in one of the styles of the look, such as "muted". */
QLabel *styledLabel(const QString &text, const char *style, QWidget *parent = nullptr);

/** A square button with only an icon. `name` is its tooltip too. */
QToolButton *iconButton(const QString &icon, const QString &name, QWidget *parent = nullptr);

/** Shows or hides an icon again in the colours of the current look. */
void refreshIcons(QWidget *root);

/** One setting: its name, an optional warning, and its control at the end. */
class Row : public QFrame {
    Q_OBJECT

public:
    Row(const QString &name, QWidget *control, const QString &warning = {},
        QWidget *parent = nullptr);
    QLabel *label;
    /** Shown when the setting is not as in the global profile. */
    QToolButton *undo;
};
