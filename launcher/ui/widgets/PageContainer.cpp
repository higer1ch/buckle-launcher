// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (C) 2022 Sefa Eyeoglu <contact@scrumplex.net>
 *  Copyright (c) 2022 Jamie Mansfield <jmansfield@cadixdev.org>
 *  Copyright (C) 2023 TheKodeToad <TheKodeToad@proton.me>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");
 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */

#include "PageContainer.h"
#include "BuildConfig.h"
#include "PageContainer_p.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QGridLayout>
#include <QLabel>
#include <QLineEdit>
#include <QHeaderView>
#include <QListView>
#include <QMainWindow>
#include <QPushButton>
#include <QScrollArea>
#include <QSortFilterProxyModel>
#include <QStackedLayout>
#include <QStyledItemDelegate>
#include <QUrl>
#include <utility>

#include "settings/SettingsObject.h"

#include "ui/prettyview/ActionStrip.h"
#include "ui/widgets/IconLabel.h"
#include "ui/widgets/ModListView.h"
#include "ui/widgets/WideBar.h"

#include "Application.h"
#include "DesktopServices.h"

class PageEntryFilterModel : public QSortFilterProxyModel {
   public:
    explicit PageEntryFilterModel(QObject* parent = nullptr) : QSortFilterProxyModel(parent) {}

   protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex& sourceParent) const override
    {
        const QString pattern = filterRegularExpression().pattern();
        auto* const model = static_cast<PageModel*>(sourceModel());
        auto* const page = model->pages().at(sourceRow);
        if (!page->shouldDisplay()) {
            return false;
        }
        // Regular contents check, then check page-filter.
        return QSortFilterProxyModel::filterAcceptsRow(sourceRow, sourceParent);
    }
};

PageContainer::PageContainer(BasePageProvider* pageProvider, QString defaultId, QWidget* parent)
    : QWidget(parent)
    , m_proxyModel(new PageEntryFilterModel(this))
    , m_model(new PageModel(this))
{
    createUI();
    useSidebarStyle(true);

    int counter = 0;
    auto pages = pageProvider->getPages();
    for (auto* page : pages) {
        auto* widget = dynamic_cast<QWidget*>(page);
        widget->setParent(this);
        page->stackIndex = m_pageStack->addWidget(widget);
        page->listIndex = counter;
        page->setParentContainer(this);
        counter++;
        page->updateExtraInfo = [this](const QString& id, const QString& info) {
            if (m_currentPage && id == m_currentPage->id()) {
                setHeaderText(m_currentPage->displayName() + info);
            }
        };
    }
    m_model->setPages(pages);

    m_proxyModel->setSourceModel(m_model);
    m_proxyModel->setFilterCaseSensitivity(Qt::CaseInsensitive);

    m_pageList->setIconSize(QSize(pageIconSize, pageIconSize));
    m_pageList->setSelectionMode(QAbstractItemView::SingleSelection);
    m_pageList->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_pageList->setSizeAdjustPolicy(QAbstractScrollArea::AdjustToContents);
    m_pageList->setModel(m_proxyModel);
    connect(m_pageList->selectionModel(), &QItemSelectionModel::currentRowChanged, this, &PageContainer::currentChanged);
    m_pageStack->setStackingMode(QStackedLayout::StackOne);
    m_pageList->setFocus();
    selectPage(std::move(defaultId));
}

bool PageContainer::selectPage(QString pageId)
{
    // now find what we want to have selected...
    auto* page = m_model->findPageEntryById(pageId);
    QModelIndex index;
    if (page) {
        index = m_proxyModel->mapFromSource(m_model->index(page->listIndex));
    }
    if (!index.isValid()) {
        index = m_proxyModel->index(0, 0);
    }
    if (index.isValid()) {
        m_pageList->setCurrentIndex(index);
        return true;
    }
    return false;
}

BasePage* PageContainer::getPage(QString pageId)
{
    return m_model->findPageEntryById(pageId);
}

BasePage* PageContainer::selectedPage() const
{
    return m_currentPage;
}

const QList<BasePage*>& PageContainer::getPages() const
{
    return m_model->pages();
}

void PageContainer::refreshContainer()
{
    m_proxyModel->invalidate();
    if (!m_currentPage->shouldDisplay()) {
        auto index = m_proxyModel->index(0, 0);
        if (index.isValid()) {
            m_pageList->setCurrentIndex(index);
        } else {
            // FIXME: unhandled corner case: what to do when there's no page to select?
        }
    }
}

void PageContainer::createUI()
{
    m_pageStack = new QStackedLayout;
    m_pageList = new PageView;
    m_header = new QLabel();

    QFont headerLabelFont = m_header->font();
    headerLabelFont.setBold(true);
    const int pointSize = headerLabelFont.pointSize();
    if (pointSize > 0) {
        headerLabelFont.setPointSize(pointSize + 2);
    }
    m_header->setFont(headerLabelFont);

    auto* headerHLayout = new QHBoxLayout;
    const int leftMargin = APPLICATION->style()->pixelMetric(QStyle::PM_LayoutLeftMargin);
    headerHLayout->addSpacerItem(new QSpacerItem(leftMargin, 0, QSizePolicy::Fixed, QSizePolicy::Ignored));
    headerHLayout->addWidget(m_header);
    headerHLayout->setContentsMargins(0, 6, 0, 0);

    m_pageStack->setContentsMargins(0, 0, 0, 0);
    m_pageStack->addWidget(new QWidget(this));

    m_layout = new QGridLayout;
    m_layout->addLayout(headerHLayout, 0, 1, 1, 1);
    m_layout->addWidget(m_pageList, 0, 0, 3, 1);
    m_layout->addLayout(m_pageStack, 1, 1, 1, 1);
    m_layout->setColumnStretch(1, 4);
    m_layout->setContentsMargins(0, 0, 0, 0);
    setLayout(m_layout);
}

void PageContainer::retranslate()
{
    if (m_currentPage) {
        setHeaderText(m_currentPage->displayName());
    }

    for (auto* page : m_model->pages()) {
        page->retranslate();
    }
}

void PageContainer::addButtons(QWidget* buttons)
{
    m_layout->addWidget(buttons, 2, 1, 1, 2);
}

void PageContainer::addButtons(QLayout* buttons)
{
    m_layout->addLayout(buttons, 2, 1, 1, 2);
}

void PageContainer::useSidebarStyle(bool sidebar)
{
    m_pageList->setProperty("_kde_side_panel_view", sidebar);
}

void PageContainer::setHeaderText(const QString& text)
{
    m_header->setText(text);
    emit headerChanged(text);
}

QString PageContainer::headerText() const
{
    return m_header->text();
}

void PageContainer::setEmbedded()
{
    m_header->hide();
    m_pageList->setObjectName("pageList");
    m_pageList->setItemDelegate(new PixelPageDelegate(m_pageList));
    m_pageList->setMouseTracking(true);
    m_pageList->setFixedWidth(268);
    m_layout->setSpacing(0);
    // the list takes the whole height, the page and its buttons get margins
    m_layout->removeWidget(m_pageList);
    m_layout->addWidget(m_pageList, 0, 0, 4, 1);
    m_layout->removeItem(m_pageStack);
    m_layout->addLayout(m_pageStack, 1, 2);
    if (auto* buttons = m_layout->itemAtPosition(2, 1)) {
        m_layout->removeItem(buttons);
        m_layout->addItem(buttons, 2, 2);
    }
    m_layout->setColumnStretch(1, 0);
    m_layout->setColumnStretch(2, 1);
    m_layout->setColumnMinimumWidth(1, 12);
    m_layout->setColumnMinimumWidth(3, 12);
    m_layout->setRowMinimumHeight(0, 12);
    m_layout->setRowMinimumHeight(3, 12);
    m_layout->setRowStretch(1, 1);
    setFocusProxy(m_pageList);

    for (auto* page : m_model->pages()) {
        auto* widget = dynamic_cast<QWidget*>(page);
        if (page->id() == "appearance-settings") {
            // the only long page that can't be scrolled by itself
            const int current = m_pageStack->currentIndex();
            auto* area = new QScrollArea(this);
            area->setWidgetResizable(true);
            m_pageStack->removeWidget(widget);
            area->setWidget(widget);
            m_pageStack->insertWidget(page->stackIndex, area);
            m_pageStack->setCurrentIndex(current);
            new TextWrapper(area);
        }
        // a column of buttons would leave too little room for the list
        if (auto* window = qobject_cast<QMainWindow*>(widget)) {
            if (auto* bar = window->findChild<WideBar*>(QString(), Qt::FindDirectChildrenOnly)) {
                bar->hide();
                window->setMenuWidget(new ActionStrip(bar->buttonActions(), window));
            }
            if (auto* list = window->findChild<ModListView*>()) {
                // the check box and the icon are narrower than a usual column
                for (int i = 0; i < 2; i++) {
                    if (list->header()->sectionResizeMode(i) == QHeaderView::Interactive && list->header()->sectionSize(i) == 100)
                        list->header()->resizeSection(i, 76);
                }
            }
        }
        // its text is longer than the column of the versions
        if (auto* button = widget->findChild<QPushButton*>("resourceSelectionButton")) {
            for (auto* grid : widget->findChildren<QGridLayout*>()) {
                const int index = grid->indexOf(button);
                if (index < 0)
                    continue;
                int r, c, rows, columns;
                grid->getItemPosition(index, &r, &c, &rows, &columns);
                grid->removeWidget(button);
                grid->addWidget(button, r, 0, 1, c + 1, Qt::AlignRight);
            }
        }
        for (auto* area : widget->findChildren<QScrollArea*>())
            new TextWrapper(area);
        // rows of switches and buttons, as those over a log, are longer than the page may be
        for (auto* row : widget->findChildren<QHBoxLayout*>()) {
            int switches = 0, buttons = 0, others = 0;
            for (int i = 0; i < row->count(); i++) {
                auto* item = row->itemAt(i);
                if (qobject_cast<QCheckBox*>(item->widget()))
                    switches++;
                else if (qobject_cast<QPushButton*>(item->widget()))
                    buttons++;
                else if (!item->spacerItem())
                    others++;
            }
            if (others || switches + buttons < 2)
                continue;
            if (auto* grid = qobject_cast<QGridLayout*>(row->parent())) {
                int r, c, rows, columns;
                grid->getItemPosition(grid->indexOf(row), &r, &c, &rows, &columns);
                bool alone = true;  // then it may take the room of all columns
                for (int i = 0; i < grid->columnCount(); i++)
                    alone = alone && (!grid->itemAtPosition(r, i) || grid->itemAtPosition(r, i) == row);
                auto* wrapped = WrapLayout::from(row);
                if (alone)
                    grid->addLayout(wrapped, r, 0, rows, grid->columnCount());
                else
                    grid->addLayout(wrapped, r, c, rows, columns);
            } else if (auto* box = qobject_cast<QBoxLayout*>(row->parent())) {
                box->insertLayout(box->indexOf(row), WrapLayout::from(row));
            }
        }
        for (auto* label : widget->findChildren<QLabel*>()) {
            if (!label->wordWrap() && !label->buddy() && label->text().size() > 50)
                label->setWordWrap(true);
        }
    }
}

void PageContainer::showPage(int row)
{
    if (m_currentPage) {
        m_currentPage->closed();
    }
    if (row != -1) {
        m_currentPage = m_model->pages().at(row);
    } else {
        m_currentPage = nullptr;
    }
    if (m_currentPage) {
        m_pageStack->setCurrentIndex(m_currentPage->stackIndex);
        setHeaderText(m_currentPage->displayName());
        m_currentPage->opened();
    } else {
        m_pageStack->setCurrentIndex(0);
        setHeaderText(QString());
    }
}

void PageContainer::help()
{
    if (m_currentPage) {
        QString pageId = m_currentPage->helpPage();
        if (pageId.isEmpty()) {
            return;
        }
        DesktopServices::openUrl(QUrl(BuildConfig.HELP_URL.arg(pageId)));
    }
}

void PageContainer::currentChanged(const QModelIndex& current)
{
    int selectedIndex = current.isValid() ? m_proxyModel->mapToSource(current).row() : -1;

    auto* selected = m_model->pages().at(selectedIndex);
    auto* previous = m_currentPage;

    emit selectedPageChanged(previous, selected);

    showPage(selectedIndex);
}

bool PageContainer::prepareToClose()
{
    if (!saveAll()) {
        return false;
    }
    if (m_currentPage) {
        m_currentPage->closed();
    }
    return true;
}

bool PageContainer::saveAll()
{
    for (auto* page : m_model->pages()) {
        if (!page->apply()) {
            return false;
        }
    }
    return true;
}

void PageContainer::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
    }
    QWidget::changeEvent(event);
}
