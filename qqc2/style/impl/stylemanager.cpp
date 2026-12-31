/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "stylemanager.h"

#include <KColorScheme>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KWindowSystem>
#if __has_include(<KX11Extras>)
#include <KX11Extras>
#endif

#include <QEvent>
#include <QGuiApplication>
#include <QImage>
#include <QLoggingCategory>
#include <QPointer>
#include <QRawFont>

#if HAVE_QTDBUS
#include <QDBusConnection>
#endif

namespace Darkly
{

StyleManager *StyleManager::self()
{
    // a child of the application, because it uses pixmaps
    static QPointer<StyleManager> instance;
    if (!instance) {
        instance = new StyleManager(qGuiApp);
    }
    return instance;
}

StyleManager::StyleManager(QObject *parent)
    : QObject(parent)
{
#if HAVE_QTDBUS
    // same signals as for the widget style
    auto dbus = QDBusConnection::sessionBus();
    for (const auto &path : {QStringLiteral("/DarklyStyle"), QStringLiteral("/DarklyDecoration")}) {
        dbus.connect(QString(), path, QStringLiteral("org.kde.Darkly.Style"), QStringLiteral("reparseConfiguration"), this, SLOT(reload()));
    }
#endif

    qGuiApp->installEventFilter(this);
    reload();
}

bool StyleManager::eventFilter(QObject *object, QEvent *event)
{
    if (object == qGuiApp && event->type() == QEvent::ApplicationPaletteChange) {
        reload();
    }
    return QObject::eventFilter(object, event);
}

void StyleManager::reload()
{
    StyleConfigData::self()->load();

    // see Style::loadConfiguration
    if (StyleConfigData::transparentDolphinView() && StyleConfigData::dolphinViewOpacity() == 100) {
        StyleConfigData::setDolphinViewOpacity(0);
    }

    const QString name = QCoreApplication::applicationName();
    m_opaque = StyleConfigData::opaqueApps().contains(name, Qt::CaseInsensitive) || StyleConfigData::forceOpaque().contains(name, Qt::CaseInsensitive);

    m_popupShadows.clear();
    loadColors();

    Q_EMIT changed();
}

void StyleManager::loadColors()
{
    m_schemeColors.clear();

    // The platform theme does this as well, but it has another object if the application has changed its name in the meantime
    KSharedConfig::openConfig()->reparseConfiguration();

    // the color scheme of the application, or the global one
    QPalette palette = KColorScheme::createApplicationPalette(KSharedConfigPtr());
    m_helper.keepTranslucent(palette);

    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        StylePalette &colors = m_palettes[group];
        colors = StylePalette(palette);
        colors.setCurrentColorGroup(group);

        const KColorScheme view(group, KColorScheme::View);
        colors.focus = view.decoration(KColorScheme::FocusColor).color();
        colors.hover = view.decoration(KColorScheme::HoverColor).color();
    }

    // see Helper::loadConfig in the widget style
    const KConfig applicationScheme(qGuiApp->property("KDE_COLOR_SCHEME_PATH").toString(), KConfig::SimpleConfig);
    const KConfigGroup applicationGroup(applicationScheme.group(QStringLiteral("WM")));
    const KConfigGroup globalGroup(StyleConfigData::self()->sharedConfig()->group(QStringLiteral("WM")));
    const QColor titleBar(applicationGroup.readEntry("activeBackground", globalGroup.readEntry("activeBackground", QColor(Qt::black))));
    m_translucentTitleBar = titleBar.alpha() < 255;
}

const StyleManager::SchemeColors &StyleManager::schemeColors(const Theme::ColorSet set, const QPalette::ColorGroup group) const
{
    const int key = int(group) * Theme::ColorSetCount + set;
    const auto found = m_schemeColors.constFind(key);
    if (found != m_schemeColors.constEnd()) {
        return *found;
    }

    KColorScheme::ColorSet schemeSet = KColorScheme::Window;
    switch (set) {
    case Theme::View:
        schemeSet = KColorScheme::View;
        break;
    case Theme::Button:
        schemeSet = KColorScheme::Button;
        break;
    case Theme::Selection:
        schemeSet = KColorScheme::Selection;
        break;
    case Theme::Tooltip:
        schemeSet = KColorScheme::Tooltip;
        break;
    case Theme::Complementary:
        schemeSet = KColorScheme::Complementary;
        break;
    case Theme::Header:
        schemeSet = KColorScheme::Header;
        break;
    default:
        break;
    }

    // same as PlasmaDesktopTheme::syncColors
    const KColorScheme scheme(group, schemeSet);
    const KColorScheme selection(group, KColorScheme::Selection);

    SchemeColors colors;
    colors.text = scheme.foreground().color();
    colors.background = scheme.background().color();
    colors.alternateBackground = scheme.background(KColorScheme::AlternateBackground).color();
    if (group != QPalette::Active) {
        // see Helper::keepTranslucent
        const SchemeColors &active = schemeColors(set, QPalette::Active);
        colors.background.setAlpha(qMin(active.background.alpha(), colors.background.alpha()));
        colors.alternateBackground.setAlpha(qMin(active.alternateBackground.alpha(), colors.alternateBackground.alpha()));
    }
    colors.barBackground = colors.background;
    if (set == Theme::Header) {
        // the header of a translucent window does not have another background than the window itself, see hasTranslucentWindows
        const SchemeColors &window = schemeColors(Theme::Window, group);
        if (window.background.alpha() < 255) {
            colors.background = window.background;
            colors.alternateBackground = window.alternateBackground;
        }
    }
    colors.highlight = selection.background().color();
    colors.highlightedText = selection.foreground().color();
    colors.focus = scheme.decoration(KColorScheme::FocusColor).color();
    colors.hover = scheme.decoration(KColorScheme::HoverColor).color();
    return *m_schemeColors.insert(key, colors);
}

bool StyleManager::isCustom(const Theme *theme, const QColor SchemeColors::*role, const QColor &color) const
{
    // The theme can have another color group than the item. An example is the selection in a view without focus
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        const QColor &defaultColor = schemeColors(theme->colorSet(), group).*role;
        if (color == defaultColor) {
            return false;
        }

        // the background is opaque inside of popups, see PlasmaDesktopTheme::syncColors
        if (role == &SchemeColors::background && color.alpha() == 255 && color.rgb() == defaultColor.rgb()) {
            return false;
        }
    }
    return true;
}

StylePalette StyleManager::palette(const Theme *theme, const Theme::ColorSet set, const QPalette::ColorGroup group, const bool inherited) const
{
    StylePalette palette(m_palettes[group]);
    if (!theme) {
        return palette;
    }

    // Colors that are different have been set by the application. All others are taken from the palette, because
    // a theme does not have the colors of other color sets
    const auto setColor = [&palette, group](const QPalette::ColorRole role, const QColor &color) {
        palette.setColor(group, role, color);
    };

    if (isCustom(theme, &SchemeColors::highlight, theme->highlightColor())) {
        setColor(QPalette::Highlight, theme->highlightColor());
    }
    if (isCustom(theme, &SchemeColors::highlightedText, theme->highlightedTextColor())) {
        setColor(QPalette::HighlightedText, theme->highlightedTextColor());
    }
    if (isCustom(theme, &SchemeColors::focus, theme->focusColor())) {
        palette.focus = theme->focusColor();
    }
    if (isCustom(theme, &SchemeColors::hover, theme->hoverColor())) {
        palette.hover = theme->hoverColor();
    }

    QColor text(theme->textColor());
    QColor background(theme->backgroundColor());
    const bool isCustom(this->isCustom(theme, &SchemeColors::text, text) || this->isCustom(theme, &SchemeColors::background, background));
    if (!isCustom) {
        text = schemeColors(set, group).text;
        background = schemeColors(set, group).background;
    }
    switch (set) {
    case Theme::Button:
        if (isCustom) {
            setColor(QPalette::Button, background);
            setColor(QPalette::ButtonText, text);
        }
        break;

    case Theme::View:
        if (isCustom) {
            setColor(QPalette::Base, background);
            setColor(QPalette::Text, text);
        }
        if (this->isCustom(theme, &SchemeColors::alternateBackground, theme->alternateBackgroundColor())) {
            setColor(QPalette::AlternateBase, theme->alternateBackgroundColor());
        }
        break;

    case Theme::Tooltip:
        // QPalette always has the ones of active windows
        if (isCustom) {
            setColor(QPalette::ToolTipBase, background);
            setColor(QPalette::ToolTipText, text);
        }
        Q_FALLTHROUGH();

    default:
        setColor(QPalette::Window, background);
        setColor(QPalette::WindowText, text);
        break;
    }

    if (inherited) {
        setColor(QPalette::Window, background);
        setColor(QPalette::WindowText, text);
    }

    return palette;
}

QColor StyleManager::backgroundColor(const Theme::ColorSet set, const QPalette::ColorGroup group) const
{
    return schemeColors(set, group).background;
}

QColor StyleManager::barColor(const Theme::ColorSet set, const QPalette::ColorGroup group) const
{
    return schemeColors(set, group).barBackground;
}

StyleManager::Theme::ColorSet StyleManager::backgroundSet(const QColor &color) const
{
    int set = 0;
    while (set < Theme::ColorSetCount && backgroundColor(static_cast<Theme::ColorSet>(set), QPalette::Active).rgba() != color.rgba()) {
        ++set;
    }
    return static_cast<Theme::ColorSet>(set);
}

bool StyleManager::isCompositingActive()
{
#if __has_include(<KX11Extras>)
    if (KWindowSystem::isPlatformX11()) {
        return KX11Extras::compositingActive();
    }
#endif
    // there is always one on Wayland
    return KWindowSystem::isPlatformWayland();
}

bool StyleManager::hasTranslucentWindows() const
{
    // see Style::isTranslucentWindow
    if (m_opaque) {
        return false;
    }
    const bool translucentBars = StyleConfigData::toolBarOpacity() < 100 || StyleConfigData::menuBarOpacity() < 100 || StyleConfigData::tabBarOpacity() < 100
        || StyleConfigData::dolphinSidebarOpacity() < 100 || StyleConfigData::dolphinViewOpacity() < 100;
    return (translucentBars || m_translucentTitleBar || m_palettes[QPalette::Active].color(QPalette::Window).alpha() < 255) && isCompositingActive();
}

std::optional<qreal> StyleManager::opacity(const Area area) const
{
    int value = 100;
    switch (area) {
    case NoArea:
        break;
    case MenuBar:
        value = StyleConfigData::menuBarOpacity();
        break;
    case ToolBar:
        value = StyleConfigData::toolBarOpacity();
        break;
    case TabBar:
        value = StyleConfigData::tabBarOpacity();
        break;
    case SideBar:
        // see Style::eventFilterDockWidget
        value = StyleConfigData::dockWidgetDrawFrame() ? 100 : StyleConfigData::dolphinSidebarOpacity();
        break;
    case View:
        value = StyleConfigData::dolphinViewOpacity();
        break;
    }
    return value < 100 && hasTranslucentWindows() ? std::optional(qMax(0, value) / 100.0) : std::nullopt;
}

bool StyleManager::isTranslucent(const Area area) const
{
    if (!hasTranslucentWindows()) {
        return false;
    }

    const StylePalette &palette = m_palettes[QPalette::Active];
    if (palette.color(QPalette::Window).alpha() < 255 || opacity(area)) {
        return true;
    }
    switch (area) {
    case NoArea:
        return palette.color(QPalette::Base).alpha() < 255 || opacity(SideBar) || opacity(View);
    case MenuBar:
    case ToolBar:
        return barColor(Theme::Header, QPalette::Active).alpha() < 255;
    default:
        return false;
    }
}

bool StyleManager::hasSubpixelText()
{
    static const bool result = []() {
        // There is no other way to find out, QPainter only uses it if the paint device is a widget. It is not possible without a warning
        QLoggingCategory *category = QLoggingCategory::defaultCategory();
        const bool hasWarnings = category->isWarningEnabled();
        category->setEnabled(QtWarningMsg, false);
        const QRawFont font = QRawFont::fromFont(QGuiApplication::font());
        const QList<quint32> glyphs = font.glyphIndexesForString(QStringLiteral("M"));
        const QImage image = glyphs.isEmpty() ? QImage() : font.alphaMapForGlyph(glyphs.first(), QRawFont::SubPixelAntialiasing);
        category->setEnabled(QtWarningMsg, hasWarnings);

        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QRgb pixel = image.pixel(x, y);
                if (qRed(pixel) != qBlue(pixel)) {
                    return true;
                }
            }
        }
        return false;
    }();
    return result;
}

QColor StyleManager::windowColor(const QColor &color)
{
    QColor result(color);
    const qreal transparency(1 - color.alphaF());
    result.setAlphaF(1 - transparency * transparency);
    return result;
}

bool StyleManager::isWindowColor(const QColor &color) const
{
    for (const auto group : {QPalette::Active, QPalette::Inactive}) {
        for (int set = 0; set < Theme::ColorSetCount; ++set) {
            const QColor background(backgroundColor(static_cast<Theme::ColorSet>(set), group));
            if (color.rgba() == background.rgba() || color.rgba() == windowColor(background).rgba()) {
                return true;
            }
        }
    }
    return false;
}

bool StyleManager::isBackgroundColor(const QColor &color, const Theme::ColorSet set) const
{
    // same as PlasmaDesktopTheme::updateCutout
    const auto isSimilar = [&color](const QColor &other) {
        constexpr float tolerance = 0.1f;
        return (color.alpha() < 255 || other.alpha() == 255) && qAbs(color.redF() - other.redF()) < tolerance
            && qAbs(color.greenF() - other.greenF()) < tolerance && qAbs(color.blueF() - other.blueF()) < tolerance;
    };
    for (const auto group : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
        const SchemeColors &colors = schemeColors(set, group);
        if (isSimilar(colors.background) || isSimilar(colors.alternateBackground)) {
            return true;
        }
    }
    return false;
}

qreal StyleManager::backgroundOpacity(const Theme::ColorSet set) const
{
    const SchemeColors &colors = schemeColors(set, QPalette::Active);
    return qMax(colors.background.alphaF(), colors.alternateBackground.alphaF());
}

QPalette StyleManager::iconPalette(const Theme *theme, const Theme::ColorSet set, const QPalette::ColorGroup group, const bool inherited) const
{
    // KIconLoader uses the palette of the application for active windows, unless the one of the widget is different
    QPalette palette(m_palettes[QPalette::Active]);
    if (!theme) {
        return palette;
    }

    const bool isWidget(set == Theme::Window || set == Theme::View || set == Theme::Button);
    if (isCustom(theme, &SchemeColors::text, theme->textColor())) {
        palette.setColor(QPalette::Active, QPalette::WindowText, theme->textColor());
        palette.setColor(QPalette::Active, QPalette::Window, theme->backgroundColor());
    } else if (inherited && !isWidget) {
        palette.setColor(QPalette::Active, QPalette::WindowText, schemeColors(set, group).text);
        palette.setColor(QPalette::Active, QPalette::Window, schemeColors(set, group).background);
    }
    if (isCustom(theme, &SchemeColors::highlight, theme->highlightColor()) || isCustom(theme, &SchemeColors::highlightedText, theme->highlightedTextColor())) {
        palette.setColor(QPalette::Active, QPalette::Highlight, theme->highlightColor());
        palette.setColor(QPalette::Active, QPalette::HighlightedText, theme->highlightedTextColor());
    }
    return palette;
}

const PopupShadow &StyleManager::popupShadow(const qreal scale)
{
    const int key = qRound(scale * 1024);
    auto shadow = m_popupShadows.find(key);
    if (shadow == m_popupShadows.end()) {
        shadow = m_popupShadows.insert(key, PopupShadow::create(scale));
    }
    return *shadow;
}

}

#include "moc_stylemanager.cpp"
