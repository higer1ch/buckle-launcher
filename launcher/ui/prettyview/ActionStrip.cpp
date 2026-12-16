// SPDX-License-Identifier: GPL-3.0-only
#include "ActionStrip.h"

#include <QAbstractButton>
#include <QCoreApplication>
#include <QEvent>
#include <QLabel>
#include <QMenu>
#include <QScrollArea>
#include <QToolButton>

namespace {
constexpr int SPACING = 6;
constexpr int MAX_ROWS = 2;
}  // namespace

ActionStrip::ActionStrip(const QList<QAction*>& actions, QWidget* parent) : QWidget(parent), m_actions(actions)
{
    QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Fixed);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);

    for (auto* action : m_actions) {
        auto* button = new QToolButton(this);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setFocusPolicy(Qt::TabFocus);
        if (action->objectName().contains("Remove") || action->objectName().contains("Delete"))
            button->setProperty("buckle", "danger");
        else if (action->objectName().contains("Download"))
            button->setProperty("buckle", "primary");
        connect(button, &QToolButton::clicked, action, &QAction::trigger);
        connect(action, &QAction::changed, this, &ActionStrip::sync);
        m_buttons << button;
    }
    m_more = new QToolButton(this);
    m_more->setToolButtonStyle(Qt::ToolButtonTextOnly);
    m_more->setFocusPolicy(Qt::TabFocus);
    m_more->setPopupMode(QToolButton::InstantPopup);
    m_more->setText(tr("More"));
    m_more->setMenu(new QMenu(m_more));
    sync();
}

void ActionStrip::sync()
{
    for (qsizetype i = 0; i < m_actions.size(); i++) {
        auto* action = m_actions[i];
        auto* button = m_buttons[i];
        if (action->menu() && !button->menu()) {
            button->setPopupMode(QToolButton::MenuButtonPopup);
            button->setMenu(action->menu());
        }
        button->setText(action->text());
        button->setToolTip(action->toolTip());
        button->setCheckable(action->isCheckable());
        button->setChecked(action->isChecked());
        button->setEnabled(action->isEnabled());
    }
    updateGeometry();
    arrange(width(), true);
}

int ActionStrip::arrange(int width, bool apply) const
{
    QList<int> shown;
    int height = 0;
    for (qsizetype i = 0; i < m_buttons.size(); i++) {
        if (m_actions[i]->isVisible()) {
            shown << i;
            height = qMax(height, m_buttons[i]->sizeHint().height());
        } else if (apply) {
            m_buttons[i]->hide();
        }
    }
    const int moreWidth = m_more->sizeHint().width();

    // the last row keeps room for "More" if the rest doesn't fit into it
    const auto place = [&](bool withMore) {
        int x = 0, row = 0;
        qsizetype i = 0;
        for (; i < shown.size(); i++) {
            auto* button = m_buttons[shown[i]];
            const int w = button->sizeHint().width();
            const auto limit = [&] { return withMore && row == MAX_ROWS - 1 ? width - moreWidth - SPACING : width; };
            if (x > 0 && x + w > limit()) {
                if (row == MAX_ROWS - 1)
                    break;
                row++;
                x = 0;
            }
            if (x + w > limit() && row == MAX_ROWS - 1 && withMore)
                break;
            if (apply) {
                button->setGeometry(x, row * (height + SPACING), w, height);
                button->show();
            }
            x += w + SPACING;
        }
        return std::make_tuple(i, x, row);
    };

    auto [count, x, row] = place(false);
    const bool more = count < shown.size();
    if (more)
        std::tie(count, x, row) = place(true);
    if (apply) {
        m_more->menu()->clear();
        for (auto i = count; i < shown.size(); i++) {
            m_buttons[shown[i]]->hide();
            m_more->menu()->addAction(m_actions[shown[i]]);
        }
        m_more->setVisible(more);
        if (more)
            m_more->setGeometry(x, row * (height + SPACING), moreWidth, height);
    }
    return shown.isEmpty() ? 0 : (row + 1) * (height + SPACING) + 2;
}

int ActionStrip::heightForWidth(int width) const
{
    return arrange(width, false);
}

QSize ActionStrip::sizeHint() const
{
    const int width = qMax(400, this->width());
    return { width, heightForWidth(width) };
}

QSize ActionStrip::minimumSizeHint() const
{
    return { 300, heightForWidth(qMax(300, width())) };
}

void ActionStrip::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    arrange(width(), true);
    if (height() != heightForWidth(width()))
        updateGeometry();
}

bool ActionStrip::event(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
        m_more->setText(tr("More"));
    else if (event->type() == QEvent::StyleChange || event->type() == QEvent::Show)
        arrange(width(), true);
    return QWidget::event(event);
}

TextWrapper::TextWrapper(QScrollArea* area) : QObject(area), m_area(area)
{
    area->viewport()->installEventFilter(this);
    if (area->widget())
        area->widget()->installEventFilter(this);
    wrap();
}

bool TextWrapper::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::Show || event->type() == QEvent::LanguageChange ||
        (event->type() == QEvent::Resize && object == m_area->viewport()))
        QMetaObject::invokeMethod(this, &TextWrapper::wrap, Qt::QueuedConnection);
    return false;
}

void TextWrapper::wrap()
{
    if (!m_area->widget())
        return;
    const int room = m_area->viewport()->width() - 90;  // margins of the groups and the box itself
    if (room < 200)
        return;
    QList<QWidget*> changed;
    for (auto* button : m_area->widget()->findChildren<QAbstractButton*>()) {
        if (!button->inherits("QCheckBox") && !button->inherits("QRadioButton"))
            continue;
        const QFontMetrics metrics(button->font());
        QString text, line;
        for (const auto& word : button->text().replace('\n', ' ').split(' ')) {
            const QString longer = line.isEmpty() ? word : line + ' ' + word;
            if (!line.isEmpty() && metrics.horizontalAdvance(longer) > room) {
                text += line + '\n';
                line = word;
            } else {
                line = longer;
            }
        }
        text += line;
        if (text != button->text()) {
            button->setText(text);
            changed << button;
        }
    }
    for (auto* label : m_area->widget()->findChildren<QLabel*>()) {
        if (!label->wordWrap() && QFontMetrics(label->font()).horizontalAdvance(label->text()) > room / 3) {
            label->setWordWrap(true);
            changed << label;
        }
    }
    // layouts of a page that isn't shown yet would keep the old heights
    for (auto* widget : changed) {
        for (auto* parent = widget->parentWidget(); parent && parent != m_area->viewport(); parent = parent->parentWidget()) {
            if (parent->layout())
                parent->layout()->invalidate();
            parent->updateGeometry();
        }
    }
    if (!changed.isEmpty())
        QCoreApplication::postEvent(m_area->widget(), new QEvent(QEvent::LayoutRequest));
}

WrapLayout* WrapLayout::from(QLayout* row)
{
    auto* layout = new WrapLayout;
    layout->setSpacing(SPACING);
    while (auto* item = row->takeAt(0)) {
        if (auto* widget = item->widget())
            layout->addWidget(widget);
        delete item;
    }
    return layout;
}

QSize WrapLayout::sizeHint() const
{
    int width = 0, height = 0;
    for (auto* item : m_items) {
        width += item->sizeHint().width() + SPACING;
        height = qMax(height, item->sizeHint().height());
    }
    return { width, qMax(height, m_height) };
}

QSize WrapLayout::minimumSize() const
{
    QSize size(0, m_height);
    for (auto* item : m_items)
        size = size.expandedTo(item->minimumSize());
    return size;
}

void WrapLayout::setGeometry(const QRect& rect)
{
    QLayout::setGeometry(rect);
    const int height = arrange(rect, true);
    if (height == m_height)
        return;
    m_height = height;
    // not now: the outer layout is in the middle of placing its items
    QMetaObject::invokeMethod(this, [this] { update(); }, Qt::QueuedConnection);
}

int WrapLayout::arrange(const QRect& rect, bool apply) const
{
    int x = rect.x(), y = rect.y(), height = 0;
    for (auto* item : m_items) {
        if (item->isEmpty())
            continue;
        const QSize hint = item->sizeHint();
        if (x > rect.x() && x + hint.width() > rect.right() + 1) {
            x = rect.x();
            y += height + SPACING;
            height = 0;
        }
        if (apply)
            item->setGeometry({ QPoint(x, y), hint });
        x += hint.width() + SPACING;
        height = qMax(height, hint.height());
    }
    return y + height - rect.y();
}
