// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QFont>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QString>

/// Colors, font and drawing helpers shared by the pretty view and the screens inside it
namespace PixelStyle {

const QColor SIDE(0x1f, 0x19, 0x15);
const QColor SIDE_HOVER(0x2a, 0x21, 0x1b);
const QColor CREAM(0xf1, 0xee, 0xe2);
const QColor DIM(0xb3, 0xa7, 0x97);
const QColor TAN(0xb9, 0x8a, 0x5c);
const QColor LEATHER(0x6f, 0x42, 0x26);
const QColor DARK_LEATHER(0x24, 0x13, 0x0b);
const QColor SHADOW(0, 0, 0, 150);
const QColor BACKGROUND(0x14, 0x10, 0x0d);

/// The font is 8 pixels high, so only multiples of 8 look sharp
QFont pixelFont(int size);

/// Text with a hard shadow, as in the game
void drawPixelText(QPainter& p, const QRect& rect, int flags, const QString& text, const QColor& color, const QColor& shadow = SHADOW);

/// A picture of the pretty view enlarged without smoothing
QPixmap scaled(const QString& name, int factor);

void drawStitches(QPainter& p, const QRect& rect);

/// Look of standard widgets, independent of the application theme
QString styleSheet();
QPalette palette();

}  // namespace PixelStyle
