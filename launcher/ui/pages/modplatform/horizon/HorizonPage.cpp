// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonPage.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

#include "horizon/HorizonDistUpdateTask.h"
#include "horizon/HorizonInstanceTasks.h"
#include "horizon/HorizonStore.h"
#include "ui/dialogs/HorizonCatalogDialog.h"
#include "ui/dialogs/NewInstanceDialog.h"
#include "ui/dialogs/ProgressDialog.h"

using namespace Horizon;

HorizonPage::HorizonPage(NewInstanceDialog* dialog, QWidget* parent) : QWidget(parent), m_dialog(dialog)
{
    auto layout = new QVBoxLayout(this);
    m_intro = new QLabel(this);
    m_intro->setWordWrap(true);
    m_intro->setOpenExternalLinks(true);
    layout->addWidget(m_intro);

    auto group = new QButtonGroup(this);
    m_empty = new QRadioButton(this);
    m_registryPack = new QRadioButton(this);
    m_filePack = new QRadioButton(this);
    for (auto b : { m_empty, m_registryPack, m_filePack })
        group->addButton(b);
    m_empty->setChecked(true);

    layout->addWidget(m_empty);
    auto buildRow = new QHBoxLayout();
    buildRow->addSpacing(24);
    m_build = new QComboBox(this);
    m_refresh = new QPushButton(this);
    buildRow->addWidget(m_build, 1);
    buildRow->addWidget(m_refresh);
    layout->addLayout(buildRow);

    layout->addWidget(m_registryPack);
    auto packRow = new QHBoxLayout();
    packRow->addSpacing(24);
    m_packs = new QListWidget(this);
    m_loadPacks = new QPushButton(this);
    packRow->addWidget(m_packs, 1);
    packRow->addWidget(m_loadPacks, 0, Qt::AlignTop);
    layout->addLayout(packRow, 1);

    layout->addWidget(m_filePack);
    auto fileRow = new QHBoxLayout();
    fileRow->addSpacing(24);
    m_browse = new QPushButton(this);
    m_fileLabel = new QLabel(this);
    fileRow->addWidget(m_browse);
    fileRow->addWidget(m_fileLabel, 1);
    layout->addLayout(fileRow);

    m_note = new QLabel(this);
    m_note->setWordWrap(true);
    layout->addWidget(m_note);

    connect(group, &QButtonGroup::buttonToggled, this, [this](QAbstractButton*, bool on) {
        if (on)
            suggest();
    });
    connect(m_build, &QComboBox::currentIndexChanged, this, &HorizonPage::suggest);
    connect(m_refresh, &QPushButton::clicked, this, &HorizonPage::refreshBuilds);
    connect(m_loadPacks, &QPushButton::clicked, this, &HorizonPage::loadPacks);
    connect(m_packs, &QListWidget::currentRowChanged, this, [this] {
        m_registryPack->setChecked(true);
        suggest();
    });
    connect(m_browse, &QPushButton::clicked, this, &HorizonPage::choosePackFile);

    retranslate();
}

void HorizonPage::retranslate()
{
    m_intro->setText(
        tr("<b>Horizon</b> is Minecraft: Java Edition %1 rewritten from scratch in Rust by the Horizon project "
           "(<a href=\"https://github.com/horizon-rust/horizon\">github.com/horizon-rust/horizon</a>), not by Mojang. "
           "It uses its own mods: Fabric, Forge and NeoForge mods don't run in it.")
            .arg("26.3"));
    m_empty->setText(tr("A new Horizon instance"));
    m_refresh->setText(tr("Refresh"));
    m_registryPack->setText(tr("A modpack from Horizon's registry"));
    m_loadPacks->setText(tr("Load list"));
    m_filePack->setText(tr("A modpack file (.hpack)"));
    m_browse->setText(tr("Choose..."));
    m_note->setText(tr("Horizon is made from your own copy of the game: it starts only with a Microsoft account that owns "
                       "Minecraft: Java Edition. The first start downloads Horizon and the game files and prepares them "
                       "(a few minutes)."));
    fillBuilds();
}

void HorizonPage::openedImpl()
{
    if (!m_loaded) {
        m_loaded = true;
        // the list of builds is small: fetch it the first time the page opens, quietly if it fails
        auto task = makeShared<DistUpdateTask>(false);
        connect(task.get(), &Task::finished, this, &HorizonPage::fillBuilds);
        m_refreshTask = task;
        task->start();
    }
    fillBuilds();
    suggest();
}

void HorizonPage::refreshBuilds()
{
    auto task = makeShared<DistUpdateTask>(false);
    ProgressDialog progress(this);
    progress.execWithTask(task.get());
    fillBuilds();
}

void HorizonPage::fillBuilds()
{
    const QString was = m_build->currentData().toString();
    QSignalBlocker block(m_build);
    m_build->clear();
    m_build->addItem(tr("The newest build, updated automatically (recommended)"), QString());
    if (auto list = Store::storedList(Dist::Kind::Releases)) {
        const auto archive = Dist::platformArchiveName();
        for (const auto& tag : Dist::parseReleases(*list).tags) {
            if (tag.isGameBuild() && tag.file(archive)) {
                QString text = tr("Stay on %1").arg(tag.title);
                if (Store::isBuildInstalled(tag.tag))
                    text += " " + tr("(downloaded)");
                m_build->addItem(text, tag.tag);
            }
        }
    }
    const int index = m_build->findData(was);
    m_build->setCurrentIndex(index >= 0 ? index : 0);
}

void HorizonPage::loadPacks()
{
    m_index = HorizonCatalogDialog::loadIndex(this);
    m_packs->clear();
    if (!m_index)
        return;
    for (const auto& p : m_index->projects) {
        if (p.kind != "modpack")
            continue;
        auto item = new QListWidgetItem(QString("%1 %2\n%3").arg(p.name, p.versions.first().version, p.summary), m_packs);
        item->setData(Qt::UserRole, p.id);
    }
    if (m_packs->count() == 0) {
        auto item = new QListWidgetItem(tr("Horizon's registry has no modpacks yet."), m_packs);
        item->setFlags(Qt::NoItemFlags);
    }
}

void HorizonPage::choosePackFile()
{
    const auto file = QFileDialog::getOpenFileName(this, tr("Choose a Horizon modpack"), QString(), tr("Horizon modpacks (*.hpack)"));
    if (file.isEmpty())
        return;
    m_packFile = file;
    m_fileLabel->setText(QFileInfo(file).fileName());
    m_filePack->setChecked(true);
    suggest();
}

void HorizonPage::suggest()
{
    if (!isOpened)
        return;
    if (m_empty->isChecked()) {
        m_dialog->setSuggestedPack(tr("Horizon"), new CreationTask(m_build->currentData().toString()));
        return;
    }
    if (m_registryPack->isChecked()) {
        auto item = m_packs->currentItem();
        const auto* project = (item && m_index) ? m_index->project(item->data(Qt::UserRole).toString()) : nullptr;
        if (!project) {
            m_dialog->setSuggestedPack();
            return;
        }
        m_dialog->setSuggestedPack(project->name, project->versions.first().version,
                                   new PackInstallTask(*m_index, project->id, project->versions.first().version));
        return;
    }
    if (m_packFile.isEmpty()) {
        m_dialog->setSuggestedPack();
        return;
    }
    m_dialog->setSuggestedPack(QFileInfo(m_packFile).completeBaseName(), new PackInstallTask(m_packFile));
}
