// SPDX-License-Identifier: GPL-3.0-only
#include "PixelMenu.h"

#include <QPaintEvent>
#include <QPainter>
#include <QPointer>
#include <QTextLayout>

#include "ui/prettyview/PixelStyle.h"

using namespace PixelStyle;

namespace {

constexpr const char* ICON_PROPERTY = "buckleIcon";

constexpr int BORDER = 2;
constexpr int SIDE_MARGIN = 12;  // from the edge of a row to its icon, shortcut or arrow
constexpr int ICON = 16;
constexpr int ARROW = 12;
constexpr int CHECK_FRAME = 2;
constexpr QColor CHECK(0x85, 0xb5, 0x4a);
constexpr int TEXT_LEFT = SIDE_MARGIN + ICON + 12;

constexpr int HEADER_ICON = 32;
constexpr int HEADER_MARGIN = 12;
constexpr int HEADER_LINE = 20;
constexpr int HEADER_TITLE_LINES = 2;
constexpr int HEADER_TEXT_LEFT = HEADER_MARGIN + HEADER_ICON + 12;
constexpr int HEADER_MAX_WIDTH = 352;  // a longer title is broken into lines
constexpr int HEADER_MIN_WIDTH = 240;

QIcon iconOf(const QAction* action)
{
    const QString name = action->property(ICON_PROPERTY).toString();
    return name.isEmpty() ? action->icon() : PixelStyle::icon("scalable/" + name + ".svg");
}

/// "&Save && exit" -> "Save & exit"
QString withoutMnemonic(const QString& text)
{
    QString result;
    for (qsizetype i = 0; i < text.size(); i++) {
        if (text[i] == '&' && i + 1 < text.size())
            i++;
        result += text[i];
    }
    return result;
}

/// The last line gets everything that is left, the painting cuts it off
QStringList breakLines(const QString& text, int width, int maxLines)
{
    QTextLayout layout(text, pixelFont(16));
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    QStringList lines;
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        if (lines.size() == maxLines - 1) {
            lines << text.mid(line.textStart()).trimmed();
            break;
        }
        lines << text.mid(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    return lines;
}

/// Lives as long as the menu
class MenuPainter : public QObject {
   public:
    explicit MenuPainter(QMenu* menu) : QObject(menu), m_menu(menu)
    {
        setObjectName("pixelMenuPainter");
        menu->installEventFilter(this);
    }

    static MenuPainter* of(const QMenu* menu)
    {
        return static_cast<MenuPainter*>(menu->findChild<QObject*>("pixelMenuPainter", Qt::FindDirectChildrenOnly));
    }

    void setHeader(const QIcon& icon, const QString& title, const QString& subtitle)
    {
        m_icon = icon;
        m_subtitle = subtitle;
        const QFontMetrics metrics(pixelFont(16));
        const int text = qMax(metrics.horizontalAdvance(title), metrics.horizontalAdvance(subtitle)) + 2;  // the shadow
        m_menu->setMinimumWidth(qBound(HEADER_MIN_WIDTH, HEADER_TEXT_LEFT + text + HEADER_MARGIN + 2 * BORDER, HEADER_MAX_WIDTH));
        const int width = m_menu->sizeHint().width() - 2 * BORDER;
        m_title = breakLines(title, width - HEADER_TEXT_LEFT - HEADER_MARGIN, HEADER_TITLE_LINES);
        m_headerHeight = qMax(HEADER_ICON, textHeight()) + 2 * HEADER_MARGIN + BORDER;
        m_menu->setContentsMargins(0, m_headerHeight, 0, 0);
    }

   protected:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (object != m_menu || event->type() != QEvent::Paint)
            return false;
        QPainter p(m_menu);
        p.setClipRegion(static_cast<QPaintEvent*>(event)->region());
        paint(p);
        return true;
    }

   private:
    int textHeight() const { return (int(m_title.size()) + (m_subtitle.isEmpty() ? 0 : 1)) * HEADER_LINE; }

    void paint(QPainter& p) const
    {
        p.setFont(pixelFont(16));
        p.fillRect(m_menu->rect(), SIDE);

        const auto actions = m_menu->actions();
        // without icons the texts don't have to be aligned after them
        bool icons = false;
        for (const auto* action : actions)
            icons |= action->isVisible() && !action->isSeparator() && (action->isCheckable() || !iconOf(action).isNull());
        int top = m_menu->height(), bottom = 0;
        for (auto* action : actions) {
            const QRect rect = m_menu->actionGeometry(action);
            if (!action->isVisible() || rect.isEmpty())
                continue;
            top = qMin(top, rect.top());
            bottom = qMax(bottom, rect.bottom() + 1);
            if (action->isSeparator())
                p.fillRect(rect.left(), rect.center().y(), rect.width(), BORDER, Qt::black);
            else
                paintRow(p, action, rect, icons);
        }

        // a menu that is higher than the screen is scrolled by the arrows at its edges
        const QRect inner = m_menu->rect().adjusted(BORDER, BORDER + m_headerHeight, -BORDER, -BORDER);
        if (top < inner.top())
            paintScroller(p, { inner.left(), inner.top(), inner.width(), SCROLLER }, "up.png");
        if (bottom > inner.bottom() + 1)
            paintScroller(p, { inner.left(), inner.bottom() + 1 - SCROLLER, inner.width(), SCROLLER }, "down.png");

        if (m_headerHeight > 0)
            paintHeader(p, { BORDER, BORDER, inner.width(), m_headerHeight });
        const QRect r = m_menu->rect();
        p.fillRect(0, 0, r.width(), BORDER, Qt::black);
        p.fillRect(0, r.height() - BORDER, r.width(), BORDER, Qt::black);
        p.fillRect(0, 0, BORDER, r.height(), Qt::black);
        p.fillRect(r.width() - BORDER, 0, BORDER, r.height(), Qt::black);
    }

    void paintHeader(QPainter& p, const QRect& rect) const
    {
        drawLeatherHeader(p, rect);
        const int middle = rect.top() + (rect.height() - BORDER) / 2;
        m_icon.paint(&p, { rect.left() + HEADER_MARGIN, middle - HEADER_ICON / 2, HEADER_ICON, HEADER_ICON });
        QRect line(rect.left() + HEADER_TEXT_LEFT, middle - textHeight() / 2, rect.width() - HEADER_TEXT_LEFT - HEADER_MARGIN, HEADER_LINE);
        for (const auto& text : m_title) {
            drawPixelText(p, line, Qt::AlignLeft | Qt::AlignVCenter, text, CREAM);
            line.translate(0, HEADER_LINE);
        }
        drawPixelText(p, line, Qt::AlignLeft | Qt::AlignVCenter, m_subtitle, LIGHT_TAN);
    }

    void paintRow(QPainter& p, const QAction* action, const QRect& rect, bool icons) const
    {
        const bool enabled = action->isEnabled();
        if (m_menu->activeAction() == action) {
            if (enabled) {
                p.fillRect(rect, isDangerous(action) ? DANGER : LEATHER);
                drawStitches(p, rect.adjusted(-1, -1, 1, 1));
            } else {
                p.fillRect(rect, SIDE_HOVER);
            }
        }

        const QRect iconRect(rect.left() + SIDE_MARGIN, rect.center().y() + 1 - ICON / 2, ICON, ICON);
        if (!enabled)
            p.setOpacity(0.4);
        const QIcon icon = iconOf(action);
        if (action->isCheckable() && action->isChecked()) {
            // a frame around the icon, so that the face of the chosen account stays visible
            if (icon.isNull())
                p.drawPixmap(iconRect, QPixmap(":/buckle_view/check.png"));
            else
                paintFrame(p, iconRect);
        }
        icon.paint(&p, iconRect);
        p.setOpacity(1);

        QString text = action->text(), keys;
        if (const auto tab = text.indexOf('\t'); tab >= 0) {
            keys = text.mid(tab + 1);
            text.truncate(tab);
        } else if (action->isShortcutVisibleInContextMenu()) {
            // a special key that most keyboards don't have
            if (action->shortcut() != QKeySequence(Qt::Key_Settings))
                keys = action->shortcut().toString(QKeySequence::NativeText);
        }
        const QRect line = rect.adjusted(icons ? TEXT_LEFT : SIDE_MARGIN, 0, -SIDE_MARGIN, 0);
        drawPixelText(p, line, Qt::AlignLeft | Qt::AlignVCenter, withoutMnemonic(text), enabled ? CREAM : DISABLED);
        if (action->menu())
            p.drawPixmap(QRect(line.right() + 1 - ARROW, rect.center().y() + 1 - ARROW / 2, ARROW, ARROW), QPixmap(":/buckle_view/right.png"));
        else if (!keys.isEmpty())
            drawPixelText(p, line, Qt::AlignRight | Qt::AlignVCenter, keys, enabled ? DIM : DISABLED);
    }

    /// Around the rect, not inside: icons may be transparent
    static void paintFrame(QPainter& p, const QRect& rect)
    {
        const QRect outer = rect.adjusted(-CHECK_FRAME, -CHECK_FRAME, CHECK_FRAME, CHECK_FRAME);
        p.fillRect(outer.left(), outer.top(), outer.width(), CHECK_FRAME, CHECK);
        p.fillRect(outer.left(), rect.bottom() + 1, outer.width(), CHECK_FRAME, CHECK);
        p.fillRect(outer.left(), rect.top(), CHECK_FRAME, rect.height(), CHECK);
        p.fillRect(rect.right() + 1, rect.top(), CHECK_FRAME, rect.height(), CHECK);
    }

    static void paintScroller(QPainter& p, const QRect& rect, const QString& arrow)
    {
        p.fillRect(rect, SIDE);
        p.drawPixmap(QRect(rect.center().x() - ARROW / 2, rect.center().y() + 1 - ARROW / 2, ARROW, ARROW), QPixmap(":/buckle_view/" + arrow));
    }

    static constexpr int SCROLLER = 20;

    QMenu* m_menu;
    QIcon m_icon;
    QStringList m_title;
    QString m_subtitle;
    int m_headerHeight = 0;
};

}  // namespace

namespace PixelMenu {

void dress(QMenu* menu)
{
    if (!MenuPainter::of(menu))
        new MenuPainter(menu);
}

void setHeader(QMenu* menu, const QIcon& icon, const QString& title, const QString& subtitle)
{
    dress(menu);
    MenuPainter::of(menu)->setHeader(icon, title, subtitle);
}

QMenu* addCopy(QMenu* menu, QMenu* original)
{
    auto* copy = new QMenu(menu);
    dress(copy);
    copy->setToolTipsVisible(original->toolTipsVisible());
    copy->setTitle(original->title());
    copy->setIcon(original->icon());
    const auto fill = [copy, source = QPointer<QMenu>(original)] {
        copy->clear();
        if (source)
            copy->addActions(source->actions());
    };
    fill();
    // the original may have been filled again while this menu is open
    QObject::connect(copy, &QMenu::aboutToShow, copy, fill);
    menu->addMenu(copy);
    return copy;
}

QAction* setIcon(QAction* action, const QString& name)
{
    action->setProperty(ICON_PROPERTY, name);
    return action;
}

}  // namespace PixelMenu
