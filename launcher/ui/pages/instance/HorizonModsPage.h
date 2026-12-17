// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>

#include "ui/pages/BasePage.h"

class MinecraftInstance;
class QTreeWidget;
class QPushButton;
class QLabel;

/// The Mods page of a Horizon instance: the .hmod mods in horizon-mods/, switched on and off in
/// horizon-mods.txt, and the Horizon catalog to add more.
class HorizonModsPage : public QWidget, public BasePage {
    Q_OBJECT
   public:
    explicit HorizonModsPage(MinecraftInstance* instance, QWidget* parent = nullptr);

    QString displayName() const override { return tr("Mods"); }
    QIcon icon() const override { return QIcon::fromTheme("loadermods"); }
    QString id() const override { return "horizon-mods"; }
    QString helpPage() const override { return "Loader-mods"; }
    bool shouldDisplay() const override { return true; }
    void openedImpl() override { refresh(); }
    void retranslate() override;

   public slots:
    void refresh();

   private slots:
    void browse();
    void removeSelected();
    void openFolder();

   private:
    MinecraftInstance* m_instance;
    QTreeWidget* m_list;
    QLabel* m_hint;
    QPushButton* m_browse;
    QPushButton* m_remove;
    QPushButton* m_folder;
    QPushButton* m_refresh;
    bool m_filling = false;
};
