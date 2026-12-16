// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QColor>
#include <QFont>
#include <QIcon>
#include <QList>
#include <QPainter>
#include <QPalette>
#include <QPixmap>
#include <QString>

class QAction;

/// Colors, font and drawing helpers shared by the pretty view and the screens inside it
namespace PixelStyle {

/// The look is drawn in brown, the other palettes are calculated from it: the hue changes, light and dark places stay
struct Palette {
    QString id;
    QString name;
    QColor sample;
};
QList<Palette> palettes();
/// An unknown one is brown
void setCurrentPalette(const QString& id);

/// This brown in the current palette. Cheap enough for painting. Colors that aren't brown come back unchanged.
QColor tint(QRgb brown, int alpha = 255);

// These change together with the palette, so don't keep copies of them
inline QColor SIDE(0x1f, 0x19, 0x15);
inline QColor SIDE_HOVER(0x2a, 0x21, 0x1b);
inline QColor TAN(0xb9, 0x8a, 0x5c);
inline QColor LIGHT_TAN(0xe0, 0xc3, 0x9c);
inline QColor LEATHER(0x6f, 0x42, 0x26);
inline QColor DARK_LEATHER(0x24, 0x13, 0x0b);
inline QColor BACKGROUND(0x14, 0x10, 0x0d);
// and these don't
const QColor CREAM(0xf1, 0xee, 0xe2);
const QColor DIM(0xb3, 0xa7, 0x97);
const QColor DISABLED(0x7d, 0x72, 0x66);
const QColor DANGER(0x93, 0x39, 0x2a);
const QColor SHADOW(0, 0, 0, 150);

/// An icon of the Buckle theme in the colors of the palette, like "24x24/new.png"
QIcon icon(const QString& file);
/// The same for QIcon::fromTheme()
QString iconThemeName();
QString iconThemeFolder();

/// The font is 8 pixels high, so only multiples of 8 look sharp
QFont pixelFont(int size);

/// Text with a hard shadow, as in the game
void drawPixelText(QPainter& p, const QRect& rect, int flags, const QString& text, const QColor& color, const QColor& shadow = SHADOW);

/// A picture of the pretty view enlarged without smoothing, leather is in the colors of the palette. Kept in memory, so ask for it when painting.
QPixmap scaled(const QString& name, int factor);

void drawStitches(QPainter& p, const QRect& rect);

/// Strip of leather with two seams
void drawLeatherHeader(QPainter& p, const QRect& rect);

/// The action removes something, it is shown in red
bool isDangerous(const QAction* action);

/// Look of standard widgets, independent of the application theme
QString styleSheet();
/// The part of it for menus, see PixelMenu
QString menuStyleSheet();
QPalette palette();

}  // namespace PixelStyle
