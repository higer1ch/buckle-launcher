// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QAction>
#include <QIcon>
#include <QMenu>

/**
 * Look of the popup menus of the pretty view. The menus stay ordinary QMenus: they choose the sizes (see PixelStyle::menuStyleSheet())
 * and handle the mouse and the keyboard, only the painting is replaced. To change the look, change PixelMenu.cpp and that sheet.
 */
namespace PixelMenu {

/// Paints this menu in the style of the pretty view. Does nothing if it is already done.
void dress(QMenu* menu);

/// A strip of leather that tells whose menu it is. Call it after all actions were added, the width depends on them.
void setHeader(QMenu* menu, const QIcon& icon, const QString& title, const QString& subtitle);

/// Adds a submenu with the same actions as the original one, which isn't changed and may belong to the ordinary view
QMenu* addCopy(QMenu* menu, QMenu* original);

/// The icon to show instead of the one of the action, only in these menus. The name of an icon of the Buckle theme.
QAction* setIcon(QAction* action, const QString& name);

}  // namespace PixelMenu
