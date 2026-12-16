// SPDX-License-Identifier: GPL-3.0-only
#include "ScreenHost.h"

#include <QAbstractButton>
#include <QApplication>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHash>
#include <QKeyEvent>
#include <QLabel>
#include <QMainWindow>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QTimer>
#include <QVBoxLayout>
#include <QWheelEvent>
#include <QWizard>

#include "BuildConfig.h"
#include "ui/InstanceWindow.h"
#include "ui/dialogs/NewInstanceDialog.h"
#include "ui/pagedialog/PageDialog.h"
#include "ui/pages/BasePage.h"
#include "ui/prettyview/PixelStyle.h"
#include "ui/widgets/PageContainer.h"

using namespace PixelStyle;

namespace {

/// "Back" and Esc save the settings, the same as the close button of the settings window. False: they discard the changes.
constexpr bool BACK_SAVES_SETTINGS = true;

constexpr int HEADER_HEIGHT = 52;
constexpr int PLAQUE_HEADER_HEIGHT = 44;
constexpr int PLAQUE_MARGIN = 12;
constexpr int PLAQUE_MIN_WIDTH = 500;
constexpr int PLAQUE_MAX_TEXT_WIDTH = 640;

/// Qt has no translations of its buttons here
void translateButtons(QWidget* window)
{
    const QHash<QString, QString> texts = {
        { "Yes", ScreenHost::tr("Yes") },       { "No", ScreenHost::tr("No") },       { "OK", ScreenHost::tr("OK") },
        { "Cancel", ScreenHost::tr("Cancel") }, { "Close", ScreenHost::tr("Close") }, { "Abort", ScreenHost::tr("Abort") },
        { "Retry", ScreenHost::tr("Retry") },   { "Ignore", ScreenHost::tr("Ignore") }, { "Help", ScreenHost::tr("Help") },
        { "Skip", ScreenHost::tr("Skip") },
    };
    for (auto* button : window->findChildren<QPushButton*>()) {
        const auto text = texts.constFind(button->text().remove('&'));
        if (text != texts.constEnd())
            button->setText(*text);
    }
}

/// Strip of leather with two seams
void drawLeatherHeader(QPainter& p, const QRect& rect)
{
    static const QPixmap leather = scaled("leather.png", 4);
    p.fillRect(rect, DARK_LEATHER);
    p.drawTiledPixmap(rect, leather);
    p.fillRect(rect, QColor(0, 0, 0, 70));
    QPen pen(QColor(0xb9, 0x8a, 0x5c, 0xa0), 2);
    pen.setDashPattern({ 4, 2 });
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawLine(rect.left(), rect.top() + 3, rect.right(), rect.top() + 3);
    p.drawLine(rect.left(), rect.bottom() - 4, rect.right(), rect.bottom() - 4);
    p.fillRect(rect.left(), rect.bottom() - 1, rect.width(), 2, Qt::black);
}

/// Header of a screen: the part before the colon is the section, the rest is the page
class ScreenHeader : public QWidget {
   public:
    explicit ScreenHeader(QWidget* parent) : QWidget(parent) { setFixedHeight(HEADER_HEIGHT); }

    void setTitle(const QString& section, const QString& page)
    {
        m_section = page.isEmpty() ? section : section + ": ";
        m_page = page;
        update();
    }
    void setTitleArea(QWidget* area) { m_area = area; }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        drawLeatherHeader(p, rect());
        p.setFont(pixelFont(16));
        QRect area = m_area->geometry();
        const int width = QFontMetrics(p.font()).horizontalAdvance(m_section);
        drawPixelText(p, area, Qt::AlignLeft | Qt::AlignVCenter, m_section, m_page.isEmpty() ? CREAM : QColor(0xe0, 0xc3, 0x9c));
        if (area.width() > width)
            drawPixelText(p, area.adjusted(width, 0, 0, 0), Qt::AlignLeft | Qt::AlignVCenter, m_page, CREAM);
    }

   private:
    QString m_section, m_page;
    QWidget* m_area = nullptr;
};

}  // namespace

/// One screen or plaque. Covers everything below it.
class ScreenLayer : public QWidget {
   public:
    ScreenLayer(ScreenHost* host, QWidget* content)
        : QWidget(host)
        , m_host(host)
        , m_content(content)
        , m_origin(content->parentWidget())
        , m_originFlags(content->windowFlags())
        , m_pages(content->findChild<PageContainer*>(QString(), Qt::FindDirectChildrenOnly))
        , m_isScreen(m_pages || content->inherits("QMainWindow") || content->inherits("SkinManageDialog"))
        , m_openedSize(content->testAttribute(Qt::WA_Resized) ? content->size() : QSize())
    {
        setObjectName(m_isScreen ? "screen" : "plaque");
        setAttribute(Qt::WA_NoMousePropagation);
        setFocusPolicy(Qt::ClickFocus);
        if (m_origin)
            connect(m_origin, &QObject::destroyed, content, &QWidget::hide, Qt::QueuedConnection);
        connect(content, &QObject::destroyed, this, [this] { m_host->dismiss(this); });

        if (m_isScreen)
            createScreen();
        else
            createPlaque();
        content->setParent(m_isScreen ? static_cast<QWidget*>(this) : m_clip.data(), Qt::Widget);
        if (m_isScreen)
            layout()->addWidget(content);
        content->installEventFilter(this);
        translateButtons(content);
        updateTitle();
    }

    ~ScreenLayer() override
    {
        if (m_content) {
            m_content->removeEventFilter(this);
            m_content->disconnect(this);
        }
    }

    QWidget* content() const { return m_content; }
    QWidget* origin() const { return m_origin; }
    Qt::WindowFlags originFlags() const { return m_originFlags; }
    bool isScreen() const { return m_isScreen; }
    /// An exec() may wait for its result
    bool isDialog() const { return m_content && m_content->inherits("QDialog"); }

    void rememberFocus()
    {
        auto* focus = QApplication::focusWidget();
        if (focus && isAncestorOf(focus))
            m_lastFocus = focus;
    }

    void restoreFocus()
    {
        if (m_lastFocus && m_lastFocus->isVisible() && m_lastFocus->isEnabled() && isAncestorOf(m_lastFocus)) {
            m_lastFocus->setFocus();
            return;
        }
        if (auto* box = qobject_cast<QMessageBox*>(m_content.data())) {
            QAbstractButton* button = box->defaultButton();
            if (!button)
                button = box->escapeButton();
            if (!button)
                button = box->buttons().value(0);
            if (button) {
                button->setFocus();
                return;
            }
        }
        if (m_pages) {
            m_pages->setFocus();  // goes to the list of pages
            return;
        }
        for (auto* widget = m_content->nextInFocusChain(); widget && widget != m_content; widget = widget->nextInFocusChain()) {
            if (m_content->isAncestorOf(widget) && widget->focusPolicy() & Qt::TabFocus && widget->isVisible() && widget->isEnabled()) {
                widget->setFocus();
                return;
            }
        }
        setFocus();
    }

    void arrange()
    {
        if (m_isScreen || !m_content)
            return;
        auto* box = qobject_cast<QMessageBox*>(m_content.data());
        if (box) {  // it fixes its own size
            box->setMinimumSize(0, 0);
            box->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
            for (auto* label : box->findChildren<QLabel*>()) {
                if (label->pixmap().isNull())
                    label->setWordWrap(true);
            }
        }
        const QSize room(width() - 48 - 2 * PLAQUE_MARGIN, height() - 48 - PLAQUE_HEADER_HEIGHT - 2 * PLAQUE_MARGIN);
        if (m_content->sizeHint().width() > room.width()) {
            for (auto* label : m_content->findChildren<QLabel*>()) {
                if (label->pixmap().isNull() && label->sizeHint().width() > room.width() / 2)
                    label->setWordWrap(true);
            }
        }
        QSize size = m_content->sizeHint().expandedTo(m_content->minimumSizeHint());
        if (!box)
            size = size.expandedTo(m_openedSize);
        if (box)
            size.setWidth(qBound(PLAQUE_MIN_WIDTH, size.width(), PLAQUE_MAX_TEXT_WIDTH));
        size = size.expandedTo(m_content->minimumSize()).boundedTo(m_content->maximumSize());
        // it must not jump while the text of a progress changes
        size.setWidth(qMax(size.width(), m_plaque.isEmpty() ? PLAQUE_MIN_WIDTH : m_plaque.width() - 2 * PLAQUE_MARGIN));
        size = size.boundedTo(room);
        if (m_content->hasHeightForWidth())
            size.setHeight(qMin(qMax(size.height(), m_content->heightForWidth(size.width())), room.height()));

        // a dialog that can't be squeezed into a small window is scrolled, its buttons would be out of reach otherwise
        const int needed = qMax(m_content->minimumSizeHint().height(), m_content->minimumHeight());
        const bool scrolls = needed > size.height();
        const int barWidth = scrolls ? m_scroll->sizeHint().width() + 4 : 0;
        size.setWidth(qMin(size.width() + barWidth, room.width()));

        const QSize whole(size.width() + 2 * PLAQUE_MARGIN, size.height() + PLAQUE_HEADER_HEIGHT + 2 * PLAQUE_MARGIN);
        m_plaque = QRect(QPoint((width() - whole.width()) / 2, (height() - whole.height()) / 2), whole);
        const QRect inner(m_plaque.topLeft() + QPoint(PLAQUE_MARGIN, PLAQUE_HEADER_HEIGHT + PLAQUE_MARGIN), size);
        m_clip->setGeometry(inner.adjusted(0, 0, -barWidth, 0));
        m_scroll->setVisible(scrolls);
        m_scroll->setGeometry(inner.adjusted(inner.width() - barWidth + 4, 0, 0, 0));
        m_scroll->setPageStep(size.height());
        m_scroll->setSingleStep(30);
        m_scroll->setRange(0, scrolls ? needed - size.height() : 0);
        m_content->setGeometry(0, -m_scroll->value(), m_clip->width(), qMax(needed, size.height()));
        update();
    }

   protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (object != m_content)
            return QWidget::eventFilter(object, event);
        switch (event->type()) {
            case QEvent::HideToParent:
                m_host->dismiss(this);
                break;
            case QEvent::ShowToParent:
                m_host->show(this);  // exec() of the same dialog once more
                break;
            case QEvent::WindowTitleChange:
                updateTitle();
                break;
            case QEvent::LayoutRequest:
                arrangeLater();
                // the message box would go back to its fixed size
                return !m_isScreen && m_content->inherits("QMessageBox");
            case QEvent::Move:
            case QEvent::Resize:
                if (!m_isScreen && m_content->pos() != QPoint(0, -m_scroll->value()))
                    arrangeLater();
                break;
            case QEvent::KeyPress:
                if (m_isScreen && static_cast<QKeyEvent*>(event)->matches(QKeySequence::Cancel)) {
                    m_host->goBack(this);
                    return true;
                }
                break;
            default:
                break;
        }
        return QWidget::eventFilter(object, event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->matches(QKeySequence::Cancel) && m_content) {
            if (m_isScreen)
                m_host->goBack(this);
            else
                QCoreApplication::sendEvent(m_content, event);
        }
        event->accept();  // nothing below may react
    }

    void resizeEvent(QResizeEvent*) override { arrange(); }

    void wheelEvent(QWheelEvent* event) override
    {
        if (m_scroll && m_scroll->isVisible())
            QCoreApplication::sendEvent(m_scroll, event);
        event->accept();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (m_isScreen) {
            p.fillRect(rect(), BACKGROUND);
            return;
        }
        p.fillRect(rect(), QColor(0, 0, 0, 165));
        p.fillRect(m_plaque.adjusted(-2, -2, 2, 2), Qt::black);
        p.fillRect(m_plaque, SIDE);
        const QRect header(m_plaque.topLeft(), QSize(m_plaque.width(), PLAQUE_HEADER_HEIGHT));
        drawLeatherHeader(p, header);
        p.setFont(pixelFont(16));
        drawPixelText(p, header.adjusted(16, 0, -16, 0), Qt::AlignLeft | Qt::AlignVCenter, m_title, CREAM);
    }

   private:
    void createPlaque()
    {
        m_clip = new QWidget(this);
        m_scroll = new QScrollBar(Qt::Vertical, this);
        m_scroll->hide();
        connect(m_scroll, &QScrollBar::valueChanged, this, [this](int value) {
            if (m_content)
                m_content->move(0, -value);
        });
        // Tab leads to what is out of sight
        connect(qApp, &QApplication::focusChanged, this, [this](QWidget*, QWidget* now) {
            if (!now || !m_content || !m_scroll->isVisible() || !m_content->isAncestorOf(now))
                return;
            const int top = now->mapTo(m_clip.data(), QPoint()).y();
            if (top < 0)
                m_scroll->setValue(m_scroll->value() + top - 8);
            else if (top + now->height() > m_clip->height())
                m_scroll->setValue(m_scroll->value() + top + now->height() - m_clip->height() + 8);
        });
    }

    void createScreen()
    {
        m_header = new ScreenHeader(this);
        auto* back = new QPushButton(QIcon(":/buckle_view/left.png"), ScreenHost::tr("Back"), m_header);
        back->setIconSize({ 12, 12 });
        back->setToolTip(ScreenHost::tr("Go back (Esc)"));
        back->setCursor(Qt::PointingHandCursor);
        back->setAutoDefault(false);
        connect(back, &QPushButton::clicked, this, [this] { m_host->goBack(this); });
        auto* area = new QWidget(m_header);
        area->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
        area->setAttribute(Qt::WA_TransparentForMouseEvents);
        m_header->setTitleArea(area);

        auto* row = new QHBoxLayout(m_header);
        row->setContentsMargins(12, 8, 12, 8);
        row->setSpacing(8);
        row->addWidget(back);
        row->addWidget(area, 1);

        auto* column = new QVBoxLayout(this);
        column->setContentsMargins(0, 0, 0, 0);
        column->setSpacing(0);
        column->addWidget(m_header);

        auto* window = qobject_cast<InstanceWindow*>(m_content.data());
        if (window) {
            m_pages = window->embed();
            for (auto* button : window->headerButtons())
                row->addWidget(button);
        }
        if (!m_pages)
            return;

        m_pages->setEmbedded();
        if (auto* dialog = qobject_cast<NewInstanceDialog*>(m_content.data()))
            dialog->embed();
        m_help = new QPushButton(ScreenHost::tr("Help"), m_header);
        m_help->setAutoDefault(false);
        connect(m_help, &QPushButton::clicked, m_pages, &PageContainer::help);
        connect(m_pages, &PageContainer::headerChanged, this, [this] { updateTitle(); });
        row->addWidget(m_help);

        // "Back" replaces the buttons that only close the window
        auto boxes = m_content->findChildren<QDialogButtonBox*>(QString(), Qt::FindDirectChildrenOnly);
        boxes += m_pages->findChildren<QDialogButtonBox*>(QString(), Qt::FindDirectChildrenOnly);
        for (auto* buttons : boxes) {
            if (qobject_cast<PageDialog*>(m_content.data())) {
                buttons->hide();
                continue;
            }
            buttons->setContentsMargins(0, 0, 0, 0);
            for (const auto which : { QDialogButtonBox::Help, QDialogButtonBox::Cancel }) {
                if (auto* button = buttons->button(which))
                    button->hide();
            }
        }
    }

    void updateTitle()
    {
        if (!m_content)
            return;
        m_title = m_content->windowTitle();
        if (qobject_cast<PageDialog*>(m_content.data()))
            m_title = ScreenHost::tr("Settings");
        else if (qobject_cast<NewInstanceDialog*>(m_content.data()))
            m_title = ScreenHost::tr("Add instance");
        if (m_title.isEmpty())
            m_title = BuildConfig.LAUNCHER_DISPLAYNAME;
        if (m_header)
            m_header->setTitle(m_title, m_pages ? m_pages->headerText() : QString());
        if (m_help)
            m_help->setVisible(m_pages->selectedPage() && !m_pages->selectedPage()->helpPage().isEmpty());
        update();
    }

    void arrangeLater()
    {
        if (m_isScreen || m_arranging)
            return;
        m_arranging = true;
        QTimer::singleShot(0, this, [this] {
            arrange();
            m_arranging = false;
        });
    }

    ScreenHost* m_host;
    QPointer<QWidget> m_content;
    QPointer<QWidget> m_origin;
    Qt::WindowFlags m_originFlags;
    QPointer<PageContainer> m_pages;
    bool m_isScreen;
    QSize m_openedSize;
    QPointer<QWidget> m_lastFocus;
    QString m_title;
    QRect m_plaque;
    bool m_arranging = false;
    ScreenHeader* m_header = nullptr;
    QPushButton* m_help = nullptr;
    QPointer<QWidget> m_clip;
    QScrollBar* m_scroll = nullptr;
};

ScreenHost::ScreenHost(QMainWindow* window) : QWidget(window), m_window(window)
{
    setObjectName("screenHost");
    setPalette(PixelStyle::palette());
    setFont(pixelFont(16));
    setStyleSheet(PixelStyle::styleSheet());
    hide();
    // sees all windows of the launcher, and the main window among them
    qApp->installEventFilter(this);
}

ScreenHost::~ScreenHost()
{
    qApp->removeEventFilter(this);
    // these may be on the stack of a waiting function
    for (auto* layer : m_layers) {
        if (auto* content = layer->content()) {
            content->removeEventFilter(layer);
            if (layer->isDialog())
                content->setParent(nullptr);
        }
    }
    m_layers.clear();
}

ScreenHost* ScreenHost::showing(const QWidget* content)
{
    for (auto* widget = content ? content->parentWidget() : nullptr; widget; widget = widget->parentWidget()) {
        if (auto* host = qobject_cast<ScreenHost*>(widget))
            return host;
    }
    return nullptr;
}

bool ScreenHost::wants(const QWidget* window) const
{
    if (!m_catching || m_adopting || !m_window->isVisible() || m_window->isMinimized())
        return false;
    if (!qobject_cast<const InstanceWindow*>(window)) {
        // file pickers are drawn by the system, and the updater replaces the launcher itself
        if (!qobject_cast<const QDialog*>(window) || qobject_cast<const QFileDialog*>(window) || qobject_cast<const QWizard*>(window) ||
            window->testAttribute(Qt::WA_DontShowOnScreen) || window->inherits("QProgressDialog") || window->inherits("QColorDialog") ||
            window->inherits("QFontDialog") || window->inherits("UpdateAvailableDialog"))
            return false;
    }
    // a question of another window belongs to that window
    return !window->parentWidget() || window->parentWidget()->window() == m_window;
}

bool ScreenHost::eventFilter(QObject* object, QEvent* event)
{
    if (event->type() == QEvent::Show && object->isWidgetType()) {
        // The window exists already but isn't on the screen yet. Once it is a child, there is nothing left to show.
        auto* widget = static_cast<QWidget*>(object);
        if (widget->isWindow() && !event->spontaneous() && wants(widget)) {
            adopt(widget);
            return true;
        }
    } else if (object == m_window && event->type() == QEvent::Resize) {
        setGeometry(m_window->rect());
        for (auto* layer : m_layers)
            layer->setGeometry(rect());
    } else if (object == m_window && event->type() == QEvent::KeyPress && !m_layers.isEmpty()) {
        // the focus can get lost, for example when the focused button becomes disabled
        auto* focus = m_window->focusWidget();
        if (!focus || !focus->isEnabled() || !isAncestorOf(focus)) {
            QCoreApplication::sendEvent(m_layers.last(), event);
            return true;
        }
    }
    return false;
}

void ScreenHost::adopt(QWidget* window)
{
    m_adopting = true;
    show(new ScreenLayer(this, window));
    window->show();
    m_adopting = false;
    updateLayers();
}

void ScreenHost::show(ScreenLayer* layer)
{
    if (m_layers.contains(layer))
        return;
    if (m_layers.isEmpty())
        m_lastFocus = QApplication::focusWidget();
    else
        m_layers.last()->rememberFocus();

    // a window that comes by itself doesn't cover a question that waits for an answer
    qsizetype position = m_layers.size();
    if (!layer->isDialog()) {
        while (position > 0 && !m_layers[position - 1]->isScreen())
            position--;
    }
    m_layers.insert(position, layer);
    if (!m_adopting)
        updateLayers();
}

void ScreenHost::updateLayers()
{
    if (m_layers.isEmpty()) {
        hide();
        m_window->centralWidget()->setEnabled(true);
        if (m_lastFocus && m_lastFocus->isVisible())
            m_lastFocus->setFocus();
        return;
    }
    // Disabled widgets get no focus, and their shortcuts don't work
    m_window->centralWidget()->setEnabled(false);
    setGeometry(m_window->rect());
    raise();
    QWidget::show();
    for (auto* layer : m_layers) {
        layer->setGeometry(rect());
        layer->raise();
        layer->show();
        layer->setEnabled(layer == m_layers.last());
    }
    m_layers.last()->arrange();
    m_layers.last()->restoreFocus();
}

void ScreenHost::dismiss(ScreenLayer* layer)
{
    if (!m_layers.removeOne(layer))
        return;
    layer->hide();
    updateLayers();
    // not now: the window is in the middle of closing
    QTimer::singleShot(0, layer, [this, layer] { release(layer); });
}

void ScreenHost::release(ScreenLayer* layer)
{
    if (m_layers.contains(layer))
        return;  // opened again
    if (auto* content = layer->content()) {
        content->removeEventFilter(layer);
        if (layer->isDialog())
            content->setParent(layer->origin(), layer->originFlags());  // as it was, the caller may still need it
    }
    layer->deleteLater();
}

void ScreenHost::goBack(ScreenLayer* layer)
{
    auto* content = layer->content();
    if (!content || !isOnTop(content))
        return;
    if (auto* settings = qobject_cast<PageDialog*>(content); settings && !BACK_SAVES_SETTINGS)
        settings->QDialog::reject();
    else
        content->close();
}

void ScreenHost::activate(QWidget* content)
{
    for (auto* layer : m_layers) {
        if (layer->content() == content && m_layers.last() != layer) {
            m_layers.last()->rememberFocus();
            m_layers.removeOne(layer);
            show(layer);
            return;
        }
    }
}

bool ScreenHost::isOnTop(const QWidget* content) const
{
    return !m_layers.isEmpty() && m_layers.last()->content() == content;
}

bool ScreenHost::closeAll()
{
    while (!m_layers.isEmpty()) {
        auto* layer = m_layers.last();
        if (!layer->isScreen())
            return false;  // a question or a running task, it blocked the window before too
        const bool waiting = layer->isDialog();
        layer->content()->close();
        if (!m_layers.isEmpty() && m_layers.last() == layer)
            return false;  // it refused
        if (waiting) {
            // the function that opened this screen has to return first
            QTimer::singleShot(0, m_window, &QWidget::close);
            return false;
        }
    }
    return true;
}
