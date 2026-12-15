// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QWidget>

#include "modplatform/import_tlauncher/PackHelpers.h"
#include "ui/pages/modplatform/ModpackProviderBasePage.h"

class NewInstanceDialog;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace TLauncherImport {

class ImportTLauncherPage : public QWidget, public ModpackProviderBasePage {
    Q_OBJECT

   public:
    explicit ImportTLauncherPage(NewInstanceDialog* dialog, QWidget* parent = nullptr);
    ~ImportTLauncherPage() override = default;

    QString displayName() const override { return tr("TLauncher"); }
    QIcon icon() const override { return QIcon::fromTheme("launcher"); }
    QString id() const override { return "import_tlauncher"; }
    void openedImpl() override;
    void retranslate() override;

    void setSearchTerm(QString term) override;
    QString getSerachTerm() const override;

   private:
    void browse();
    void reload();
    void filter();
    void suggestCurrent();
    QString describe(const Version& version) const;

   private:
    NewInstanceDialog* m_dialog;
    bool m_loaded = false;
    QString m_directory;
    QList<Version> m_versions;

    QLabel* m_intro;
    QLineEdit* m_search;
    QPushButton* m_browse;
    QTreeWidget* m_list;
    QLabel* m_details;
    QCheckBox* m_worlds;
    QCheckBox* m_resourcePacks;
    QCheckBox* m_settings;
    QCheckBox* m_skins;
};

}  // namespace TLauncherImport
