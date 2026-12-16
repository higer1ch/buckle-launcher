// SPDX-License-Identifier: GPL-3.0-only
#include "PixelStyle.h"

#include <QFontDatabase>

namespace PixelStyle {

/// The font is 8 pixels high, so only multiples of 8 look sharp
QFont pixelFont(int size)
{
    static const QString family = [] {
        const int id = QFontDatabase::addApplicationFont(":/buckle_view/BucklePixel.ttf");
        const auto families = QFontDatabase::applicationFontFamilies(id);
        return families.isEmpty() ? QString() : families.first();
    }();
    QFont font;
    if (!family.isEmpty())
        font.setFamilies({ family, QFont().family() });
    font.setPixelSize(size);
    return font;
}

/// Text with a hard shadow, as in the game
void drawPixelText(QPainter& p, const QRect& rect, int flags, const QString& text, const QColor& color, const QColor& shadow)
{
    const QFontMetrics metrics(p.font());
    const QString shown = metrics.elidedText(text, Qt::ElideRight, rect.width());
    const int offset = qMax(1, p.font().pixelSize() / 8);
    p.setPen(shadow);
    p.drawText(rect.translated(offset, offset), flags | Qt::TextSingleLine, shown);
    p.setPen(color);
    p.drawText(rect, flags | Qt::TextSingleLine, shown);
}

QPixmap scaled(const QString& name, int factor)
{
    const QPixmap pixmap(":/buckle_view/" + name);
    return pixmap.scaled(pixmap.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation);
}

void drawStitches(QPainter& p, const QRect& rect)
{
    p.save();
    QPen pen(QColor(0xb9, 0x8a, 0x5c, 0x80), 2);
    pen.setDashPattern({ 4, 2 });
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawRect(rect.adjusted(5, 5, -5, -5));
    p.restore();
}

QPalette palette()
{
    QPalette p;
    p.setColor(QPalette::Window, BACKGROUND);
    p.setColor(QPalette::WindowText, CREAM);
    p.setColor(QPalette::Base, SIDE);
    p.setColor(QPalette::AlternateBase, QColor(0x23, 0x1c, 0x18));
    p.setColor(QPalette::Text, CREAM);
    p.setColor(QPalette::PlaceholderText, DIM);
    p.setColor(QPalette::Button, QColor(0x3a, 0x2a, 0x1f));
    p.setColor(QPalette::ButtonText, CREAM);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, LEATHER);
    p.setColor(QPalette::HighlightedText, CREAM);
    p.setColor(QPalette::Link, QColor(0xe0, 0xa8, 0x6c));
    p.setColor(QPalette::LinkVisited, TAN);
    p.setColor(QPalette::ToolTipBase, SIDE);
    p.setColor(QPalette::ToolTipText, CREAM);
    p.setColor(QPalette::Light, QColor(0x4a, 0x38, 0x2b));
    p.setColor(QPalette::Midlight, QColor(0x3a, 0x2a, 0x1f));
    p.setColor(QPalette::Mid, QColor(0x2a, 0x21, 0x1b));
    p.setColor(QPalette::Dark, Qt::black);
    p.setColor(QPalette::Shadow, Qt::black);
    for (const auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        p.setColor(QPalette::Disabled, role, QColor(0x7d, 0x72, 0x66));
    return p;
}

QString styleSheet()
{
    static const QString family = pixelFont(16).families().value(0);
    return QString(R"(
* { font-family: "%1"; font-size: 16px; font-weight: normal; color: #f1eee2; outline: none; }
*:disabled { color: #7d7266; }
QDialog, QMainWindow, QStackedWidget, QScrollArea, QScrollArea > QWidget > QWidget { background: #14100d; border: none; }
#plaque QDialog, #plaque QScrollArea, #plaque QScrollArea > QWidget > QWidget { background: #1f1915; }
QLabel { background: transparent; }

QPushButton, QToolButton {
    background: #3a2a1f; border: none; border-bottom: 2px solid #0a0706; padding: 6px 10px; min-height: 20px;
}
QPushButton:hover, QToolButton:hover { background: #4b3627; }
QPushButton:pressed, QToolButton:pressed, QPushButton:checked, QToolButton:checked { background: #6f4226; }
QPushButton:focus, QToolButton:focus { border: 2px solid #f1eee2; padding: 4px 8px; }
QPushButton:disabled, QToolButton:disabled { background: #241c17; }
QPushButton:flat { background: transparent; border: none; }
QPushButton::menu-indicator, QToolButton::menu-indicator {
    image: url(:/buckle_view/down.png); subcontrol-origin: padding; subcontrol-position: center right; right: 6px;
}
QToolButton[popupMode="2"], QToolButton[popupMode="InstantPopup"] { padding-right: 26px; }
QToolButton[popupMode="1"], QToolButton[popupMode="MenuButtonPopup"] { padding-right: 34px; }
QToolButton::menu-button { border: none; border-left: 2px solid #0a0706; width: 22px; }
QToolButton::menu-arrow { image: url(:/buckle_view/down.png); width: 12px; height: 12px; }
QDialogButtonBox QPushButton { min-width: 60px; }
QDialogButtonBox QPushButton:default, *[buckle="primary"] { background: #55802a; }
QDialogButtonBox QPushButton:default:hover, *[buckle="primary"]:hover { background: #6b9a33; }
QDialogButtonBox QPushButton:default:disabled, *[buckle="primary"]:disabled { background: #2a3320; }
*[buckle="danger"] { background: #93392a; }
*[buckle="danger"]:hover { background: #ab4735; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QDateTimeEdit, QKeySequenceEdit {
    background: #120e0b; border: 2px solid #000000; border-bottom-color: #4a382b; padding: 4px 8px; min-height: 20px;
    selection-background-color: #6f4226; selection-color: #f1eee2;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus { border-color: #b98a5c; }
QComboBox { padding-right: 24px; }
QComboBox QLineEdit, QSpinBox QLineEdit { border: none; padding: 0; background: transparent; }
QComboBox::drop-down { border: none; width: 24px; }
QComboBox::down-arrow { image: url(:/buckle_view/down.png); width: 12px; height: 12px; }
QComboBox QAbstractItemView { background: #1f1915; border: 2px solid #000000; }
QSpinBox::up-button, QDoubleSpinBox::up-button, QSpinBox::down-button, QDoubleSpinBox::down-button {
    background: #3a2a1f; border: none; width: 20px;
}
QSpinBox::up-button:hover, QDoubleSpinBox::up-button:hover, QSpinBox::down-button:hover, QDoubleSpinBox::down-button:hover {
    background: #4b3627;
}
QSpinBox::up-arrow, QDoubleSpinBox::up-arrow { image: url(:/buckle_view/up.png); width: 8px; height: 8px; }
QSpinBox::down-arrow, QDoubleSpinBox::down-arrow { image: url(:/buckle_view/down.png); width: 8px; height: 8px; }

QCheckBox, QRadioButton { background: transparent; spacing: 8px; min-height: 24px; }
QCheckBox::indicator, QRadioButton::indicator, QGroupBox::indicator, QAbstractItemView::indicator {
    width: 16px; height: 16px; background: #120e0b; border: 2px solid #000000; border-bottom-color: #4a382b;
}
QCheckBox::indicator:hover, QRadioButton::indicator:hover, QGroupBox::indicator:hover, QAbstractItemView::indicator:hover {
    border-color: #b98a5c;
}
QCheckBox::indicator:checked, QRadioButton::indicator:checked, QGroupBox::indicator:checked, QAbstractItemView::indicator:checked {
    image: url(:/buckle_view/check.png);
}
QCheckBox::indicator:indeterminate, QAbstractItemView::indicator:indeterminate { image: url(:/buckle_view/partial.png); }
QCheckBox::indicator:checked:disabled, QRadioButton::indicator:checked:disabled, QGroupBox::indicator:checked:disabled {
    image: url(:/buckle_view/partial.png);
}

QGroupBox { border: none; border-top: 2px solid #000000; margin-top: 26px; padding: 8px 0 4px 0; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; color: #b98a5c; padding: 0 0 4px 0; }
QFrame[frameShape="4"], QFrame[frameShape="5"], QFrame[frameShape="HLine"], QFrame[frameShape="VLine"] { color: #000000; background: #000000; border: none; }
QFrame[frameShape="4"], QFrame[frameShape="HLine"] { max-height: 2px; min-height: 2px; }
QFrame[frameShape="5"], QFrame[frameShape="VLine"] { max-width: 2px; min-width: 2px; }

QAbstractItemView {
    background: #1f1915; alternate-background-color: #231c18; border: 2px solid #000000;
    selection-background-color: #6f4226; selection-color: #f1eee2; gridline-color: #14100d;
}
QAbstractItemView::item { border: none; padding: 2px 4px; }
QTreeView::item, QTableView::item { min-height: 28px; }
QAbstractItemView::item:hover { background: #322720; }
QAbstractItemView::item:selected { background: #6f4226; color: #f1eee2; }
QTreeView::branch { background: transparent; }
QTreeView::branch:has-children:closed { image: url(:/buckle_view/right.png); }
QTreeView::branch:has-children:open { image: url(:/buckle_view/down.png); }
QHeaderView { background: #17120f; border: none; }
QHeaderView::section { background: #17120f; color: #b3a797; border: none; border-bottom: 2px solid #000000; padding: 4px 6px; }
QHeaderView::section:hover { color: #f1eee2; }
QHeaderView::up-arrow { image: url(:/buckle_view/up.png); width: 8px; height: 8px; subcontrol-position: center right; right: 4px; }
QHeaderView::down-arrow { image: url(:/buckle_view/down.png); width: 8px; height: 8px; subcontrol-position: center right; right: 4px; }
QTableCornerButton::section { background: #17120f; border: none; }
QTextEdit, QPlainTextEdit, QTextBrowser {
    background: #1f1915; border: 2px solid #000000; selection-background-color: #6f4226; selection-color: #f1eee2;
}
#plaque QTextEdit, #plaque QPlainTextEdit, #plaque QAbstractItemView { background: #17120f; }

QTabWidget::pane { border: none; border-top: 2px solid #000000; }
QTabBar { background: transparent; }
QTabBar::tab { background: #241c17; color: #b3a797; border: none; padding: 8px 14px; margin-right: 2px; }
QTabBar::tab:hover { background: #322720; color: #f1eee2; }
QTabBar::tab:selected { background: #6f4226; color: #f1eee2; }

QTabBar QToolButton { padding: 0; min-height: 0; border: none; }
QTabBar QToolButton::right-arrow { image: url(:/buckle_view/right.png); }
QTabBar QToolButton::left-arrow { image: url(:/buckle_view/left.png); }

QToolBar { background: transparent; border: none; spacing: 4px; padding: 0 0 0 8px; }
QToolBar::separator { background: #000000; width: 2px; height: 2px; margin: 4px; }
QToolBar QToolButton { margin: 0; }
QSizeGrip { image: none; background: transparent; width: 0; height: 0; }
QStatusBar { background: transparent; }
QSplitter::handle { background: #000000; }

QScrollBar { background: #1a1511; border: none; margin: 0; }
QScrollBar:vertical { width: 12px; }
QScrollBar:horizontal { height: 12px; }
QScrollBar::handle { background: #4a382b; border: none; }
QScrollBar::handle:vertical { min-height: 32px; }
QScrollBar::handle:horizontal { min-width: 32px; }
QScrollBar::handle:hover { background: #6f4226; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; border: none; }
QScrollBar::add-page, QScrollBar::sub-page { background: none; }
QSlider::groove:horizontal { background: #120e0b; border: 2px solid #000000; height: 8px; }
QSlider::sub-page:horizontal { background: #55802a; border: 2px solid #000000; }
QSlider::handle:horizontal { background: #b98a5c; border: 2px solid #000000; width: 12px; margin: -8px 0; }
QProgressBar { background: #120e0b; border: 2px solid #000000; text-align: center; min-height: 18px; max-height: 18px; }
QProgressBar::chunk { background: #55802a; width: 12px; margin: 1px; }

QMenu { background: #1f1915; border: 2px solid #000000; padding: 2px; }
QMenu::item { background: transparent; padding: 7px 24px 7px 12px; }
QMenu::icon { left: 8px; }
QMenu::item:selected { background: #6f4226; }
QMenu::item:disabled { color: #7d7266; }
QMenu::separator { background: #000000; height: 2px; margin: 4px 0; }
QMenu::right-arrow { image: url(:/buckle_view/right.png); width: 12px; height: 12px; right: 6px; }
QToolTip { background: #1f1915; border: 2px solid #000000; color: #f1eee2; padding: 4px; }

#pageList { background: #1f1915; border: none; border-right: 2px solid #000000; padding: 8px; }
)")
        .arg(family);
}

}  // namespace PixelStyle
