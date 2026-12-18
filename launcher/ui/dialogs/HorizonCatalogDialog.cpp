// SPDX-License-Identifier: GPL-3.0-only
#include "HorizonCatalogDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QTextBrowser>
#include <QVBoxLayout>

#include "Markdown.h"
#include "horizon/HorizonInstallTasks.h"
#include "horizon/HorizonMods.h"
#include "horizon/HorizonStore.h"
#include "minecraft/MinecraftInstance.h"
#include "ui/dialogs/ProgressDialog.h"

using namespace Horizon;

std::optional<Catalog::Index> HorizonCatalogDialog::loadIndex(QWidget* parent)
{
    auto task = makeShared<Catalog::LoadIndexTask>();
    ProgressDialog progress(parent);
    progress.execWithTask(task.get());
    if (!task->wasSuccessful()) {
        QMessageBox::warning(parent, tr("Horizon mods"), tr("Could not load Horizon's mod index:\n%1").arg(task->failReason()));
        return std::nullopt;
    }
    return task->index();
}

HorizonCatalogDialog::HorizonCatalogDialog(MinecraftInstance* instance, QWidget* parent, const QString& kind)
    : QDialog(parent), m_instance(instance)
{
    setWindowTitle(tr("Horizon mods for %1").arg(instance->name()));
    resize(900, 600);

    auto layout = new QVBoxLayout(this);
    auto top = new QHBoxLayout();
    m_kind = new QComboBox(this);
    m_kind->addItem(tr("Mods"), "mod");
    m_kind->addItem(tr("Shader packs"), "shader");
    m_kind->addItem(tr("Resource packs"), "resourcepack");
    m_kind->setCurrentIndex(std::max(0, m_kind->findData(kind)));
    m_search = new QLineEdit(this);
    m_search->setPlaceholderText(tr("Search"));
    m_all = new QCheckBox(tr("Show what Buckle can't install"), this);
    top->addWidget(m_kind);
    top->addWidget(m_search, 1);
    top->addWidget(m_all);
    layout->addLayout(top);

    auto split = new QSplitter(this);
    m_list = new QListWidget(split);
    auto right = new QWidget(split);
    auto rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    m_details = new QTextBrowser(right);
    m_details->setOpenExternalLinks(true);
    rightLayout->addWidget(m_details, 1);
    auto row = new QHBoxLayout();
    m_version = new QComboBox(right);
    m_install = new QPushButton(tr("Install"), right);
    row->addWidget(new QLabel(tr("Version:"), right));
    row->addWidget(m_version, 1);
    row->addWidget(m_install);
    rightLayout->addLayout(row);
    split->setStretchFactor(0, 2);
    split->setStretchFactor(1, 3);
    layout->addWidget(split, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);

    connect(m_kind, &QComboBox::currentIndexChanged, this, &HorizonCatalogDialog::filter);
    connect(m_search, &QLineEdit::textChanged, this, &HorizonCatalogDialog::filter);
    connect(m_all, &QCheckBox::toggled, this, &HorizonCatalogDialog::filter);
    connect(m_list, &QListWidget::currentRowChanged, this, &HorizonCatalogDialog::selected);
    connect(m_version, &QComboBox::currentIndexChanged, this, &HorizonCatalogDialog::selected);
    connect(m_install, &QPushButton::clicked, this, &HorizonCatalogDialog::install);

    // the Minecraft version the newest installed build plays
    const auto builds = Store::installedBuilds();
    if (!builds.isEmpty())
        m_gameVersion = readPins(builds.first()).minecraft;

    m_index = loadIndex(parent);
    if (!m_index)
        m_status->setText(tr("The Horizon mod index could not be loaded."));
    filter();
}

QStringList HorizonCatalogDialog::kindsShown() const
{
    const auto kind = m_kind->currentData().toString();
    if (kind == "mod")
        return m_all->isChecked() ? QStringList{ "mod", "native-mod" } : QStringList{ "mod" };
    if (kind == "shader")
        return { "shader", "shaderpack" };
    return { kind };
}

void HorizonCatalogDialog::filter()
{
    m_list->clear();
    if (!m_index)
        return;
    const auto kinds = kindsShown();
    const auto words = m_search->text().trimmed().toLower().split(' ', Qt::SkipEmptyParts);
    QList<const Catalog::Project*> shown;
    for (const auto& p : m_index->projects) {
        if (!kinds.contains(p.kind))
            continue;
        const QString hay = (p.name + " " + p.id + " " + p.summary).toLower();
        bool match = true;
        for (const auto& w : words)
            match &= hay.contains(w);
        if (!match)
            continue;
        if (!m_all->isChecked() && !Catalog::canInstall(p, p.versions.first(), m_gameVersion, nullptr))
            continue;
        if (!m_all->isChecked() && !m_index->revokedReason(p.id, p.versions.first().sha256).isEmpty())
            continue;
        shown << &p;
    }
    std::sort(shown.begin(), shown.end(), [](auto a, auto b) { return a->downloads > b->downloads; });
    for (const auto* p : shown) {
        auto item = new QListWidgetItem(QString("%1\n%2").arg(p->name, p->summary), m_list);
        item->setData(Qt::UserRole, p->id);
        item->setToolTip(p->summary);
    }
    m_status->setText(tr("Shown: %1. Every file is checked against Horizon's signed index before it is installed.").arg(shown.size()));
    if (m_list->count() > 0)
        m_list->setCurrentRow(0);
    else
        selected();
}

const Catalog::Project* HorizonCatalogDialog::current() const
{
    auto item = m_list->currentItem();
    if (!item || !m_index)
        return nullptr;
    return m_index->project(item->data(Qt::UserRole).toString());
}

void HorizonCatalogDialog::selected()
{
    const auto* p = current();
    if (!p) {
        m_details->clear();
        m_version->clear();
        m_install->setEnabled(false);
        return;
    }
    // refill the versions when the project changed
    if (m_version->property("project").toString() != p->id) {
        QSignalBlocker block(m_version);
        m_version->clear();
        for (const auto& v : p->versions)
            m_version->addItem(v.published.isEmpty() ? v.version : QString("%1 (%2)").arg(v.version, v.published), v.version);
        m_version->setProperty("project", p->id);
    }
    const auto* v = &p->versions.first();
    for (const auto& candidate : p->versions)
        if (candidate.version == m_version->currentData().toString())
            v = &candidate;

    QString why;
    bool ok = Catalog::canInstall(*p, *v, m_gameVersion, &why);
    if (auto reason = m_index->revokedReason(p->id, v->sha256); !reason.isEmpty()) {
        ok = false;
        why = tr("Taken down: %1").arg(reason);
    }
    QString head = QString("<h2>%1</h2><p>%2</p><p>").arg(p->name.toHtmlEscaped(), p->summary.toHtmlEscaped());
    head += tr("By %1").arg(p->authors.join(", ").toHtmlEscaped());
    if (!p->license.isEmpty())
        head += " · " + p->license.toHtmlEscaped();
    head += " · " + (p->key.isEmpty() ? tr("not signed by its author") : tr("signed by its author"));
    if (p->downloads > 0)
        head += " · " + tr("%1 downloads").arg(p->downloads);
    if (!p->source.isEmpty())
        head += QString(" · <a href=\"%1\">%2</a>").arg(p->source.toHtmlEscaped(), tr("source"));
    head += "</p>";
    if (!ok)
        head += QString("<p><b>%1</b></p>").arg(why.toHtmlEscaped());
    const auto refused = Mods::refusals(m_instance->gameRoot());
    if (refused.contains(p->id))
        head += QString("<p><b>%1</b></p>")
                    .arg(tr("This game did not load it last time: %1. A newer version may work; if not, it was made for an older Horizon.")
                             .arg(refused.value(p->id))
                             .toHtmlEscaped());
    m_details->setHtml(head + markdownToHTML(p->description));
    m_install->setEnabled(ok);
}

void HorizonCatalogDialog::install()
{
    const auto* p = current();
    if (!p || !m_index)
        return;
    auto task = makeShared<Catalog::InstallTask>(*m_index, p->id, m_version->currentData().toString(), m_instance->gameRoot());
    ProgressDialog progress(this);
    progress.execWithTask(task.get());
    if (task->wasSuccessful()) {
        m_status->setText(tr("Installed %1. It runs the next time the game starts.").arg(p->name));
    } else {
        m_status->setText(task->failReason());
        QMessageBox::warning(this, tr("Not installed"), task->failReason());
    }
}
