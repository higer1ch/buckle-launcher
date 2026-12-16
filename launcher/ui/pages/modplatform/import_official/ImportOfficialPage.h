// SPDX-License-Identifier: GPL-3.0-only

#pragma once

#include <QFutureWatcher>
#include <QWidget>
#include <memory>

#include "modplatform/import_official/ProfileHelpers.h"
#include "ui/pages/modplatform/ModpackProviderBasePage.h"

class NewInstanceDialog;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace OfficialImport {

class ImportOfficialPage : public QWidget, public ModpackProviderBasePage {
    Q_OBJECT

   public:
    explicit ImportOfficialPage(NewInstanceDialog* dialog, QWidget* parent = nullptr);
    ~ImportOfficialPage() override;

    QString displayName() const override { return tr("Minecraft Launcher"); }
    QIcon icon() const override { return QIcon::fromTheme("minecraft"); }
    QString id() const override { return "import_official"; }
    void openedImpl() override;
    void retranslate() override;

    void setSearchTerm(QString term) override;
    QString getSerachTerm() const override;

   private:
    void browse();
    void reload();
    void filter();
    void selectionChanged();
    void suggestCurrent();
    const Profile* current() const;
    QString describe(const Profile& profile) const;

    void startMeasuring();
    void stopMeasuring();
    /// Names of the options, with sizes when they are known
    void updateOptions(const DataSizes* sizes);

   private:
    NewInstanceDialog* m_dialog;
    bool m_loaded = false;
    QString m_directory;
    QList<Profile> m_profiles;

    QFutureWatcher<DataSizes> m_sizes;
    std::shared_ptr<std::atomic_bool> m_cancelMeasuring;

    QLabel* m_intro;
    QLineEdit* m_search;
    QPushButton* m_browse;
    QTreeWidget* m_list;
    QLabel* m_details;
    QCheckBox* m_worlds;
    QCheckBox* m_mods;
    QCheckBox* m_resourcePacks;
    QCheckBox* m_settings;
    QCheckBox* m_launchSettings;
};

}  // namespace OfficialImport
