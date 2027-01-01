/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
    SPDX-FileCopyrightText: 2021 Arjen Hiemstra <ahiemstra@heimr.nl>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#include "plasmadesktoptheme.h"

#if HAVE_QTDBUS
#include <QDBusConnection>
#endif

#include <QFontDatabase>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QSGRendererInterface>

#include <KColorScheme>
#include <KColorUtils>
#include <KConfigGroup>
#include <KIconColors>
#include <KSharedConfig>

#include <algorithm>

class StyleSingleton : public QObject
{
    Q_OBJECT

public:
    struct Colors {
        QPalette palette;
        KColorScheme selectionScheme;
        KColorScheme scheme;
    };

    explicit StyleSingleton()
        : QObject()
        , buttonScheme(QPalette::Active, KColorScheme::ColorSet::Button)
        , viewScheme(QPalette::Active, KColorScheme::ColorSet::View)
        , frameContrast(KColorScheme::frameContrast())
    {
#if HAVE_QTDBUS
        // Use DBus in order to listen for settings changes directly, as the
        // QApplication doesn't expose the font variants we're looking for,
        // namely smallFont.
        QDBusConnection::sessionBus().connect(QString(),
                                              QStringLiteral("/KDEPlatformTheme"),
                                              QStringLiteral("org.kde.KDEPlatformTheme"),
                                              QStringLiteral("refreshFonts"),
                                              this,
                                              SLOT(notifyWatchersConfigurationChange()));
#endif
        connect(qGuiApp, &QGuiApplication::fontDatabaseChanged, this, &StyleSingleton::notifyWatchersConfigurationChange);
        qGuiApp->installEventFilter(this);

#ifndef Q_OS_ANDROID
        // Native rendering is what QtWidgets does. QtTextRendering ignores the settings for the antialiasing of fonts, it always uses colors
        // for the edges of the letters. This is not possible in translucent windows. The distortion of native rendering with fractional
        // scale factors is avoided by the style, see TextShift
        QQuickWindow::TextRenderType defaultTextRenderType = QQuickWindow::NativeTextRendering;

        // Allow setting the text rendering type with an environment variable
        QByteArrayList validInputs = {"qttextrendering", "qtrendering", "nativetextrendering", "nativerendering"};
        QByteArray input = qgetenv("QT_QUICK_DEFAULT_TEXT_RENDER_TYPE").toLower();
        if (validInputs.contains(input)) {
            if (input == validInputs[0] || input == validInputs[1]) {
                defaultTextRenderType = QQuickWindow::QtTextRendering;
            } else {
                defaultTextRenderType = QQuickWindow::NativeTextRendering;
            }
        }
        QQuickWindow::setTextRenderType(defaultTextRenderType);
#else
        // Native rendering on android is broken, so prefer Qt rendering in
        // this case.
        QQuickWindow::setTextRenderType(QQuickWindow::QtTextRendering);
#endif
    }

    void refresh()
    {
        m_cache.clear();
        // see StyleManager::loadColors
        KSharedConfig::openConfig()->reparseConfiguration();
        buttonScheme = KColorScheme(QPalette::Active, KColorScheme::ColorSet::Button);
        viewScheme = KColorScheme(QPalette::Active, KColorScheme::ColorSet::View);
        frameContrast = KColorScheme::frameContrast();

        notifyWatchersPaletteChange();
        // see syncFonts
        notifyWatchersConfigurationChange();
    }

    bool hasTranslucentWindows()
    {
        return loadColors(Kirigami::Platform::PlatformTheme::Window, QPalette::Active).scheme.background().color().alpha() < 255;
    }

    Colors loadColors(Kirigami::Platform::PlatformTheme::ColorSet cs, QPalette::ColorGroup group)
    {
        const auto key = qMakePair(cs, group);
        auto it = m_cache.constFind(key);
        if (it != m_cache.constEnd()) {
            return *it;
        }

        using Kirigami::Platform::PlatformTheme;

        KColorScheme::ColorSet set;

        switch (cs) {
        case PlatformTheme::Button:
            set = KColorScheme::ColorSet::Button;
            break;
        case PlatformTheme::Selection:
            set = KColorScheme::ColorSet::Selection;
            break;
        case PlatformTheme::Tooltip:
            set = KColorScheme::ColorSet::Tooltip;
            break;
        case PlatformTheme::View:
            set = KColorScheme::ColorSet::View;
            break;
        case PlatformTheme::Complementary:
            set = KColorScheme::ColorSet::Complementary;
            break;
        case PlatformTheme::Header:
            set = KColorScheme::ColorSet::Header;
            break;
        case PlatformTheme::Window:
        default:
            set = KColorScheme::ColorSet::Window;
        }

        // The selection of an inactive window has other colors by default. Qt Quick applications use it for the current item of a side bar,
        // and this one would not be visible anymore with many color schemes
        const QPalette::ColorGroup selectionGroup = group == QPalette::Inactive ? QPalette::Active : group;
        Colors ret = {{},
                      KColorScheme(selectionGroup, KColorScheme::ColorSet::Selection),
                      KColorScheme(set == KColorScheme::ColorSet::Selection ? selectionGroup : group, set)};

        QPalette pal;
        for (auto state : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            pal.setBrush(state, QPalette::WindowText, ret.scheme.foreground());
            pal.setBrush(state, QPalette::Window, ret.scheme.background());
            pal.setBrush(state, QPalette::Base, ret.scheme.background());
            pal.setBrush(state, QPalette::Text, ret.scheme.foreground());
            pal.setBrush(state, QPalette::Button, ret.scheme.background());
            pal.setBrush(state, QPalette::ButtonText, ret.scheme.foreground());
            pal.setBrush(state, QPalette::Highlight, ret.selectionScheme.background());
            pal.setBrush(state, QPalette::HighlightedText, ret.selectionScheme.foreground());
            pal.setBrush(state, QPalette::ToolTipBase, ret.scheme.background());
            pal.setBrush(state, QPalette::ToolTipText, ret.scheme.foreground());

            pal.setColor(state, QPalette::Light, ret.scheme.shade(KColorScheme::LightShade));
            pal.setColor(state, QPalette::Midlight, ret.scheme.shade(KColorScheme::MidlightShade));
            pal.setColor(state, QPalette::Mid, ret.scheme.shade(KColorScheme::MidShade));
            pal.setColor(state, QPalette::Dark, ret.scheme.shade(KColorScheme::DarkShade));
            pal.setColor(state, QPalette::Shadow, QColor(0, 0, 0, 51 /* 20% */)); // ret.scheme.shade(KColorScheme::ShadowShade));

            pal.setBrush(state, QPalette::AlternateBase, ret.scheme.background(KColorScheme::AlternateBackground));
            pal.setBrush(state, QPalette::Link, ret.scheme.foreground(KColorScheme::LinkText));
            pal.setBrush(state, QPalette::LinkVisited, ret.scheme.foreground(KColorScheme::VisitedText));

            pal.setBrush(state, QPalette::PlaceholderText, ret.scheme.foreground(KColorScheme::InactiveText));
            pal.setBrush(state,
                         QPalette::BrightText,
                         KColorUtils::hcyColor(KColorUtils::hue(pal.buttonText().color()),
                                               KColorUtils::chroma(pal.buttonText().color()),
                                               1 - KColorUtils::luma(pal.buttonText().color())));
        }
        ret.palette = pal;
        m_cache.insert(key, ret);
        return ret;
    }

    void notifyWatchersPaletteChange()
    {
        for (auto watcher : std::as_const(watchers)) {
            watcher->syncColors();
        }
    }

    Q_SLOT void notifyWatchersConfigurationChange()
    {
        for (auto watcher : std::as_const(watchers)) {
            watcher->syncFonts();
        }
    }

    KColorScheme buttonScheme;
    KColorScheme viewScheme;
    qreal frameContrast;

    QList<PlasmaDesktopTheme *> watchers;

protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (obj != qGuiApp) {
            return false;
        }

        if (event->type() == QEvent::ApplicationFontChange) {
            notifyWatchersConfigurationChange();
        }
        if (event->type() == QEvent::ApplicationPaletteChange) {
            refresh();
        }
        return false;
    }

private:
    QHash<QPair<Kirigami::Platform::PlatformTheme::ColorSet, QPalette::ColorGroup>, Colors> m_cache;
};

Q_GLOBAL_STATIC(StyleSingleton, s_style);

PlasmaDesktopTheme::PlasmaDesktopTheme(QObject *parent)
    : PlatformTheme(parent)
{
    setSupportsIconColoring(true);

    auto parentItem = qobject_cast<QQuickItem *>(parent);
    if (parentItem) {
        connect(parentItem, &QQuickItem::enabledChanged, this, &PlasmaDesktopTheme::syncColors);
        connect(parentItem, &QQuickItem::visibleChanged, this, &PlasmaDesktopTheme::syncColors);
        connect(parentItem, &QQuickItem::windowChanged, this, &PlasmaDesktopTheme::syncWindow);

        m_isRectangle = parentItem->inherits("QQuickRectangle") || parentItem->inherits("ShadowedRectangle");
        if (m_isRectangle) {
            connect(parentItem, SIGNAL(colorChanged()), this, SLOT(updateCutout()), Qt::QueuedConnection);
            connect(parentItem, &QQuickItem::opacityChanged, this, &PlasmaDesktopTheme::updateCutout, Qt::QueuedConnection);
        }
    }

    s_style->watchers.append(this);

    syncFonts();

    syncWindow();
    if (!m_window) {
        syncColors();
    }
}

PlasmaDesktopTheme::~PlasmaDesktopTheme()
{
    s_style->watchers.removeOne(this);
}

void PlasmaDesktopTheme::syncFonts()
{
    // The colors of a pixel can not be antialiased on their own in a translucent window, there is only one alpha channel for all of them
    const QObject *options = styleOptions();
    const bool isTranslucent =
        options ? options->property("windowFont").value<QFont>().styleStrategy() == QFont::NoSubpixelAntialias : s_style->hasTranslucentWindows();
    const auto textFont = [isTranslucent](QFont font) {
        if (isTranslucent) {
            font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() | QFont::NoSubpixelAntialias));
        }
        return font;
    };
    setDefaultFont(textFont(qGuiApp->font()));
    setSmallFont(textFont(QFontDatabase::systemFont(QFontDatabase::SmallestReadableFont)));
    setFixedWidthFont(textFont(QFontDatabase::systemFont(QFontDatabase::FixedFont)));
}

void PlasmaDesktopTheme::syncWindow()
{
    if (m_window) {
        disconnect(m_window.data(), &QWindow::activeChanged, this, &PlasmaDesktopTheme::syncColors);
    }

    QWindow *window = nullptr;

    auto parentItem = qobject_cast<QQuickItem *>(parent());
    if (parentItem) {
        QQuickWindow *qw = parentItem->window();

        window = QQuickRenderControl::renderWindowFor(qw);
        if (!window) {
            window = qw;
        } else {
            // see isConfigModule. The color of other windows can depend on the theme, so that this would be a loop
            connect(qw, &QQuickWindow::colorChanged, this, &PlasmaDesktopTheme::syncColors, Qt::UniqueConnection);
        }
        if (qw) {
            connect(qw, &QQuickWindow::sceneGraphInitialized, this, &PlasmaDesktopTheme::syncWindow, Qt::UniqueConnection);
        }
    }
    m_window = window;

    if (window) {
        connect(m_window.data(), &QWindow::activeChanged, this, &PlasmaDesktopTheme::syncColors);
        syncColors();
    }
}

QIcon PlasmaDesktopTheme::iconFromTheme(const QString &name, const QColor &customColor)
{
    if (customColor != Qt::transparent) {
        KIconColors colors;
        colors.setText(customColor);
        return KDE::icon(name, colors);
    } else {
        return KDE::icon(name);
    }
}

bool PlasmaDesktopTheme::isAboveContents(const QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        if (item->inherits("QQuickPopupItem")) {
            const QObject *popup = item->parent();
            if (popup && popup->inherits("QQuickDrawer")) {
                // the contents are next to it if it is not modal
                connect(popup, SIGNAL(modalChanged()), this, SLOT(syncColors()), Qt::UniqueConnection);
                if (!popup->property("modal").toBool()) {
                    return false;
                }
            }
        } else if (item->inherits("QQuickOverlay")) {
            return true;
        }
    }
    return false;
}

bool PlasmaDesktopTheme::isConfigModule(const QQuickWindow *window)
{
    // see WindowSurface::isConfigModule and WindowSurface::updateWidget
    if (window->color().alpha() > 0 || window->property("_darkly_hasBackground").toBool()) {
        return false;
    }
    const QList<QQuickItem *> items = window->contentItem()->childItems();
    return std::any_of(items.cbegin(), items.cend(), [](const QQuickItem *item) {
        return item->metaObject()->indexOfProperty("kcm") >= 0;
    });
}

QObject *PlasmaDesktopTheme::styleOptions() const
{
    // each engine has its own, but all of them are the same
    static QPointer<QObject> options;
    if (!options) {
        if (QQmlEngine *engine = qmlEngine(parent())) {
            options = engine->singletonInstance<QObject *>("org.kde.darkly.impl", "StyleOptions");
            if (options) {
                connect(options, SIGNAL(changed()), s_style, SLOT(notifyWatchersConfigurationChange()));
            }
        }
    }
    return options;
}

void PlasmaDesktopTheme::updateCutout()
{
    // A rectangle with one of these colors is a background. Nothing shines through an opaque one, and this must not be different if the
    // color scheme is translucent. It is often a bit lighter or darker
    auto rectangle = static_cast<QQuickItem *>(parent());
    const QColor color = rectangle->property("color").value<QColor>();
    const auto isSimilar = [&color](const QColor &other) {
        constexpr float tolerance = 0.1f;
        return (other.alpha() < 255) == (color.alpha() < 255) && qAbs(color.alphaF() - other.alphaF()) < tolerance
            && qAbs(color.redF() - other.redF()) < tolerance && qAbs(color.greenF() - other.greenF()) < tolerance
            && qAbs(color.blueF() - other.blueF()) < tolerance;
    };

    // it can also be the background of a part of the window that is translucent on its own
    QObject *options = styleOptions();
    const bool hasTranslucentPanels = options && options->property("translucentPanels").toBool();
    if (options) {
        connect(options, SIGNAL(changed()), this, SLOT(updateCutout()), Qt::UniqueConnection);
    }

    if (!isSimilar(backgroundColor()) && !isSimilar(alternateBackgroundColor())) {
        if (m_cutout) {
            delete m_cutout;
            syncColors();
        }
        return;
    }

    // Notifications are on top of other items, and they are a bit translucent on their own, see CutoutNode::setInheritedOpacity
    const bool isOverlay = rectangle->opacity() > 0.7 && rectangle->opacity() < 1;
    QQmlEngine *engine = qmlEngine(rectangle);
    if (m_cutout || !engine || (color.alpha() == 255 && !hasTranslucentPanels && !isOverlay)) {
        return;
    }

    static const QString name = QStringLiteral("org.kde.darkly.RectangleCutout");
    auto component = engine->findChild<QQmlComponent *>(name, Qt::FindDirectChildrenOnly);
    if (!component) {
        component = new QQmlComponent(engine, engine);
        component->setObjectName(name);
        component->loadFromModule("org.kde.darkly.impl", "RectangleCutout");
    }
    m_cutout = qobject_cast<QQuickItem *>(component->create(qmlContext(rectangle)));
    if (m_cutout) {
        connect(m_cutout, SIGNAL(colorOpacityChanged()), this, SLOT(syncColors()));
        m_cutout->setParent(rectangle);
        m_cutout->setParentItem(rectangle);
    }
}

void PlasmaDesktopTheme::syncColors()
{
    if (QCoreApplication::closingDown()) {
        return;
    }

    QPalette::ColorGroup group = (QPalette::ColorGroup)colorGroup();
    auto parentItem = qobject_cast<QQuickItem *>(parent());
    if (parentItem) {
        if (!parentItem->isVisible()) {
            return;
        }
        if (!parentItem->isEnabled()) {
            group = QPalette::Disabled;
        } else if (m_window && !m_window->isActive() && m_window->isExposed()) {
            // Why also checking the window is exposed?
            // in the case of QQuickWidget the window() will never be active
            // and the widgets will always have the inactive palette.
            // better to always show it active than always show it inactive
            group = QPalette::Inactive;
        }
    }

    const auto colors = s_style->loadColors(colorSet(), group);

    Kirigami::Platform::PlatformThemeChangeTracker tracker(this);
    resetAreaColors();

    // foreground
    setTextColor(colors.scheme.foreground(KColorScheme::NormalText).color());
    setDisabledTextColor(colors.scheme.foreground(KColorScheme::InactiveText).color());
    setHighlightedTextColor(colors.selectionScheme.foreground(KColorScheme::NormalText).color());
    setActiveTextColor(colors.scheme.foreground(KColorScheme::ActiveText).color());
    setLinkColor(colors.scheme.foreground(KColorScheme::LinkText).color());
    setVisitedLinkColor(colors.scheme.foreground(KColorScheme::VisitedText).color());
    setNegativeTextColor(colors.scheme.foreground(KColorScheme::NegativeText).color());
    setNeutralTextColor(colors.scheme.foreground(KColorScheme::NeutralText).color());
    setPositiveTextColor(colors.scheme.foreground(KColorScheme::PositiveText).color());

    // background
    setHighlightColor(colors.selectionScheme.background(KColorScheme::NormalBackground).color());

    // The header of a translucent window does not have another background than the window itself, see StyleManager::hasTranslucentWindows
    const bool isTranslucentHeader = colorSet() == Header && s_style->loadColors(Window, QPalette::Active).scheme.background().color().alpha() < 255;
    const ColorSet backgroundSet = isTranslucentHeader ? Window : colorSet();

    // Color schemes have effects for inactive windows and disabled items. They mix an opaque color into all others, which makes these opaque
    // as well. Same as Darkly, use the alpha channel of the original one
    const auto schemeBackground = [backgroundSet, group](const KColorScheme::BackgroundRole role) {
        QColor color = s_style->loadColors(backgroundSet, group).scheme.background(role).color();
        if (group != QPalette::Active) {
            color.setAlpha(qMin(s_style->loadColors(backgroundSet, QPalette::Active).scheme.background(role).color().alpha(), color.alpha()));
        }
        return color;
    };

    QColor background = schemeBackground(KColorScheme::NormalBackground);
    const QQuickWindow *window = parentItem ? parentItem->window() : nullptr;
    if (background.alpha() < 255 && window) {
        if (window->rendererInterface()->graphicsApi() == QSGRendererInterface::Software && isAboveContents(parentItem)) {
            // The compositor blurs what is behind of a translucent window, but not what is below of a popup in the same window. This would
            // make it unreadable, and it is not possible to cut it out, see updateCutout
            background.setAlpha(255);
        } else if (backgroundSet == Window && isConfigModule(window)) {
            // the widget below of it already has this color
            background.setAlpha(0);
        }
    }
    setBackgroundColor(background);

    // HACK: It's awful, but people sometimes complain about their color scheme not working well with the theme.
    // This is because I'm using colors that weren't used before and lots of themes have bad colors for previously unused colors.
    QColor alternateBackgroundOriginalColor = schemeBackground(KColorScheme::AlternateBackground);
    // #bdc3c7 is the old default for the Breeze color scheme.
    // #4d4d4d is the old default for the Breeze Dark color scheme.
    // Most color schemes use one of these 2 colors.
    if (colorSet() == ColorSet::Button && (alternateBackgroundOriginalColor == QColor("#bdc3c7") || alternateBackgroundOriginalColor == QColor("#4d4d4d"))) {
        setAlternateBackgroundColor(KColorUtils::tint(background, highlightColor(), 0.4));
    } else {
        setAlternateBackgroundColor(alternateBackgroundOriginalColor);
    }
    setActiveBackgroundColor(colors.scheme.background(KColorScheme::ActiveBackground).color());
    setLinkBackgroundColor(colors.scheme.background(KColorScheme::LinkBackground).color());
    setVisitedLinkBackgroundColor(colors.scheme.background(KColorScheme::VisitedBackground).color());
    setNegativeBackgroundColor(colors.scheme.background(KColorScheme::NegativeBackground).color());
    setNeutralBackgroundColor(colors.scheme.background(KColorScheme::NeutralBackground).color());
    setPositiveBackgroundColor(colors.scheme.background(KColorScheme::PositiveBackground).color());

    // decoration
    setHoverColor(colors.scheme.decoration(KColorScheme::HoverColor).color());
    setFocusColor(colors.scheme.decoration(KColorScheme::FocusColor).color());
    setFrameContrast(s_style->frameContrast);

    setAreaColors();
}

void PlasmaDesktopTheme::syncFrameContrast()
{
    if (QCoreApplication::closingDown()) {
        return;
    }

    QPalette::ColorGroup group = (QPalette::ColorGroup)colorGroup();
    auto parentItem = qobject_cast<QQuickItem *>(parent());
    if (parentItem) {
        if (!parentItem->isVisible()) {
            return;
        }
        if (!parentItem->isEnabled()) {
            group = QPalette::Disabled;
        } else if (m_window && !m_window->isActive() && m_window->isExposed()) {
            group = QPalette::Inactive;
        }
    }

    const auto colors = s_style->loadColors(colorSet(), group);

    Kirigami::Platform::PlatformThemeChangeTracker tracker(this);

    setTextColor(colors.scheme.foreground(KColorScheme::NormalText).color());
    setDisabledTextColor(colors.scheme.foreground(KColorScheme::InactiveText).color());

    setBackgroundColor(colors.scheme.background(KColorScheme::NormalBackground).color());
    setFrameContrast(s_style->frameContrast);
}

void PlasmaDesktopTheme::setAreaColors()
{
    const qreal opacity = m_cutout ? m_cutout->property("colorOpacity").toReal() : -1;
    if (opacity < 0) {
        return;
    }

    // most rectangles inherit their colors, so that they can only be overridden
    const auto translucent = [opacity](QColor color) {
        color.setAlphaF(opacity);
        return color;
    };
    setCustomBackgroundColor(translucent(backgroundColor()));
    setCustomAlternateBackgroundColor(translucent(alternateBackgroundColor()));
    m_hasAreaColors = true;
}

void PlasmaDesktopTheme::resetAreaColors()
{
    if (m_hasAreaColors) {
        m_hasAreaColors = false;
        setCustomBackgroundColor(QColor());
        setCustomAlternateBackgroundColor(QColor());
    }
}

bool PlasmaDesktopTheme::event(QEvent *event)
{
    // all signals are only emitted once
    Kirigami::Platform::PlatformThemeChangeTracker tracker(this);

    if (event->type() == Kirigami::Platform::PlatformThemeEvents::DataChangedEvent::type) {
        syncColors();
        // everything that does not inherit its colors has fonts of its own as well
        syncFonts();
    }

    if (event->type() == Kirigami::Platform::PlatformThemeEvents::ColorSetChangedEvent::type) {
        syncColors();
    }

    if (event->type() == Kirigami::Platform::PlatformThemeEvents::ColorGroupChangedEvent::type) {
        syncColors();
    }

    // the inherited colors are different now
    if (m_hasAreaColors && event->type() == Kirigami::Platform::PlatformThemeEvents::ColorChangedEvent::type
        && static_cast<Kirigami::Platform::PlatformThemeEvents::ColorChangedEvent *>(event)->sender != this) {
        syncColors();
    }

    if (event->type() == Kirigami::Platform::PlatformThemeEvents::FrameContrastChangedEvent::type) {
        syncFrameContrast();
    }

    return PlatformTheme::event(event);
}

#include "moc_plasmadesktoptheme.cpp"
#include "plasmadesktoptheme.moc"
