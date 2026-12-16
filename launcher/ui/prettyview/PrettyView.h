// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Buckle - Minecraft Launcher
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#pragma once

#include <QIcon>
#include <QItemSelectionModel>
#include <QList>
#include <QTimer>
#include <QUrl>
#include <QWidget>

class BaseInstance;
class QAbstractItemModel;
class QListWidget;
class QListWidgetItem;
class PixelButton;
class PlayButton;
class HeroWidget;
class TabButton;
class StrapWidget;
class CatWidget;

/**
 * The second look of the main window: instances on the left, a belt with the play button at the bottom.
 * It only shows things and reports clicks. The selection lives in the selection model shared with InstanceView,
 * everything else is done by MainWindow, so both looks always behave the same.
 */
class PrettyView : public QWidget {
    Q_OBJECT
   public:
    PrettyView(QAbstractItemModel* model, QItemSelectionModel* selection, QWidget* parent = nullptr);

    /// Shows this instance, or the "nothing selected" state for nullptr. The pointer is not kept.
    void setInstance(BaseInstance* instance);
    void setAccount(const QString& name, const QString& type, const QIcon& face);
    void setCatVisible(bool visible);
    /// The big cat of the chosen cat pack, the same one as behind the list in the ordinary view
    void setBigCatVisible(bool visible);
    /// Call it after PixelStyle::setCurrentPalette()
    void updatePalette();
    /// "1.21.1, NeoForge"
    static QString versionText(BaseInstance* instance);
    /// The widget that gets the keyboard focus
    QWidget* listWidget() const;

    /// Setting of the instance: empty - the latest screenshot, "leather" - no picture, or a file (relative to the game folder)
    static const QString BACKGROUND_SETTING;
    static const QString LEATHER_BACKGROUND;

   signals:
    void addInstanceClicked();
    void settingsClicked();
    void playClicked();
    void stopClicked();
    /// a page of the instance window
    void pageRequested(QString pageId);
    void folderClicked();
    void catClicked();
    void accountClicked(QPoint globalPos);
    void instanceActivated(QModelIndex index);
    void instanceMenuRequested(QPoint globalPos);
    /// group is null when the click was outside of any group
    void groupMenuRequested(QPoint globalPos, QString group);
    void groupStateChanged(QString group, bool collapsed);
    void droppedURLs(QList<QUrl> urls);

   protected:
    bool eventFilter(QObject* object, QEvent* event) override;
    void changeEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

   private:
    void rebuildList();
    void markCurrent();
    void toggleGroup(QListWidgetItem* header);
    void showListMenu(const QPoint& pos);
    void retranslate();
    QModelIndex indexOf(const QListWidgetItem* item) const;

    QAbstractItemModel* m_model;
    QItemSelectionModel* m_selection;
    QTimer m_rebuildTimer;
    bool m_running = false;
    QString m_instanceId;

    QListWidget* m_list;
    PixelButton* m_addButton;
    PixelButton* m_settingsButton;
    PixelButton* m_accountButton;
    HeroWidget* m_hero;
    StrapWidget* m_strap;
    PlayButton* m_playButton;
    QWidget* m_side = nullptr;
    CatWidget* m_cat;
    TabButton* m_mods;
    TabButton* m_worlds;
    TabButton* m_screenshots;
    TabButton* m_instanceSettings;
    TabButton* m_folder;
};
