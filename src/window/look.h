// SPDX-License-Identifier: MIT
// Colours, fonts and icons, Ficelle's own: warm near black with one red, kept
// for the main action and for what is on or chosen.

#pragma once

#include <QColor>
#include <QIcon>
#include <QString>

struct Palette {
    QColor bg;
    QColor surface;
    QColor surface2;
    QColor border;
    QColor borderStrong;
    QColor text;
    QColor textMuted;
    QColor textFaint;
    QColor accent;
    QColor accentText;
    QColor accentPressed;
    QColor accentOn;
    QColor danger;
    QColor warning;
    QColor selection;
};

/** The colours in use. */
const Palette &colors();

/** Makes the bundled fonts known. Call once, before the first window. */
void loadFonts();

/** `theme` is "dark", "black" or "light". */
void applyLook(const QString &theme);

/** A Lucide icon in a colour of the palette. */
QPixmap lucide(const QString &name, const QColor &color, int size = 18);

/** `a` moved toward `b` by `amount`, from 0 to 1. */
QColor mixed(const QColor &a, const QColor &b, qreal amount);
