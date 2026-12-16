// SPDX-License-Identifier: GPL-3.0-only

#include "ImportOfficialPage.h"

#include <QCheckBox>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QtConcurrent>

#include "StringUtils.h"
#include "modplatform/import_official/ProfileInstallTask.h"
#include "ui/dialogs/NewInstanceDialog.h"

namespace OfficialImport {

ImportOfficialPage::ImportOfficialPage(NewInstanceDialog* dialog, QWidget* parent)
    : QWidget(parent)
    , m_dialog(dialog)
    , m_intro(new QLabel(this))
    , m_search(new QLineEdit(this))
    , m_browse(new QPushButton(QIcon::fromTheme("viewfolder"), {}, this))
    , m_list(new QTreeWidget(this))
    , m_details(new QLabel(this))
    , m_worlds(new QCheckBox(this))
    , m_mods(new QCheckBox(this))
    , m_resourcePacks(new QCheckBox(this))
    , m_settings(new QCheckBox(this))
    , m_launchSettings(new QCheckBox(this))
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

    auto* options = new QGridLayout;
    int index = 0;
    for (auto* box : { m_worlds, m_mods, m_resourcePacks, m_settings, m_launchSettings }) {
        box->setChecked(true);
        options->addWidget(box, index / 2, index % 2);
        index++;
        connect(box, &QCheckBox::toggled, this, &ImportOfficialPage::suggestCurrent);
    }

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(m_intro);
    layout->addLayout(top);
    layout->addWidget(m_list, 1);
    layout->addWidget(m_details);
    layout->addLayout(options);

    ImportOfficialPage::retranslate();

    connect(m_search, &QLineEdit::textChanged, this, &ImportOfficialPage::filter);
    connect(m_browse, &QPushButton::clicked, this, &ImportOfficialPage::browse);
    connect(m_list, &QTreeWidget::currentItemChanged, this, &ImportOfficialPage::selectionChanged);
    connect(&m_sizes, &QFutureWatcher<DataSizes>::finished, this, [this] {
        // An empty future, which is set to forget the previous selection, also "finishes", but has nothing to read
        if (m_sizes.future().resultCount() == 0) {
            return;
        }
        const auto sizes = m_sizes.result();
        updateOptions(&sizes);
    });
}

ImportOfficialPage::~ImportOfficialPage()
{
    stopMeasuring();
}

void ImportOfficialPage::openedImpl()
{
    if (!m_loaded) {
        m_loaded = true;
        m_directory = defaultDir();
        reload();
    }
    suggestCurrent();
}

void ImportOfficialPage::retranslate()
{
    m_intro->setText(
        tr("Copies an installation from the official launcher into a new instance. Nothing is changed or removed in the official launcher."));
    m_search->setPlaceholderText(tr("Search and filter..."));
    m_browse->setToolTip(tr("Select the folder of the official launcher"));
    m_list->setHeaderLabels({ tr("Name"), tr("Minecraft"), tr("Mod loader") });
    m_launchSettings->setText(tr("&Memory and window size"));
    updateOptions(nullptr);
}

void ImportOfficialPage::updateOptions(const DataSizes* sizes)
{
    auto set = [sizes](QCheckBox* box, const QString& text, qint64 DataSizes::* size) {
        box->setText(sizes ? QString("%1 (%2)").arg(text, StringUtils::humanReadableFileSize(static_cast<double>(sizes->*size))) : text);
        box->setEnabled(!sizes || sizes->*size > 0);
    };
    set(m_worlds, tr("&Worlds"), &DataSizes::worlds);
    set(m_mods, tr("M&ods and their settings"), &DataSizes::mods);
    set(m_resourcePacks, tr("&Resource packs and shaders"), &DataSizes::resourcePacks);
    set(m_settings, tr("Game &settings and servers"), &DataSizes::settings);
}

void ImportOfficialPage::browse()
{
    const auto directory = QFileDialog::getExistingDirectory(this, tr("Select the folder of the official launcher"), m_directory);
    if (!directory.isEmpty()) {
        m_directory = directory;
        reload();
    }
}

void ImportOfficialPage::reload()
{
    m_profiles = findProfiles(m_directory);
    {
        const QSignalBlocker blocker(m_list);
        m_list->clear();
        for (int i = 0; i < m_profiles.size(); i++) {
            const auto& profile = m_profiles[i];
            const auto& version = profile.version;
            auto* item = new QTreeWidgetItem(m_list);
            item->setData(0, Qt::UserRole, i);
            item->setText(0, profile.name);
            item->setText(1, version.minecraftVersion.isEmpty() ? tr("unknown") : version.minecraftVersion);
            item->setText(2, version.loader ? loaderName(version) + " " + version.loaderVersion : QString());
        }
    }
    m_list->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_list->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_list->header()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    filter();
    selectionChanged();
}

void ImportOfficialPage::filter()
{
    const auto term = m_search->text().trimmed();
    for (int i = 0; i < m_list->topLevelItemCount(); i++) {
        auto* item = m_list->topLevelItem(i);
        item->setHidden(!item->text(0).contains(term, Qt::CaseInsensitive) && !item->text(1).contains(term, Qt::CaseInsensitive));
    }
}

const Profile* ImportOfficialPage::current() const
{
    const auto* item = m_list->currentItem();
    return item ? &m_profiles.at(item->data(0, Qt::UserRole).toInt()) : nullptr;
}

QString ImportOfficialPage::describe(const Profile& profile) const
{
    const auto& version = profile.version;
    if (version.minecraftVersion.isEmpty()) {
        return tr("Couldn't find out the game version of \"%1\". Launch it once in the official launcher and try again.")
            .arg(profile.versionId.isEmpty() ? profile.name : profile.versionId);
    }

    QStringList lines;
    if (!QFileInfo(version.gameDir).isDir()) {
        lines << tr("The game folder %1 doesn't exist, only the version will be added.").arg(QDir::toNativeSeparators(version.gameDir));
    } else if (!version.isolated) {
        lines << tr("This installation uses a shared game folder. Each imported instance gets its own copy of everything selected below.");
    } else {
        lines << tr("Game folder: %1").arg(QDir::toNativeSeparators(version.gameDir));
    }
    if (version.incomplete) {
        lines << tr("OptiFine or another add-on of this version can't be copied.");
    }
    if (profile.java.maxMemory > 0) {
        lines << tr("Memory: %1 MiB").arg(profile.java.maxMemory);
    }
    return lines.join('\n');
}

void ImportOfficialPage::selectionChanged()
{
    startMeasuring();
    suggestCurrent();
}

void ImportOfficialPage::suggestCurrent()
{
    if (!isOpened) {
        return;
    }

    const auto* profile = current();
    if (!profile) {
        m_details->setText(m_profiles.isEmpty() ? tr("No installations found in %1").arg(QDir::toNativeSeparators(m_directory)) : QString());
        m_dialog->setSuggestedPack();
        return;
    }

    m_details->setText(describe(*profile));
    if (profile->version.minecraftVersion.isEmpty()) {
        m_dialog->setSuggestedPack();
        return;
    }

    ImportOptions options;
    options.worlds = m_worlds->isChecked();
    options.mods = m_mods->isChecked();
    options.resourcePacks = m_resourcePacks->isChecked();
    options.settings = m_settings->isChecked();
    options.launchSettings = m_launchSettings->isChecked();
    m_dialog->setSuggestedPack(profile->name, new ProfileInstallTask(*profile, options));
}

void ImportOfficialPage::startMeasuring()
{
    stopMeasuring();
    updateOptions(nullptr);
    const auto* profile = current();
    const bool launchSettings = !profile || profile->java.maxMemory > 0 || !profile->java.arguments.isEmpty() || !profile->windowSize.isEmpty();
    m_launchSettings->setEnabled(launchSettings);
    if (!profile) {
        return;
    }
    m_cancelMeasuring = std::make_shared<std::atomic_bool>(false);
    m_sizes.setFuture(QtConcurrent::run([profile = *profile, cancelled = m_cancelMeasuring] { return measure(profile, *cancelled); }));
}

void ImportOfficialPage::stopMeasuring()
{
    if (m_cancelMeasuring) {
        *m_cancelMeasuring = true;
    }
    // Drops the pending signal of the previous selection
    m_sizes.setFuture({});
}

void ImportOfficialPage::setSearchTerm(QString term)
{
    m_search->setText(term);
}

QString ImportOfficialPage::getSerachTerm() const
{
    return m_search->text();
}

}  // namespace OfficialImport
