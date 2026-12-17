// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Buckle - Minecraft Launcher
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
 */

#pragma once
#include "PrettyView.h"

#include <QAbstractItemModel>
#include <QCache>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QListWidget>
#include <QLocale>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QVBoxLayout>
#include <QVariantAnimation>
#include <QtConcurrent>

#include <algorithm>
#include <functional>

#include "Application.h"
#include "FileSystem.h"
#include "InstanceList.h"
#include "MMCTime.h"
#include "settings/Setting.h"
#include "settings/SettingsObject.h"
#include "ui/prettyview/PixelStyle.h"
#include "ui/themes/CatPainter.h"
#include "ui/themes/ThemeManager.h"

using namespace PixelStyle;

namespace {

enum Roles {
    IdRole = Qt::UserRole,  // instance id, empty for group headers
    GroupNameRole,
    VersionRole,
    CollapsedRole,
    CountRole,
    MarkedRole,  // the selected instance, or a collapsed group that contains it
};

QFileInfoList pictures(const QString& folder)
{
    return QDir(folder).entryInfoList({ "*.png", "*.jpg", "*.jpeg" }, QDir::Files, QDir::Time);
}

int countWorlds(const QString& folder)
{
    int count = 0;
    for (const auto& world : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        count += QFileInfo::exists(FS::PathCombine(world.filePath(), "level.dat"));
    return count;
}

class ListDelegate : public QStyledItemDelegate {
   public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem&, const QModelIndex& index) const override
    {
        return { 100, index.data(IdRole).toString().isEmpty() ? 40 : 56 };
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QPainter& p = *painter;
        p.save();
        p.setFont(pixelFont(16));
        const bool hover = option.state & QStyle::State_MouseOver;
        const bool marked = index.data(MarkedRole).toBool();
        const QString text = index.data(Qt::DisplayRole).toString();

        if (index.data(IdRole).toString().isEmpty()) {
            const QRect r = option.rect.adjusted(0, 4, 0, 0);
            const QColor color = hover || marked ? CREAM : DIM;
            if (hover)
                p.fillRect(r, SIDE_HOVER);
            p.fillRect(r.left(), r.bottom() - 1, r.width(), 2, marked ? TAN : Qt::black);
            drawArrow(p, { r.left() + 8, r.center().y() - 6 }, index.data(CollapsedRole).toBool(), color);
            const QString count = index.data(CountRole).toString();
            const int countWidth = QFontMetrics(p.font()).horizontalAdvance(count);
            drawPixelText(p, r.adjusted(26, 0, -countWidth - 18, 0), Qt::AlignLeft | Qt::AlignVCenter, text, color);
            drawPixelText(p, r.adjusted(0, 0, -10, 0), Qt::AlignRight | Qt::AlignVCenter, count, color);
        } else {
            const QRect r = option.rect;
            if (marked) {
                p.fillRect(r, LEATHER);
                drawStitches(p, r);
            } else if (hover) {
                p.fillRect(r, SIDE_HOVER);
            }
            const auto icon = index.data(Qt::DecorationRole).value<QIcon>();
            icon.paint(&p, QRect(r.left() + 10, r.top() + 10, 36, 36));
            const QString version = index.data(VersionRole).toString();
            const QRect textRect(r.left() + 58, r.top() + 8, r.width() - 68, 20);
            drawPixelText(p, version.isEmpty() ? textRect.translated(0, 10) : textRect, Qt::AlignLeft | Qt::AlignVCenter, text, CREAM);
            drawPixelText(p, textRect.translated(0, 20), Qt::AlignLeft | Qt::AlignVCenter, version,
                          marked ? tint(0xe4d3bf) : DIM);
        }
        if (option.state & QStyle::State_HasFocus && option.state & QStyle::State_KeyboardFocusChange) {
            p.setPen(QPen(CREAM, 2));
            p.drawRect(option.rect.adjusted(1, 1, -1, -1));
        }
        p.restore();
    }

   private:
    static void drawArrow(QPainter& p, QPoint at, bool collapsed, const QColor& color)
    {
        // a triangle of 2 px squares
        for (int i = 0; i < 3; i++) {
            if (collapsed)
                p.fillRect(at.x() + 2 + i * 2, at.y() + 1 + i * 2, 2, 10 - i * 4, color);
            else
                p.fillRect(at.x() + i * 2, at.y() + 3 + i * 2, 10 - i * 4, 2, color);
        }
    }
};

}  // namespace

class PixelButton : public QPushButton {
   public:
    /// The background is in brown, see PixelStyle::tint()
    PixelButton(QRgb background, int alpha, QWidget* parent) : QPushButton(parent), m_background(background), m_alpha(alpha)
    {
        setCursor(Qt::PointingHandCursor);
        setFont(pixelFont(16));
        setAttribute(Qt::WA_Hover);
    }
    void setSubtitle(const QString& text) { m_subtitle = text; }
    QSize sizeHint() const override
    {
        const QFontMetrics metrics(font());
        const int width = qMax(metrics.horizontalAdvance(text()), metrics.horizontalAdvance(m_subtitle));
        return { width + iconSize().width() + 30, m_subtitle.isEmpty() ? 40 : 52 };
    }
    QSize minimumSizeHint() const override { return { 0, sizeHint().height() }; }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.fillRect(rect(), underMouse() || isDown() ? SIDE_HOVER : tint(m_background, m_alpha));
        const int size = iconSize().width();
        icon().paint(&p, QRect(10, (height() - size) / 2, size, size));
        p.setFont(font());
        const QRect area = rect().adjusted(size + 20, 0, -8, 0);
        if (m_subtitle.isEmpty()) {
            drawPixelText(p, area, Qt::AlignLeft | Qt::AlignVCenter, text(), CREAM);
        } else {
            drawPixelText(p, QRect(area.left(), 6, area.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, text(), CREAM);
            drawPixelText(p, QRect(area.left(), 26, area.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, m_subtitle, DIM);
        }
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
            p.setPen(QPen(CREAM, 2));
            p.drawRect(rect().adjusted(1, 1, -1, -1));
        }
    }

   private:
    QRgb m_background;
    int m_alpha;
    QString m_subtitle;
};

/// The buckle
class PlayButton : public QPushButton {
   public:
    explicit PlayButton(QWidget* parent)
        : QPushButton(parent), m_play(scaled("play.png", 3)), m_hover(scaled("play-hover.png", 3)), m_stop(scaled("stop.png", 3))
    {
        setCursor(Qt::PointingHandCursor);
        setAttribute(Qt::WA_Hover);
        setFixedSize(m_play.size());
    }
    void setStop(bool stop)
    {
        m_isStop = stop;
        update();
    }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.drawPixmap(0, 0, m_isStop ? m_stop : underMouse() && isEnabled() ? m_hover : m_play);
        if (!isEnabled())
            p.fillRect(QRect(15, 15, width() - 30, height() - 30), QColor(0x3a, 0x30, 0x28, 0xc0));

        // long translations get a smaller font
        int size = 32;
        while (size > 16 && QFontMetrics(pixelFont(size)).horizontalAdvance(text()) > width() - (m_isStop ? 48 : 86))
            size -= 8;
        p.setFont(pixelFont(size));
        const int textWidth = QFontMetrics(p.font()).horizontalAdvance(text());
        const int arrowWidth = m_isStop ? 0 : 38;
        const int down = isDown() ? 2 : 0;
        int x = (width() - textWidth - arrowWidth) / 2;
        const QColor color = isEnabled() ? QColor(Qt::white) : DIM;
        if (!m_isStop) {
            static const int rows[] = { 2, 4, 5, 7, 8, 8, 7, 5, 4, 2 };
            const int top = (height() - 30) / 2 + down;
            for (int pass = 0; pass < 2; pass++) {
                const int shift = pass == 0 ? 3 : 0;
                for (int i = 0; i < 10; i++)
                    p.fillRect(x + shift, top + i * 3 + shift, rows[i] * 3, 3, pass == 0 ? DARK_LEATHER : color);
            }
            x += arrowWidth;
        }
        drawPixelText(p, QRect(x, down, textWidth + 8, height()), Qt::AlignLeft | Qt::AlignVCenter, text(), color, DARK_LEATHER);
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
            p.setPen(QPen(Qt::white, 3));
            p.drawRect(rect().adjusted(19, 19, -20, -20));
        }
    }

   private:
    QPixmap m_play, m_hover, m_stop;
    bool m_isStop = false;
};

/// A button under the name of the instance: icon, text, number. Without the text when there is not enough room.
class TabButton : public QPushButton {
   public:
    TabButton(const QString& iconName, QWidget* parent) : QPushButton(parent), m_iconName(iconName)
    {
        updateIcon();
        setCursor(Qt::PointingHandCursor);
        setFont(pixelFont(16));
        setAttribute(Qt::WA_Hover);
    }
    void updateIcon() { setIcon(PixelStyle::icon("24x24/" + m_iconName + ".png")); }
    void setCount(int count)
    {
        m_count = QString::number(count);
        setAccessibleDescription(m_count);
        update();
    }
    void setCompact(bool compact)
    {
        m_compact = compact;
        setToolTip(compact ? text() : QString());
    }
    int neededWidth(bool compact) const
    {
        const QFontMetrics metrics(font());
        int width = 6 + 24 + 10;
        if (!compact)
            width += 7 + metrics.horizontalAdvance(text());
        if (!m_count.isEmpty())
            width += 7 + metrics.horizontalAdvance(m_count);
        return width;
    }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const bool hover = underMouse() || isDown();
        p.fillRect(rect(), hover ? tint(0x3a2a1f) : tint(0x17120f, 0xe0));
        p.fillRect(0, height() - 3, width(), 3, hover ? TAN : QColor(Qt::black));
        const int inner = height() - 3;
        icon().paint(&p, QRect(6, (inner - 24) / 2, 24, 24));
        p.setFont(font());
        int x = 37;
        if (!m_compact) {
            const int textWidth = QFontMetrics(font()).horizontalAdvance(text());
            drawPixelText(p, QRect(x, 0, textWidth + 4, inner), Qt::AlignLeft | Qt::AlignVCenter, text(), CREAM);
            x += textWidth + 7;
        }
        if (!m_count.isEmpty())
            drawPixelText(p, QRect(x, 0, width() - x, inner), Qt::AlignLeft | Qt::AlignVCenter, m_count, DIM);
        if (hasFocus() && window()->testAttribute(Qt::WA_KeyboardFocusChange)) {
            p.setPen(QPen(CREAM, 2));
            p.drawRect(rect().adjusted(1, 1, -1, -1));
        }
    }

   private:
    QString m_iconName;
    QString m_count;
    bool m_compact = false;
};

/// The big area with the name of the instance over its screenshot
class HeroWidget : public QWidget {
   public:
    explicit HeroWidget(QWidget* parent) : QWidget(parent)
    {
        connect(&m_loader, &QFutureWatcher<QImage>::finished, this, [this] {
            const QImage image = m_loader.result();
            m_cache.insert(m_loadingKey, new QPixmap(QPixmap::fromImage(image)));
            if (m_loadingKey == m_wantedKey)
                showPicture();
            else
                load();  // another instance was selected in the meantime
        });
    }
    void setTexts(const QString& title, const QString& subtitle)
    {
        m_title = title;
        m_subtitle = subtitle;
        update();
    }
    void setTabs(const QList<TabButton*>& tabs) { m_tabs = tabs; }
    void setTabsVisible(bool visible)
    {
        for (auto* tab : m_tabs)
            tab->setVisible(visible);
        m_tabsVisible = visible;
        layoutTabs();
    }
    /// An empty path means plain leather. The picture is read in another thread, the old one stays until then.
    void setPicture(const QString& path)
    {
        m_wantedPath = path;
        m_wantedKey = path.isEmpty() ? QString() : path + QFileInfo(path).lastModified().toString(Qt::ISODateWithMs);
        if (m_wantedKey.isEmpty() || m_cache.contains(m_wantedKey))
            showPicture();
        else if (!m_loader.isRunning())
            load();
    }
    /// An empty path removes the cat
    void setCat(const QString& path)
    {
        delete m_cat;
        m_cat = path.isEmpty() ? nullptr : new CatPainter(path, this);
        if (m_cat)
            connect(m_cat, &CatPainter::updateFrame, this, [this] { update(m_catRect); });
        update();
    }
    void layoutTabs()
    {
        int full = 0;
        for (auto* tab : m_tabs)
            full += tab->neededWidth(false) + 4;
        const bool compact = full > width() - 28 - 145;  // the right corner is for the cat
        int x = 28;
        for (auto* tab : m_tabs) {
            tab->setCompact(compact);
            const int tabWidth = tab->neededWidth(compact);
            tab->setGeometry(x, height() - 64, tabWidth, 44);
            x += tabWidth + 4;
        }
        update();
    }

   protected:
    void resizeEvent(QResizeEvent*) override { layoutTabs(); }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        if (m_picture.isNull()) {
            const QPixmap belt = scaled("belt.png", 12);
            p.drawTiledPixmap(rect(), scaled("leather.png", 4));
            p.setOpacity(0.35);
            p.drawPixmap(width() - belt.width() - 56, qMin(20, height() - belt.height() - 80), belt);
            p.setOpacity(1);
        } else {
            const QSize wanted = size() * devicePixelRatioF();
            if (m_scaledFor != wanted) {
                // cover the whole area, cut the rest
                const QPixmap cover = m_picture.scaled(wanted, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
                m_scaled = cover.copy((cover.width() - wanted.width()) / 2, (cover.height() - wanted.height()) * 2 / 5, wanted.width(),
                                      wanted.height());
                m_scaled.setDevicePixelRatio(devicePixelRatioF());
                m_scaledFor = wanted;
            }
            p.drawPixmap(0, 0, m_scaled);
        }
        QLinearGradient shade(0, 0, 0, height());
        shade.setColorAt(0, tint(0x100b08, 0xb0));
        shade.setColorAt(0.22, tint(0x100b08, 0));
        shade.setColorAt(0.42, tint(0x100b08, 0));
        shade.setColorAt(0.88, tint(0x100b08, 0xe8));
        shade.setColorAt(1, tint(0x100b08, 0xe8));
        p.fillRect(rect(), shade);

        const int bottom = height() - (m_tabsVisible ? 72 : 20);
        paintCat(p, bottom - 96);
        const int room = width() - 56;
        int size = 48;
        while (size > 24 && QFontMetrics(pixelFont(size)).horizontalAdvance(m_title) > room)
            size -= 8;
        p.setFont(pixelFont(size));
        drawPixelText(p, QRect(28, bottom - 96, room, 60), Qt::AlignLeft | Qt::AlignBottom, m_title, CREAM);
        p.setFont(pixelFont(16));
        drawPixelText(p, QRect(28, bottom - 32, room, 24), Qt::AlignLeft | Qt::AlignVCenter, m_subtitle, tint(0xe6dfd0));
    }

   private:
    /// In the empty area over the name, to the left of the buckle
    void paintCat(QPainter& p, int bottom)
    {
        const QPixmap frame = m_cat ? m_cat->frame() : QPixmap();
        if (frame.isNull())
            return;
        const QRect room(28, 24, qMin(width() / 2 - 28, 640), bottom - 24);
        const QSize size = (frame.size() / frame.devicePixelRatio()).scaled(room.width(), qMin(room.height(), 500), Qt::KeepAspectRatio);
        m_catRect = QRect(room.left() + (room.width() - size.width()) / 2, room.top() + (room.height() - size.height()) / 2, size.width(), size.height());
        // pixel-art packs are small, and smoothing would blur them
        p.setRenderHint(QPainter::SmoothPixmapTransform, size.width() < frame.width() * 2);
        p.setOpacity(APPLICATION->settings()->get("CatOpacity").toFloat() / 100);
        p.drawPixmap(m_catRect, frame);
        p.setOpacity(1);
    }
    void load()
    {
        if (m_wantedKey.isEmpty() || m_cache.contains(m_wantedKey)) {
            showPicture();
            return;
        }
        m_loadingKey = m_wantedKey;
        m_loader.setFuture(QtConcurrent::run([path = m_wantedPath] {
            QImageReader reader(path);
            const QSize size = reader.size();
            if (size.width() > 2560)
                reader.setScaledSize(size.scaled(2560, 2560, Qt::KeepAspectRatio));
            return reader.read();
        }));
    }
    void showPicture()
    {
        const auto* cached = m_wantedKey.isEmpty() ? nullptr : m_cache.object(m_wantedKey);
        m_picture = cached ? *cached : QPixmap();  // a broken file is a null pixmap, so it becomes leather
        m_scaledFor = {};
        update();
    }

    QPixmap m_picture, m_scaled;
    CatPainter* m_cat = nullptr;
    QRect m_catRect;
    QSize m_scaledFor;
    QString m_title, m_subtitle;
    QString m_wantedPath, m_wantedKey, m_loadingKey;
    QCache<QString, QPixmap> m_cache{ 6 };
    QFutureWatcher<QImage> m_loader;
    QList<TabButton*> m_tabs;
    bool m_tabsVisible = false;
};

class StrapWidget : public QWidget {
   public:
    static constexpr int STRAP_TOP = 18;

    explicit StrapWidget(QWidget* parent) : QWidget(parent) { setFixedHeight(126); }
    void setStats(const QString& lastLabel, const QString& last, const QString& totalLabel, const QString& total)
    {
        m_texts = { lastLabel, last, totalLabel, total };
        update();
    }

   protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        const QPixmap strap = scaled("strap.png", 3);
        p.fillRect(rect(), BACKGROUND);
        p.drawTiledPixmap(0, STRAP_TOP, width(), strap.height(), strap);
        const int center = width() / 2;
        for (int distance : { 200, 260 }) {
            if (distance == 260 && width() < 1000)
                continue;  // would touch the texts
            for (int x : { center - distance - 6, center + distance - 6 }) {
                p.fillRect(x, 57, 12, 12, DARK_LEATHER);
                p.fillRect(x, 69, 12, 3, tint(0x8d5834));
            }
        }
        if (m_texts.size() != 4 || m_texts[1].isEmpty())
            return;
        p.setFont(pixelFont(16));
        const int room = center - 28 - (width() < 1000 ? 220 : 280);
        for (int side = 0; side < 2; side++) {
            const int flags = (side == 0 ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter;
            const QRect line(side == 0 ? 28 : width() - 28 - room, 41, room, 22);
            drawPixelText(p, line, flags, m_texts[side * 2], tint(0xe0c4a3), DARK_LEATHER);
            drawPixelText(p, line.translated(0, 22), flags, m_texts[side * 2 + 1], tint(0xf4e6d2), DARK_LEATHER);
        }
    }

   private:
    QStringList m_texts;
};

/// The cat that sits behind the strap. It is only as high as its visible part, so it never covers anything else.
class CatWidget : public QWidget {
   public:
    explicit CatWidget(QWidget* parent) : QWidget(parent), m_picture(scaled("cat.png", PIXEL))
    {
        m_animation.setDuration(200);
        m_animation.setEasingCurve(QEasingCurve::OutCubic);
        connect(&m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
            m_visiblePart = value.toInt() / PIXEL * PIXEL;  // moves by whole pixels of the picture
            place();
        });
        m_visiblePart = target();
        setCursor(Qt::PointingHandCursor);
    }
    std::function<void()> clicked;
    /// The middle of the cat and the edge of the strap it hides behind
    void setSeat(const QPoint& seat)
    {
        m_seat = seat;
        place();
    }
    void setRunning(bool running)
    {
        if (m_running == running)
            return;
        m_running = running;
        move();
    }

   protected:
    void enterEvent(QEnterEvent*) override
    {
        m_hover = true;
        move();
    }
    void leaveEvent(QEvent*) override
    {
        m_hover = false;
        move();
    }
    void mousePressEvent(QMouseEvent* event) override { event->accept(); }
    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && rect().contains(event->position().toPoint()))
            clicked();
    }
    void hideEvent(QHideEvent*) override
    {
        m_hover = false;
        m_animation.stop();
        m_visiblePart = target();
        place();
    }
    void paintEvent(QPaintEvent*) override { QPainter(this).drawPixmap(0, 0, m_picture); }

   private:
    static constexpr int PIXEL = 4;

    /// Only the ears are seen while the game runs
    int target() const { return m_running ? (m_hover ? 52 : 24) : (m_hover ? 76 : 52); }
    void move()
    {
        m_animation.stop();
        if (!isVisible() || style()->styleHint(QStyle::SH_Widget_Animation_Duration, nullptr, this) == 0) {
            m_visiblePart = target();
            place();
            return;
        }
        m_animation.setStartValue(m_visiblePart);
        m_animation.setEndValue(target());
        m_animation.start();
    }
    void place() { setGeometry(m_seat.x() - m_picture.width() / 2, m_seat.y() - m_visiblePart, m_picture.width(), m_visiblePart); }

    QPixmap m_picture;
    QVariantAnimation m_animation;
    QPoint m_seat;
    int m_visiblePart = 0;
    bool m_running = false;
    bool m_hover = false;
};

const QString PrettyView::BACKGROUND_SETTING = "PrettyBackground";
const QString PrettyView::LEATHER_BACKGROUND = "leather";

PrettyView::PrettyView(QAbstractItemModel* model, QItemSelectionModel* selection, QWidget* parent)
    : QWidget(parent), m_model(model), m_selection(selection)
{
    setObjectName("prettyView");
    setAcceptDrops(true);
    setMinimumSize(900, 500);

    auto* side = m_side = new QWidget(this);
    side->setFixedWidth(284);
    side->setAutoFillBackground(true);

    m_list = new QListWidget(side);
    m_list->setItemDelegate(new ListDelegate(m_list));
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    m_list->verticalScrollBar()->setSingleStep(28);
    m_list->setMouseTracking(true);
    m_list->setContextMenuPolicy(Qt::CustomContextMenu);
    m_list->installEventFilter(this);

    m_addButton = new PixelButton(0x1f1915, 255, side);
    m_settingsButton = new PixelButton(0x1f1915, 255, side);
    for (auto* button : { m_addButton, m_settingsButton })
        button->setIconSize({ 24, 24 });

    auto* line = new QFrame(side);
    line->setFixedHeight(1);
    line->setStyleSheet("background: black; border: none;");
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(8, 8, 8, 8);
    sideLayout->setSpacing(2);
    sideLayout->addWidget(m_list, 1);
    sideLayout->addWidget(line);
    sideLayout->addSpacing(4);
    sideLayout->addWidget(m_addButton);
    sideLayout->addWidget(m_settingsButton);

    m_hero = new HeroWidget(this);
    m_accountButton = new PixelButton(0x17120f, 0xd9, m_hero);
    m_accountButton->setIconSize({ 32, 32 });
    m_mods = new TabButton("loadermods", m_hero);
    m_worlds = new TabButton("worlds", m_hero);
    m_screenshots = new TabButton("screenshots", m_hero);
    m_instanceSettings = new TabButton("instance-settings", m_hero);
    m_folder = new TabButton("viewfolder", m_hero);
    m_hero->setTabs({ m_mods, m_worlds, m_screenshots, m_instanceSettings, m_folder });

    m_strap = new StrapWidget(this);
    m_playButton = new PlayButton(m_strap);

    auto* top = new QHBoxLayout;
    top->setSpacing(0);
    top->addWidget(side);
    top->addWidget(m_hero, 1);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(top, 1);
    layout->addWidget(m_strap);

    updatePalette();

    m_cat = new CatWidget(this);
    m_cat->clicked = [this] { emit catClicked(); };

    connect(m_addButton, &QPushButton::clicked, this, &PrettyView::addInstanceClicked);
    connect(m_settingsButton, &QPushButton::clicked, this, &PrettyView::settingsClicked);
    connect(m_playButton, &QPushButton::clicked, this, [this] {
        if (m_running)
            emit stopClicked();
        else
            emit playClicked();
    });
    connect(m_accountButton, &QPushButton::clicked, this,
            [this] { emit accountClicked(m_accountButton->mapToGlobal(QPoint(0, m_accountButton->height() + 2))); });

    connect(m_mods, &QPushButton::clicked, this, [this] { emit pageRequested("mods"); });
    connect(m_worlds, &QPushButton::clicked, this, [this] { emit pageRequested("worlds"); });
    connect(m_screenshots, &QPushButton::clicked, this, [this] { emit pageRequested("screenshots"); });
    connect(m_instanceSettings, &QPushButton::clicked, this, [this] { emit pageRequested("settings"); });
    connect(m_folder, &QPushButton::clicked, this, &PrettyView::folderClicked);

    connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem* item) {
        const auto index = indexOf(item);
        if (index.isValid())
            m_selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
    });
    connect(m_list, &QListWidget::itemClicked, this, [this](QListWidgetItem* item) {
        if (!indexOf(item).isValid())
            toggleGroup(item);
    });
    connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        const auto index = indexOf(item);
        if (index.isValid())
            emit instanceActivated(index);
    });
    connect(m_list, &QWidget::customContextMenuRequested, this, &PrettyView::showListMenu);
    m_hero->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_hero, &QWidget::customContextMenuRequested, this,
            [this](const QPoint& pos) { emit instanceMenuRequested(m_hero->mapToGlobal(pos)); });

    connect(m_selection, &QItemSelectionModel::currentChanged, this, &PrettyView::markCurrent);
    m_rebuildTimer.setSingleShot(true);
    m_rebuildTimer.setInterval(0);
    connect(&m_rebuildTimer, &QTimer::timeout, this, &PrettyView::rebuildList);
    const auto scheduleRebuild = [this] { m_rebuildTimer.start(); };
    connect(m_model, &QAbstractItemModel::modelReset, this, scheduleRebuild);
    connect(m_model, &QAbstractItemModel::rowsInserted, this, scheduleRebuild);
    connect(m_model, &QAbstractItemModel::rowsRemoved, this, scheduleRebuild);
    connect(m_model, &QAbstractItemModel::layoutChanged, this, scheduleRebuild);
    connect(m_model, &QAbstractItemModel::dataChanged, this, scheduleRebuild);

    retranslate();
    rebuildList();
    setInstance(nullptr);
}

QWidget* PrettyView::listWidget() const
{
    return m_list;
}

// Read from the file directly: loading the component list of every instance would be slow.
QString PrettyView::versionText(BaseInstance* instance)
{
    static const QList<std::pair<QString, QString>> loaders = {
        { "net.neoforged", "NeoForge" },          { "net.minecraftforge", "Forge" },
        { "net.fabricmc.fabric-loader", "Fabric" }, { "org.quiltmc.quilt-loader", "Quilt" },
        { "com.mumfrey.liteloader", "LiteLoader" },
    };
    QFile file(FS::PathCombine(instance->instanceRoot(), "mmc-pack.json"));
    if (!file.open(QIODevice::ReadOnly))
        return {};

    QHash<QString, QString> versions;
    for (const auto value : QJsonDocument::fromJson(file.readAll()).object().value("components").toArray()) {
        const auto component = value.toObject();
        versions.insert(component.value("uid").toString(), component.value("version").toString());
    }
    QStringList parts;
    if (const auto minecraft = versions.value("net.minecraft"); !minecraft.isEmpty())
        parts << minecraft;
    for (const auto& [uid, name] : loaders) {
        if (versions.contains(uid)) {
            parts << name;
            break;
        }
    }
    return parts.join(", ");
}

QModelIndex PrettyView::indexOf(const QListWidgetItem* item) const
{
    const QString id = item ? item->data(IdRole).toString() : QString();
    if (id.isEmpty())
        return {};
    for (int row = 0; row < m_model->rowCount(); row++) {
        const auto index = m_model->index(row, 0);
        if (index.data(InstanceList::InstanceIDRole).toString() == id)
            return index;
    }
    return {};
}

void PrettyView::rebuildList()
{
    struct Entry {
        BaseInstance* instance;
        QModelIndex index;
    };
    struct Group {
        QString name;
        qint64 lastLaunch = 0;
        QList<Entry> entries;
    };
    QList<Group> groups;
    for (int row = 0; row < m_model->rowCount(); row++) {
        const auto index = m_model->index(row, 0);
        auto* instance = APPLICATION->instances()->getInstanceById(index.data(InstanceList::InstanceIDRole).toString());
        if (!instance)
            continue;
        const QString name = index.data(InstanceList::GroupRole).toString();
        auto group = std::find_if(groups.begin(), groups.end(), [&name](const Group& g) { return g.name == name; });
        if (group == groups.end())
            group = groups.insert(groups.end(), Group{ name });
        group->entries.append({ instance, index });
        group->lastLaunch = qMax(group->lastLaunch, instance->lastLaunch());
    }
    // instances without a group first, then the group that was played last
    std::stable_sort(groups.begin(), groups.end(), [](const Group& a, const Group& b) {
        if (a.name.isEmpty() != b.name.isEmpty())
            return a.name.isEmpty();
        return a.lastLaunch > b.lastLaunch;
    });

    const QSignalBlocker blocker(m_list);
    const int scroll = m_list->verticalScrollBar()->value();
    m_list->clear();
    for (auto& group : groups) {
        const bool collapsed = !group.name.isEmpty() && APPLICATION->instances()->isGroupCollapsed(group.name);
        if (!group.name.isEmpty()) {
            auto* header = new QListWidgetItem(group.name, m_list);
            header->setFlags(Qt::ItemIsEnabled);
            header->setData(GroupNameRole, group.name);
            header->setData(CollapsedRole, collapsed);
            header->setData(CountRole, QString::number(group.entries.size()));
        }
        std::stable_sort(group.entries.begin(), group.entries.end(),
                         [](const Entry& a, const Entry& b) { return a.instance->lastLaunch() > b.instance->lastLaunch(); });
        for (const auto& entry : group.entries) {
            auto* item = new QListWidgetItem(entry.instance->name(), m_list);
            item->setData(IdRole, entry.instance->id());
            item->setData(GroupNameRole, group.name);
            item->setData(VersionRole, versionText(entry.instance));
            item->setIcon(entry.index.data(Qt::DecorationRole).value<QIcon>());
            item->setToolTip(entry.instance->name());
            item->setHidden(collapsed);
        }
    }
    markCurrent();
    m_list->verticalScrollBar()->setValue(scroll);
}

void PrettyView::markCurrent()
{
    const QSignalBlocker blocker(m_list);
    const QString id = m_selection->currentIndex().data(InstanceList::InstanceIDRole).toString();
    QListWidgetItem* header = nullptr;
    for (int row = 0; row < m_list->count(); row++) {
        auto* item = m_list->item(row);
        const QString itemId = item->data(IdRole).toString();
        if (itemId.isEmpty()) {
            header = item;
            item->setData(MarkedRole, false);
            continue;
        }
        const bool current = itemId == id;
        item->setData(MarkedRole, current);
        if (!current)
            continue;
        if (item->isHidden()) {
            if (header)
                header->setData(MarkedRole, true);
        } else {
            m_list->setCurrentItem(item);
        }
    }
    m_list->viewport()->update();
}

void PrettyView::toggleGroup(QListWidgetItem* header)
{
    const QString group = header->data(GroupNameRole).toString();
    emit groupStateChanged(group, !header->data(CollapsedRole).toBool());
    rebuildList();
    for (int row = 0; row < m_list->count(); row++) {
        auto* item = m_list->item(row);
        if (item->data(IdRole).toString().isEmpty() && item->data(GroupNameRole).toString() == group) {
            m_list->setCurrentItem(item);
            break;
        }
    }
}

void PrettyView::showListMenu(const QPoint& pos)
{
    const QPoint globalPos = m_list->viewport()->mapToGlobal(pos);
    auto* item = m_list->itemAt(pos);
    const auto index = indexOf(item);
    if (index.isValid()) {
        m_selection->setCurrentIndex(index, QItemSelectionModel::ClearAndSelect);
        emit instanceMenuRequested(globalPos);
    } else {
        emit groupMenuRequested(globalPos, item ? item->data(GroupNameRole).toString() : QString());
    }
}

void PrettyView::setInstance(BaseInstance* instance)
{
    m_instanceId = instance ? instance->id() : QString();
    m_running = instance && instance->isRunning();
    m_playButton->setEnabled(instance && (m_running || instance->canLaunch()));
    m_playButton->setStop(m_running);
    m_cat->setRunning(m_running);
    m_playButton->setText(m_running ? tr("Stop") : tr("Play"));

    if (!instance) {
        m_hero->setTexts(tr("No instance selected"),
                         m_model->rowCount() == 0 ? tr("Press \"Add instance\" to start.") : tr("Choose an instance on the left."));
        m_strap->setStats({}, {}, {}, {});
        m_hero->setTabsVisible(false);
        m_hero->setPicture({});
        return;
    }

    const QString version = versionText(instance);
    m_hero->setTexts(instance->name(), version.isEmpty() ? QString() : "Minecraft " + version);

    const QString game = instance->gameRoot();
    const auto screenshots = pictures(FS::PathCombine(game, "screenshots"));
    m_mods->setCount(QDir(instance->modsRoot()).entryList({ "*.jar", "*.zip", "*.litemod", "*.hmod" }, QDir::Files).size());
    m_worlds->setCount(countWorlds(FS::PathCombine(game, "saves")));
    m_screenshots->setCount(screenshots.size());
    m_hero->setTabsVisible(true);

    QString picture = instance->settings()->getOrRegisterSetting(BACKGROUND_SETTING, "")->get().toString();
    if (picture == LEATHER_BACKGROUND) {
        picture.clear();
    } else {
        if (!picture.isEmpty())
            picture = QDir(game).absoluteFilePath(picture);
        // the chosen file may have been deleted
        if (picture.isEmpty() || !QFileInfo::exists(picture))
            picture = screenshots.isEmpty() ? QString() : screenshots.first().absoluteFilePath();
    }
    m_hero->setPicture(picture);

    QString last = tr("never");
    if (instance->lastLaunch() > 0) {
        const QDate date = QDateTime::fromMSecsSinceEpoch(instance->lastLaunch()).date();
        const QDate today = QDate::currentDate();
        if (date == today)
            last = tr("today");
        else if (date == today.addDays(-1))
            last = tr("yesterday");
        else
            last = QLocale().toString(date, date.year() == today.year() ? "d MMMM" : "d MMMM yyyy");
    }
    const bool noDays = APPLICATION->settings()->get("ShowGameTimeWithoutDays").toBool();
    m_strap->setStats(tr("Last played"), last, tr("Time played"), Time::prettifyDuration(instance->totalTimePlayed(), noDays));
}

void PrettyView::setAccount(const QString& name, const QString& type, const QIcon& face)
{
    m_accountButton->setText(name);
    m_accountButton->setSubtitle(type);
    m_accountButton->setIcon(face);
    m_accountButton->updateGeometry();
    resizeEvent(nullptr);
    m_accountButton->update();
}

void PrettyView::retranslate()
{
    m_addButton->setText(tr("Add instance"));
    m_settingsButton->setText(tr("Settings"));
    m_mods->setText(tr("Mods"));
    m_worlds->setText(tr("Worlds"));
    m_screenshots->setText(tr("Screenshots"));
    m_instanceSettings->setText(tr("Setup"));
    m_folder->setText(tr("Folder"));
    m_hero->layoutTabs();
}

void PrettyView::changeEvent(QEvent* event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    // something may have changed while another window was used: new screenshots, mods, worlds
    if (event->type() == QEvent::ActivationChange && isActiveWindow() && !m_instanceId.isEmpty())
        if (auto* instance = APPLICATION->instances()->getInstanceById(m_instanceId))
            setInstance(instance);
    QWidget::changeEvent(event);
}

void PrettyView::resizeEvent(QResizeEvent* event)
{
    if (event)
        QWidget::resizeEvent(event);
    layout()->activate();
    const QSize size = m_accountButton->sizeHint().boundedTo({ m_hero->width() - 32, 100 });
    m_accountButton->setGeometry(m_hero->width() - size.width() - 16, 14, size.width(), size.height());
    m_playButton->move((m_strap->width() - m_playButton->width()) / 2, 3);
    m_cat->setSeat({ width() - 92, m_strap->y() + StrapWidget::STRAP_TOP });
}

void PrettyView::setCatVisible(bool visible)
{
    m_cat->setVisible(visible);
}

void PrettyView::updatePalette()
{
    QPalette sidePalette;
    sidePalette.setColor(QPalette::Window, SIDE);
    m_side->setPalette(sidePalette);
    // independent of the application theme
    m_list->setStyleSheet(
        QString("QListWidget { background: %1; border: none; outline: none; }"
        "QScrollBar:vertical { background: %1; width: 10px; margin: 0; border: none; }"
        "QScrollBar::handle:vertical { background: %2; min-height: 32px; border: none; }"
        "QScrollBar::handle:vertical:hover { background: %3; }"
        "QScrollBar::add-line, QScrollBar::sub-line { height: 0; border: none; }"
        "QScrollBar::add-page, QScrollBar::sub-page { background: none; }")
            .arg(SIDE.name(), tint(0x4a382b).name(), LEATHER.name()));
    m_addButton->setIcon(PixelStyle::icon("24x24/new.png"));
    m_settingsButton->setIcon(PixelStyle::icon("24x24/settings.png"));
    for (auto* tab : { m_mods, m_worlds, m_screenshots, m_instanceSettings, m_folder })
        tab->updateIcon();
    // everything else asks for the colors when it is painted
    for (auto* widget : findChildren<QWidget*>())
        widget->update();
}

void PrettyView::setBigCatVisible(bool visible)
{
    m_hero->setCat(visible ? APPLICATION->themeManager()->getCatPack() : QString());
}

bool PrettyView::eventFilter(QObject* object, QEvent* event)
{
    if (object == m_list && event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent*>(event)->key();
        auto* item = m_list->currentItem();
        if (item && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)) {
            const auto index = indexOf(item);
            if (!index.isValid())
                toggleGroup(item);
            else if (key != Qt::Key_Space)
                emit instanceActivated(index);
            return true;
        }
    }
    return QWidget::eventFilter(object, event);
}

void PrettyView::dragEnterEvent(QDragEnterEvent* event)
{
    if (event->mimeData()->hasUrls())
        event->acceptProposedAction();
}

void PrettyView::dropEvent(QDropEvent* event)
{
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
        emit droppedURLs(event->mimeData()->urls());
    }
}
