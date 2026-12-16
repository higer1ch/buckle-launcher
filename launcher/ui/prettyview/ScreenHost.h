// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <QList>
#include <QPointer>
#include <QWidget>

class QMainWindow;
class ScreenLayer;

/**
 * Shows dialogs and instance windows inside the main window while the pretty view is on.
 *
 * The code that opens them doesn't know about it: a window that is about to appear is caught and becomes a child widget,
 * exec() keeps waiting for the answer as usual. Big windows with pages fill the whole area and get a header with "Back",
 * small ones (questions, errors, progress) become a plaque over a dark veil.
 * Without a visible main window nothing is caught, so everything opens as an ordinary window.
 */
class ScreenHost : public QWidget {
    Q_OBJECT
   public:
    explicit ScreenHost(QMainWindow* window);
    ~ScreenHost() override;

    /// The host that shows this widget, or nullptr if it is in an ordinary window
    static ScreenHost* showing(const QWidget* content);

    /// Whether new windows should open inside. Those that are already inside stay there until they are closed.
    void setCatching(bool catching) { m_catching = catching; }

    /// Call it after PixelStyle::setCurrentPalette()
    void updatePalette();

    /// Brings an already opened screen to the front, below a question that waits for an answer
    void activate(QWidget* content);
    bool isOnTop(const QWidget* content) const;

    /**
     * Closes the screens before the main window closes.
     * @return false if the window can't be closed now. It is asked to close again if that is only a matter of unwinding.
     */
    bool closeAll();

   protected:
    bool eventFilter(QObject* object, QEvent* event) override;

   private:
    friend class ScreenLayer;

    bool wants(const QWidget* window) const;
    void adopt(QWidget* window);
    void show(ScreenLayer* layer);
    void dismiss(ScreenLayer* layer);
    void release(ScreenLayer* layer);
    void goBack(ScreenLayer* layer);
    void updateLayers();

    QMainWindow* m_window;
    QList<ScreenLayer*> m_layers;  // from bottom to top
    QPointer<QWidget> m_lastFocus;
    bool m_catching = false;
    bool m_adopting = false;
};
