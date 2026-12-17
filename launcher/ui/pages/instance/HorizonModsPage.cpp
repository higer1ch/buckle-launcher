// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonModsPage.h"

#include <QColor>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include "DesktopServices.h"
#include "FileSystem.h"
#include "horizon/HorizonMods.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/dialogs/HorizonCatalogDialog.h"

namespace {
enum Column { ColName, ColVersion, ColId, ColNote };
}

HorizonModsPage::HorizonModsPage(MinecraftInstance* instance, QWidget* parent) : QWidget(parent), m_instance(instance)
{
    auto layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);

    auto left = new QVBoxLayout();
    m_hint = new QLabel(this);
    m_hint->setWordWrap(true);
    left->addWidget(m_hint);
    m_list = new QTreeWidget(this);
    m_list->setRootIsDecorated(false);
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setColumnCount(4);
    m_list->header()->setStretchLastSection(true);
    for (int column : { ColVersion, ColId })
        m_list->header()->setSectionResizeMode(column, QHeaderView::ResizeToContents);
    left->addWidget(m_list);
    layout->addLayout(left, 1);

    auto buttons = new QVBoxLayout();
    m_browse = new QPushButton(this);
    m_remove = new QPushButton(this);
    m_folder = new QPushButton(this);
    m_refresh = new QPushButton(this);
    for (auto b : { m_browse, m_remove, m_folder, m_refresh })
        buttons->addWidget(b);
    buttons->addStretch(1);
    layout->addLayout(buttons);

    connect(m_browse, &QPushButton::clicked, this, &HorizonModsPage::browse);
    connect(m_remove, &QPushButton::clicked, this, &HorizonModsPage::removeSelected);
    connect(m_folder, &QPushButton::clicked, this, &HorizonModsPage::openFolder);
    connect(m_refresh, &QPushButton::clicked, this, &HorizonModsPage::refresh);
    connect(m_list, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem* item, int column) {
        if (m_filling || column != ColName)
            return;
        const auto id = item->data(ColName, Qt::UserRole).toString();
        Horizon::Mods::setEnabled(m_instance->gameRoot(), id, item->checkState(ColName) == Qt::Checked);
    });

    retranslate();
}

void HorizonModsPage::retranslate()
{
    m_list->setHeaderLabels({ tr("Mod"), tr("Version"), tr("ID"), tr("Note") });
    m_hint->setText(tr("Horizon's own mods (.hmod). A ticked mod runs the next time the game starts. "
                       "Fabric, Forge and NeoForge jars don't run in Horizon."));
    m_browse->setText(tr("Browse Horizon mods..."));
    m_remove->setText(tr("Remove"));
    m_folder->setText(tr("Open folder"));
    m_refresh->setText(tr("Refresh"));
}

void HorizonModsPage::refresh()
{
    m_filling = true;
    m_list->clear();
    const auto refused = Horizon::Mods::refusals(m_instance->gameRoot());
    for (const auto& mod : Horizon::Mods::scan(m_instance->gameRoot())) {
        auto item = new QTreeWidgetItem(m_list);
        item->setText(ColName, mod.manifest.name);
        item->setText(ColVersion, mod.manifest.version);
        item->setText(ColId, mod.manifest.id);
        QString note;
        if (!mod.readable)
            note = tr("Can't be read: %1").arg(mod.problem);
        else if (mod.manifest.native)
            note = tr("Native mod: needs building, which Buckle can't do yet");
        if (mod.enabled && refused.contains(mod.manifest.id)) {
            note = tr("The game did not load it last time: %1").arg(refused.value(mod.manifest.id));
            item->setForeground(ColNote, QColor(0xE0, 0x6C, 0x5C));
            item->setToolTip(ColNote, note + "\n\n" + tr("Usually the mod was made for an older Horizon: look for a newer version, or ask its author."));
        }
        item->setText(ColNote, note);
        item->setToolTip(ColName, mod.manifest.description);
        item->setData(ColName, Qt::UserRole, mod.manifest.id);
        item->setData(ColVersion, Qt::UserRole, mod.path);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(ColName, mod.enabled ? Qt::Checked : Qt::Unchecked);
    }
    // the pixel style leaves the check box out of the size hint: measure the names here
    int nameWidth = m_list->fontMetrics().horizontalAdvance(m_list->headerItem()->text(ColName));
    for (int i = 0; i < m_list->topLevelItemCount(); ++i)
        nameWidth = std::max(nameWidth, m_list->fontMetrics().horizontalAdvance(m_list->topLevelItem(i)->text(ColName)));
    m_list->setColumnWidth(ColName, nameWidth + 48);
    m_filling = false;
}

void HorizonModsPage::browse()
{
    HorizonCatalogDialog dialog(m_instance, this);
    dialog.exec();
    refresh();
}

void HorizonModsPage::removeSelected()
{
    const auto items = m_list->selectedItems();
    if (items.isEmpty())
        return;
    QStringList names;
    for (auto item : items)
        names << item->text(ColName);
    auto answer = QMessageBox::question(this, tr("Remove mods"),
                                        tr("Move these mods to the recycle bin?\n\n%1").arg(names.join('\n')));
    if (answer != QMessageBox::Yes)
        return;
    for (auto item : items) {
        const auto path = item->data(ColVersion, Qt::UserRole).toString();
        if (!FS::trash(path))
            FS::deletePath(path);
        Horizon::Mods::setEnabled(m_instance->gameRoot(), item->data(ColName, Qt::UserRole).toString(), false);
    }
    refresh();
}

void HorizonModsPage::openFolder()
{
    DesktopServices::openPath(Horizon::Mods::modsDir(m_instance->gameRoot()), true);
}
