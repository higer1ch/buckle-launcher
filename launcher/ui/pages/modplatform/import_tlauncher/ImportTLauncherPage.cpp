// SPDX-License-Identifier: GPL-3.0-only

#include "ImportTLauncherPage.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "modplatform/import_tlauncher/PackInstallTask.h"
#include "ui/dialogs/NewInstanceDialog.h"

namespace TLauncherImport {

ImportTLauncherPage::ImportTLauncherPage(NewInstanceDialog* dialog, QWidget* parent)
    : QWidget(parent)
    , m_dialog(dialog)
    , m_intro(new QLabel(this))
    , m_search(new QLineEdit(this))
    , m_browse(new QPushButton(QIcon::fromTheme("viewfolder"), {}, this))
    , m_list(new QTreeWidget(this))
    , m_details(new QLabel(this))
    , m_worlds(new QCheckBox(this))
    , m_resourcePacks(new QCheckBox(this))
    , m_settings(new QCheckBox(this))
    , m_skins(new QCheckBox(this))
{
    m_intro->setWordWrap(true);
    m_details->setWordWrap(true);
    m_search->setClearButtonEnabled(true);
    m_browse->setFlat(true);

    m_list->setColumnCount(3);
    m_list->setRootIsDecorated(false);
    m_list->setUniformRowHeights(true);
    m_list->setAlternatingRowColors(true);
    m_list->header()->setStretchLastSection(false);

    auto* top = new QHBoxLayout;
    top->addWidget(m_search);
    top->addWidget(m_browse);

    auto* options = new QHBoxLayout;
    for (auto* box : { m_worlds, m_resourcePacks, m_settings, m_skins }) {
        box->setChecked(true);
        options->addWidget(box);
        connect(box, &QCheckBox::toggled, this, &ImportTLauncherPage::suggestCurrent);
    }
    options->addStretch();

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_intro);
    layout->addLayout(top);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_details);
    layout->addLayout(options);

    ImportTLauncherPage::retranslate();

    connect(m_search, &QLineEdit::textChanged, this, &ImportTLauncherPage::filter);
    connect(m_browse, &QPushButton::clicked, this, &ImportTLauncherPage::browse);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &ImportTLauncherPage::suggestCurrent);
}

void ImportTLauncherPage::openedImpl()
{
    if (!m_loaded) {
        m_loaded = true;
        m_directory = findGameDir();
        reload();
    }
    suggestCurrent();
}

void ImportTLauncherPage::retranslate()
{
    m_intro->setText(tr("Copies a version from TLauncher into a new instance. Nothing is changed or removed in TLauncher."));
    m_search->setPlaceholderText(tr("Search and filter..."));
    m_browse->setToolTip(tr("Select TLauncher's game folder"));
    m_list->setHeaderLabels({ tr("Name"), tr("Minecraft"), tr("Mod loader") });
    m_worlds->setText(tr("&Worlds"));
    m_resourcePacks->setText(tr("&Resource packs and shaders"));
    m_settings->setText(tr("Game &settings and servers"));
    m_skins->setText(tr("&TLauncher skins"));
    m_skins->setToolTip(tr("Installs TLauncher's skin mod automatically. Works with Fabric, Quilt and Forge."));
}

void ImportTLauncherPage::browse()
{
    const auto directory = QFileDialog::getExistingDirectory(this, tr("Select TLauncher's game folder"), m_directory);
    if (!directory.isEmpty()) {
        m_directory = directory;
        reload();
        suggestCurrent();
    }
}

void ImportTLauncherPage::reload()
{
    m_versions = findVersions(m_directory);

    const QSignalBlocker blocker(m_list);
    m_list->clear();
    for (int i = 0; i < m_versions.size(); i++) {
        const auto& version = m_versions[i];
        auto* item = new QTreeWidgetItem(m_list);
        item->setData(0, Qt::UserRole, i);
        item->setText(0, version.id);
        item->setText(1, version.minecraftVersion);
        item->setText(2, version.loader ? loaderName(version) + " " + version.loaderVersion : QString());
    }
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    filter();
}

void ImportTLauncherPage::filter()
{
    const auto term = m_search->text().trimmed();
    for (int i = 0; i < m_list->topLevelItemCount(); i++) {
        auto* item = m_list->topLevelItem(i);
        item->setHidden(!item->text(0).contains(term, Qt::CaseInsensitive) && !item->text(1).contains(term));
    }
}

QString ImportTLauncherPage::describe(const Version& version) const
{
    QStringList lines;
    if (!version.isolated) {
        lines << tr("This version uses TLauncher's main folder, so the worlds and packs of all such versions will be copied.");
    }
    if (version.incomplete) {
        lines << tr("OptiFine or another add-on of this version can't be copied.");
    }
    return lines.join('\n');
}

void ImportTLauncherPage::suggestCurrent()
{
    if (!isOpened) {
        return;
    }

    const auto* item = m_list->currentItem();
    if (!item) {
        m_details->setText(m_versions.isEmpty() ? tr("No versions found in %1").arg(QDir::toNativeSeparators(m_directory)) : QString());
        m_dialog->setSuggestedPack();
        return;
    }

    const auto& version = m_versions.at(item->data(0, Qt::UserRole).toInt());
    m_details->setText(describe(version));

    ImportOptions options;
    options.worlds = m_worlds->isChecked();
    options.resourcePacks = m_resourcePacks->isChecked();
    options.settings = m_settings->isChecked();
    options.skins = m_skins->isChecked();
    m_dialog->setSuggestedPack(version.id, new PackInstallTask(version, options));
}

void ImportTLauncherPage::setSearchTerm(QString term)
{
    m_search->setText(term);
}

QString ImportTLauncherPage::getSerachTerm() const
{
    return m_search->text();
}

}  // namespace TLauncherImport
