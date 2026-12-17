// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QWidget>

#include <optional>

#include "horizon/HorizonCatalog.h"
#include "tasks/Task.h"
#include "ui/pages/modplatform/ModpackProviderBasePage.h"

class NewInstanceDialog;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QRadioButton;

/// "Horizon" in the new instance dialog: an empty Horizon instance (newest build or a chosen one),
/// a modpack from Horizon's registry, or a .hpack file.
class HorizonPage : public QWidget, public ModpackProviderBasePage {
    Q_OBJECT
   public:
    explicit HorizonPage(NewInstanceDialog* dialog, QWidget* parent = nullptr);

    QString displayName() const override { return tr("Horizon"); }
    QIcon icon() const override { return QIcon::fromTheme("launch"); }
    QString id() const override { return "horizon"; }
    void openedImpl() override;
    void retranslate() override;

    void setSearchTerm(QString) override {}
    QString getSerachTerm() const override { return {}; }

   private:
    void refreshBuilds();
    void fillBuilds();
    void loadPacks();
    void suggest();
    void choosePackFile();

    NewInstanceDialog* m_dialog;
    bool m_loaded = false;
    std::optional<Horizon::Catalog::Index> m_index;
    QString m_packFile;
    Task::Ptr m_refreshTask;

    QLabel* m_intro;
    QRadioButton* m_empty;
    QComboBox* m_build;
    QPushButton* m_refresh;
    QRadioButton* m_registryPack;
    QListWidget* m_packs;
    QPushButton* m_loadPacks;
    QRadioButton* m_filePack;
    QPushButton* m_browse;
    QLabel* m_fileLabel;
    QLabel* m_note;
};
