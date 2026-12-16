// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QAction>
#include <QLayout>
#include <QList>
#include <QWidget>

class QScrollArea;
class QToolButton;

/// Actions of a page as rows of buttons. What doesn't fit in the rows goes to the "More" menu.
class ActionStrip : public QWidget {
    Q_OBJECT
   public:
    explicit ActionStrip(const QList<QAction*>& actions, QWidget* parent = nullptr);

    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

   protected:
    void resizeEvent(QResizeEvent* event) override;
    bool event(QEvent* event) override;

   private:
    /// @return the height; places the buttons if apply is set
    int arrange(int width, bool apply) const;
    void sync();

    QList<QAction*> m_actions;
    QList<QToolButton*> m_buttons;
    QToolButton* m_more;
};

/// Breaks the long texts of check boxes and labels in a scrolled page, so that it never has to be scrolled sideways
class TextWrapper : public QObject {
    Q_OBJECT
   public:
    explicit TextWrapper(QScrollArea* area);

   protected:
    bool eventFilter(QObject* object, QEvent* event) override;

   private:
    void wrap();

    QScrollArea* m_area;
};

/// Puts widgets in a row and continues on the next one
class WrapLayout : public QLayout {
   public:
    ~WrapLayout() override { qDeleteAll(m_items); }

    /// Moves the widgets of a row into a new wrapping layout
    static WrapLayout* from(QLayout* row);

    void addItem(QLayoutItem* item) override { m_items.append(item); }
    int count() const override { return m_items.size(); }
    QLayoutItem* itemAt(int index) const override { return m_items.value(index); }
    QLayoutItem* takeAt(int index) override { return index >= 0 && index < m_items.size() ? m_items.takeAt(index) : nullptr; }
    Qt::Orientations expandingDirections() const override { return {}; }
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return arrange({ 0, 0, width, 0 }, false); }
    QSize sizeHint() const override;
    QSize minimumSize() const override;
    void setGeometry(const QRect& rect) override;

   private:
    int arrange(const QRect& rect, bool apply) const;

    QList<QLayoutItem*> m_items;
    int m_height = 0;  // of all rows at the current width, some outer layouts don't ask heightForWidth()
};
