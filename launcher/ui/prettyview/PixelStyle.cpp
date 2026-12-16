// SPDX-License-Identifier: GPL-3.0-only
#include "PixelStyle.h"

#include <QAction>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QHash>
#include <QImage>
#include <QRegularExpression>

#include <algorithm>
#include <array>
#include <cmath>

#include "BuildConfig.h"

namespace PixelStyle {

namespace {

/// How to turn brown into another color, in OKLCH: there equal lightness also looks equal
struct Recipe {
    const char* id;
    const char* name;
    double hue;
    double chroma;     // relative to brown
    double lightness;  // relative to brown, dark places keep theirs
    double shade;      // extra chroma of dark places, they would look gray otherwise
};

constexpr std::array RECIPES = {
    Recipe{ "brown", QT_TRANSLATE_NOOP("PixelStyle", "Brown leather"), 0, 1, 1, 0 },
    Recipe{ "black", QT_TRANSLATE_NOOP("PixelStyle", "Black leather"), 70, 0.1, 0.92, 0 },
    Recipe{ "blue", QT_TRANSLATE_NOOP("PixelStyle", "Blue"), 255, 1, 1, 0.012 },
    Recipe{ "wine", QT_TRANSLATE_NOOP("PixelStyle", "Burgundy"), 14, 1.25, 0.95, 0.01 },
    Recipe{ "green", QT_TRANSLATE_NOOP("PixelStyle", "Dark green"), 165, 0.65, 0.95, 0.008 },
    Recipe{ "violet", QT_TRANSLATE_NOOP("PixelStyle", "Violet"), 305, 1.05, 1, 0.012 },
};

const Recipe* s_recipe = &RECIPES[0];
QHash<QRgb, QRgb> s_tints;
QHash<QString, QPixmap> s_pictures;

double toLinear(int channel)
{
    const double c = channel / 255.0;
    return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
}

int fromLinear(double c)
{
    c = std::clamp(c, 0.0, 1.0);
    return int(std::lround(255 * (c <= 0.0031308 ? 12.92 * c : 1.055 * std::pow(c, 1 / 2.4) - 0.055)));
}

QRgb recolor(QRgb color, const Recipe& recipe)
{
    if (&recipe == &RECIPES[0])
        return color;
    const double r = toLinear(qRed(color)), g = toLinear(qGreen(color)), b = toLinear(qBlue(color));
    const double l = std::cbrt(0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b);
    const double m = std::cbrt(0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b);
    const double s = std::cbrt(0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b);
    const double labA = 1.9779984951 * l - 2.428592205 * m + 0.4505937099 * s;
    const double labB = 0.0259040371 * l + 0.7827717662 * m - 0.808675766 * s;
    double lightness = 0.2104542553 * l + 0.793617785 * m - 0.0040720468 * s;
    double chroma = std::hypot(labA, labB);
    constexpr double DEGREE = 3.14159265358979323846 / 180;
    const double hue = std::atan2(labB, labA) / DEGREE;

    // Red of dangerous buttons, gold, green and light metal aren't leather. Dark outlines are a bit yellower than it.
    if (chroma < 0.004 || hue < 40 || hue > (lightness < 0.35 ? 85 : 77) || (lightness > 0.5 && chroma < 0.03))
        return color;

    chroma = chroma * recipe.chroma + (lightness < 0.3 ? recipe.shade : 0);
    if (lightness > 0.3)
        lightness *= recipe.lightness;
    // less saturated until the screen can show it
    for (;; chroma *= 0.95) {
        const double x = chroma * std::cos(recipe.hue * DEGREE), y = chroma * std::sin(recipe.hue * DEGREE);
        const double l3 = std::pow(lightness + 0.3963377774 * x + 0.2158037573 * y, 3);
        const double m3 = std::pow(lightness - 0.1055613458 * x - 0.0638541728 * y, 3);
        const double s3 = std::pow(lightness - 0.0894841775 * x - 1.291485548 * y, 3);
        const std::array out = { 4.0767416621 * l3 - 3.3077115913 * m3 + 0.2309699292 * s3,
                                 -1.2684380046 * l3 + 2.6097574011 * m3 - 0.3413193965 * s3,
                                 -0.0041960863 * l3 - 0.7034186147 * m3 + 1.707614701 * s3 };
        if (chroma < 0.002 || std::all_of(out.begin(), out.end(), [](double c) { return c > -0.0005 && c < 1.0005; }))
            return qRgba(fromLinear(out[0]), fromLinear(out[1]), fromLinear(out[2]), qAlpha(color));
    }
}

QRgb tinted(QRgb color)
{
    const auto known = s_tints.constFind(color);
    return known != s_tints.constEnd() ? *known : *s_tints.insert(color, recolor(color, *s_recipe));
}

QImage tinted(QImage image)
{
    image = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < image.height(); y++) {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        std::transform(line, line + image.width(), line, [](QRgb color) { return qAlpha(color) ? tinted(color) : color; });
    }
    return image;
}

/// All "#rrggbb" of a style sheet or an SVG
QString tinted(const QString& text)
{
    static const QRegularExpression hex("#[0-9a-fA-F]{6}\\b");
    QString result;
    qsizetype done = 0;
    for (auto it = hex.globalMatch(text); it.hasNext();) {
        const auto match = it.next();
        result += text.mid(done, match.capturedStart() - done);
        result += QColor(tinted(QColor(match.captured()).rgb())).name();
        done = match.capturedEnd();
    }
    return result + text.mid(done);
}

bool isBrown()
{
    return s_recipe == &RECIPES[0];
}

/// QIcon::fromTheme() needs files, so the recolored theme is written to the disk once for every version of the launcher
void writeIconTheme()
{
    if (isBrown())
        return;
    const QDir source(":/icons/buckle"), target(iconThemeFolder() + "/" + iconThemeName());
    const QByteArray version = BuildConfig.printableVersionString().toUtf8() + " " + BuildConfig.GIT_COMMIT.toUtf8() + " 2";
    const QString versionFile = target.filePath("version");
    if (QFile file(versionFile); file.open(QFile::ReadOnly) && file.readAll() == version)
        return;

    bool ok = true;
    const auto write = [&ok](const QString& path, const QByteArray& data) {
        QFile file(path);
        ok = ok && file.open(QFile::WriteOnly) && file.write(data) == data.size();
    };
    for (const QString folder : { "24x24", "48x48", "scalable" }) {
        ok = ok && target.mkpath(folder);
        for (const auto& info : QDir(source.filePath(folder)).entryInfoList(QDir::Files)) {
            const QString path = target.filePath(folder + "/" + info.fileName());
            if (info.baseName() == "cat") {  // always ginger
                QFile file(info.filePath());
                ok = ok && file.open(QFile::ReadOnly);
                write(path, file.readAll());
            } else if (info.suffix() == "svg") {
                QFile file(info.filePath());
                ok = ok && file.open(QFile::ReadOnly);
                write(path, tinted(QString::fromUtf8(file.readAll())).toUtf8());
            } else {
                ok = ok && tinted(QImage(info.filePath())).save(path, "PNG");
            }
        }
    }
    QFile index(source.filePath("index.theme"));
    ok = ok && index.open(QFile::ReadOnly);
    write(target.filePath("index.theme"), index.readAll());
    if (ok)
        write(versionFile, version);
    else
        qWarning() << "Couldn't write the icons of the palette to" << target.path();
}

}  // namespace

QList<Palette> palettes()
{
    QList<Palette> result;
    for (const auto& recipe : RECIPES)
        result.append({ recipe.id, QCoreApplication::translate("PixelStyle", recipe.name), QColor(recolor(0xff6f4226, recipe)) });
    return result;
}

void setCurrentPalette(const QString& id)
{
    const auto* recipe = std::find_if(RECIPES.data(), RECIPES.data() + RECIPES.size(), [&id](const Recipe& r) { return id == r.id; });
    if (recipe == RECIPES.data() + RECIPES.size())
        recipe = RECIPES.data();
    if (recipe == s_recipe)
        return;
    s_recipe = recipe;
    s_tints.clear();
    s_pictures.clear();
    SIDE = tint(0x1f1915);
    SIDE_HOVER = tint(0x2a211b);
    TAN = tint(0xb98a5c);
    LIGHT_TAN = tint(0xe0c39c);
    LEATHER = tint(0x6f4226);
    DARK_LEATHER = tint(0x24130b);
    BACKGROUND = tint(0x14100d);
    writeIconTheme();
}

QColor tint(QRgb brown, int alpha)
{
    QColor color(tinted(brown | 0xff000000));
    color.setAlpha(alpha);
    return color;
}

QIcon icon(const QString& file)
{
    const QString path = iconThemeFolder() + "/" + iconThemeName() + "/" + file;
    // brown is better than nothing if the folder is read-only
    return QIcon(!isBrown() && QFile::exists(path) ? path : ":/icons/buckle/" + file);
}

QString iconThemeName()
{
    return isBrown() ? QString("buckle") : QString("buckle-") + s_recipe->id;
}

QString iconThemeFolder()
{
    return QDir("cache/palettes").absolutePath();
}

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
    auto& picture = s_pictures[name + QString::number(factor)];
    if (picture.isNull()) {
        QImage image(":/buckle_view/" + name);
        if (!isBrown() && (name == "leather.png" || name == "strap.png" || name == "belt.png"))
            image = tinted(image);
        picture = QPixmap::fromImage(image.scaled(image.size() * factor, Qt::IgnoreAspectRatio, Qt::FastTransformation));
    }
    return picture;
}

void drawStitches(QPainter& p, const QRect& rect)
{
    p.save();
    QPen pen(tint(0xb98a5c, 0x80), 2);
    pen.setDashPattern({ 4, 2 });
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawRect(rect.adjusted(5, 5, -5, -5));
    p.restore();
}

void drawLeatherHeader(QPainter& p, const QRect& rect)
{
    p.fillRect(rect, DARK_LEATHER);
    p.drawTiledPixmap(rect, scaled("leather.png", 4));
    p.fillRect(rect, QColor(0, 0, 0, 70));
    QPen pen(tint(0xb98a5c, 0xa0), 2);
    pen.setDashPattern({ 4, 2 });
    pen.setCapStyle(Qt::FlatCap);
    p.setPen(pen);
    p.drawLine(rect.left(), rect.top() + 3, rect.right(), rect.top() + 3);
    p.drawLine(rect.left(), rect.bottom() - 4, rect.right(), rect.bottom() - 4);
    p.fillRect(rect.left(), rect.bottom() - 1, rect.width(), 2, Qt::black);
}

bool isDangerous(const QAction* action)
{
    const QString name = action->objectName();
    return name.contains("Remove") || name.contains("Delete");
}

QPalette palette()
{
    QPalette p;
    p.setColor(QPalette::Window, BACKGROUND);
    p.setColor(QPalette::WindowText, CREAM);
    p.setColor(QPalette::Base, SIDE);
    p.setColor(QPalette::AlternateBase, tint(0x231c18));
    p.setColor(QPalette::Text, CREAM);
    p.setColor(QPalette::PlaceholderText, DIM);
    p.setColor(QPalette::Button, tint(0x3a2a1f));
    p.setColor(QPalette::ButtonText, CREAM);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::Highlight, LEATHER);
    p.setColor(QPalette::HighlightedText, CREAM);
    p.setColor(QPalette::Link, tint(0xe0a86c));
    p.setColor(QPalette::LinkVisited, TAN);
    p.setColor(QPalette::ToolTipBase, SIDE);
    p.setColor(QPalette::ToolTipText, CREAM);
    p.setColor(QPalette::Light, tint(0x4a382b));
    p.setColor(QPalette::Midlight, tint(0x3a2a1f));
    p.setColor(QPalette::Mid, tint(0x2a211b));
    p.setColor(QPalette::Dark, Qt::black);
    p.setColor(QPalette::Shadow, Qt::black);
    for (const auto role : { QPalette::WindowText, QPalette::Text, QPalette::ButtonText })
        p.setColor(QPalette::Disabled, role, DISABLED);
    return p;
}

QString styleSheet()
{
    static const QString family = pixelFont(16).families().value(0);
    return tinted(QString(R"(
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


#pageList { background: #1f1915; border: none; border-right: 2px solid #000000; padding: 8px; }
)")
                      .arg(family)) +
           menuStyleSheet();
}

QString menuStyleSheet()
{
    static const QString family = pixelFont(16).families().value(0);
    // Only the sizes matter, the rest is painted by PixelMenu: the left padding is for the icon, the right one for the arrow.
    return tinted(QString(R"(
QMenu {
    font-family: "%1"; font-size: 16px; font-weight: normal; color: #f1eee2; background: #1f1915;
    border: 2px solid #000000; border-radius: 0; margin: 0; padding: 4px; menu-scrollable: 1;
}
QMenu::item { background: transparent; border: none; margin: 0; padding: 7px 32px 7px 40px; height: 20px; }
QMenu::separator { background: #000000; height: 2px; margin: 4px 0; }
QToolTip { font-family: "%1"; font-size: 16px; background: #1f1915; border: 2px solid #000000; color: #f1eee2; padding: 4px; }
)")
                      .arg(family));
}

}  // namespace PixelStyle
