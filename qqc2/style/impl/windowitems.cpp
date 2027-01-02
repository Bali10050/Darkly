/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "windowitems.h"

#include "cutoutnode.h"
#include "darklygeometry.h"
#include "menuitems.h"
#include "quickwidgetinterface.h"
#include "viewitems.h"

#include <KWindowEffects>

#include <QGuiApplication>
#include <QHash>
#include <QMetaMethod>
#include <QPainter>
#include <QPluginLoader>
#include <QQmlProperty>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QSGRectangleNode>
#include <QSGRendererInterface>
#include <QSGTransformNode>
#include <QScopedValueRollback>
#include <QTimerEvent>

#include <algorithm>
#include <cmath>

namespace Darkly
{

namespace
{

using ColorSet = StyleManager::Theme::ColorSet;

//* colors that are used by an item of an application
ColorSet colorSetOf(const QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        if (const auto theme = static_cast<const StyleManager::Theme *>(qmlAttachedPropertiesObject<StyleManager::Theme>(item, false))) {
            return theme->colorSet();
        }
    }
    return StyleManager::Theme::Window;
}

//* color of something that an application has painted on its own
QColor rectangleColor(const QQuickItem *item)
{
    const bool isRectangle(item->inherits("QQuickRectangle") || item->inherits("ShadowedRectangle"));
    return isRectangle ? item->property("color").value<QColor>() : QColor(Qt::transparent);
}

//* true for separators, which must be visible on top of a background with almost the same color
bool isLine(const QSizeF &size)
{
    constexpr int maximum = 4;
    return size.width() < maximum || size.height() < maximum;
}

//* opacity of what has to be below of something translucent, so that both of them together have the given one
float missingOpacity(const float opacity, const float total)
{
    return opacity < 1 ? qMax(0.0f, (total - opacity) / (1 - opacity)) : 0;
}

//* same for a color, which is not needed at all if it is already opaque enough
QColor missingColor(QColor color, const float opacity)
{
    if (color.alpha() < 255) {
        color.setAlphaF(missingOpacity(color.alphaF(), opacity));
    }
    return color;
}

//* closest background that is below of an item
const QQuickItem *backgroundBelow(const QQuickItem *item)
{
    const auto isFrame = [](const QQuickItem *item) {
        return item->isVisible()
            && (qobject_cast<const FramePanel *>(item) || qobject_cast<const GroupBoxPanel *>(item) || qobject_cast<const PopupPanel *>(item));
    };

    for (const QQuickItem *parent = item->parentItem(); parent; parent = parent->parentItem()) {
        if (rectangleColor(parent).alpha() > 0) {
            return parent;
        }
        const auto background = parent->property("background").value<QQuickItem *>();
        if (!background || background == item || !background->isVisible()) {
            continue;
        }
        // The others are only visible if they are selected, or if the mouse is above of them
        const QList<QQuickItem *> children = background->childItems();
        if (qobject_cast<const BackgroundPanel *>(background) || rectangleColor(background).alpha() > 0 || isFrame(background)
            || std::any_of(children.cbegin(), children.cend(), isFrame)) {
            return background;
        }
    }
    return nullptr;
}

}

//______________________________________________________________
QHash<const QQuickWindow *, WindowSurface *> WindowSurface::s_surfaces;

WindowSurface *WindowSurface::of(QQuickWindow *window)
{
    if (!window) {
        return nullptr;
    }

    WindowSurface *surface = s_surfaces.value(window);
    return surface ? surface : new WindowSurface(window);
}

WindowSurface::WindowSurface(QQuickWindow *window)
    : QObject(window)
    , m_window(window)
    , m_color(window->color())
{
    s_surfaces.insert(window, this);
    connect(window, &QQuickWindow::colorChanged, this, &WindowSurface::updateColor);
    connect(window, &QWindow::widthChanged, this, &WindowSurface::updateBlur);
    connect(window, &QWindow::heightChanged, this, &WindowSurface::updateBlur);
    connect(window, &QWindow::visibleChanged, this, &WindowSurface::updateWaiting);
    connect(window, &QWindow::visibleChanged, this, &WindowSurface::update);
    connect(window, &QWindow::activeChanged, this, &WindowSurface::activeChanged);
    connect(this, &WindowSurface::activeChanged, this, &WindowSurface::update);
    connect(StyleManager::self(), &StyleManager::changed, this, &WindowSurface::update);

    // a QQuickWidget can be created before it is in a window
    connect(window, &QQuickWindow::sceneGraphInitialized, this, &WindowSurface::updateRenderWindow);
    window->installEventFilter(this);
    updateWaiting();
    updateRenderWindow();
    updateTextShift();
    update();
}

WindowSurface::~WindowSurface()
{
    s_surfaces.remove(m_window);
}

//* the plugin depends on QtWidgets, it is only loaded if there can be a QQuickWidget
static QuickWidgetInterface *quickWidgetInterface()
{
    static const auto result = []() -> QuickWidgetInterface * {
        if (!qApp->inherits("QApplication")) {
            return nullptr;
        }
        QPluginLoader loader(QStringLiteral("darkly/darklyquickwidgets"));
        return qobject_cast<QuickWidgetInterface *>(loader.instance());
    }();
    return result;
}

bool WindowSurface::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::Expose && object == m_window) {
        updateWaiting();
    }
    return QObject::eventFilter(object, event);
}

void WindowSurface::updateWaiting()
{
    const bool isWaiting = m_window->isVisible() && !m_window->isExposed();
    if (m_waiting != isWaiting) {
        m_waiting = isWaiting;
        Q_EMIT waitingChanged();
    }
}

void WindowSurface::updateRenderWindow()
{
    QWindow *window = QQuickRenderControl::renderWindowFor(m_window);
    if (m_renderWindow == window) {
        return;
    }
    if (m_renderWindow) {
        disconnect(m_renderWindow, nullptr, this, nullptr);
    }
    m_renderWindow = window;
    if (m_renderWindow) {
        connect(m_renderWindow, &QWindow::activeChanged, this, &WindowSurface::activeChanged);
        if (QuickWidgetInterface *plugin = quickWidgetInterface(); plugin && !m_synchronized) {
            m_synchronized = plugin->synchronizeAnimations(m_window);
        }
    }
    Q_EMIT activeChanged();
}

void WindowSurface::updateWidget()
{
    if (m_replacesWidget || !m_renderWindow || m_color.alpha() > 0 || !supportsCutouts()) {
        return;
    }
    // nothing is different if the background is opaque
    if (!StyleManager::self()->hasTranslucentWindows() || m_renderWindow->format().alphaBufferSize() <= 0) {
        return;
    }
    if (QuickWidgetInterface *plugin = quickWidgetInterface(); plugin && plugin->removeBackground(m_window)) {
        m_replacesWidget = true;
        // see PlasmaDesktopTheme::isConfigModule, it reacts to this signal
        m_window->setProperty("_darkly_hasBackground", true);
        Q_EMIT m_window->colorChanged(m_window->color());
    }
}

void WindowSurface::updateTextShift()
{
    const qreal scale = m_window->effectiveDevicePixelRatio();
    if (scale == std::floor(scale) || !supportsCutouts()) {
        if (m_textShift) {
            // This is called while Qt tells all items about the new device pixel ratio. It uses a copy of the list of children for this, and
            // would still access the item after it has been deleted, see updatePixelRatioHelper in qquickwindow.cpp
            m_textShift->deleteLater();
            m_textShift = nullptr;
        }
    } else if (!m_textShift) {
        m_textShift = new TextShift(m_window->contentItem());
    }
}

bool WindowSurface::isActive() const
{
    // the window of a QQuickWidget is never active, but it is not exposed either
    const QWindow *window = m_renderWindow ? m_renderWindow.data() : m_window;
    return window->isActive() || !window->isExposed();
}

bool WindowSurface::supportsTranslucency() const
{
    // The format is only known after the window has been created. A QQuickWidget always has an alpha channel, but the window around of it
    // does not if the color scheme has been opaque at the time
    const QWindow *window = m_renderWindow ? m_renderWindow.data() : m_window;
    return !window->handle() || window->format().alphaBufferSize() > 0;
}

bool WindowSurface::supportsCutouts() const
{
    return m_window->rendererInterface()->graphicsApi() != QSGRendererInterface::Software;
}

bool WindowSurface::needsBackground() const
{
    return m_colorReplaced || (m_color.alpha() < 255 && !supportsTranslucency());
}

bool WindowSurface::isConfigModule() const
{
    if (m_replacesWidget || m_color.alpha() > 0) {
        return false;
    }
    const QList<QQuickItem *> items = m_window->contentItem()->childItems();
    return std::any_of(items.cbegin(), items.cend(), [](const QQuickItem *item) {
        return item->metaObject()->indexOfProperty("kcm") >= 0;
    });
}

QPalette::ColorGroup WindowSurface::colorGroup() const
{
    return isActive() ? QPalette::Active : QPalette::Inactive;
}

QColor WindowSurface::color() const
{
    // The side bar of System Settings is in a QQuickWidget as well, with contents that paint the background
    if (m_customBackground || (m_color.alpha() == 0 && QQuickRenderControl::renderWindowFor(m_window))) {
        return StyleManager::windowColor(StyleManager::self()->backgroundColor(StyleManager::Theme::Window, colorGroup()));
    }
    return m_color;
}

QColor WindowSurface::visibleColor(const bool isPage) const
{
    QColor color(this->color());
    if (color.alpha() == 0) {
        return QColor();
    }
    if (isConfigModule()) {
        return Qt::transparent;
    }

    if (m_ownBackground && !m_replacesWidget) {
        // applications use the color of the theme, which does not know whether the window is active
        const auto manager = StyleManager::self();
        color = StyleManager::windowColor(manager->backgroundColor(manager->backgroundSet(m_color), colorGroup()));
    }
    if (!supportsTranslucency()) {
        color.setAlpha(255);
    } else if (const auto opacity = isPage && hasThemeColor() ? this->opacity(StyleManager::View) : std::nullopt) {
        color.setAlphaF(*opacity);
    }
    return color;
}

QColor WindowSurface::colorBelow(const QColor &color) const
{
    const auto manager = StyleManager::self();
    const QColor visible(visibleColor());
    const QColor windowColor(manager->backgroundColor(StyleManager::Theme::Window, QPalette::Active));
    if (visible.alpha() == 0 || visible.alpha() == 255 || qAbs(color.alpha() - windowColor.alpha()) >= 10) {
        return visible;
    }
    // views are always on top of the window, no matter how translucent they are
    if (color.rgba() != windowColor.rgba() && color.rgba() == manager->backgroundColor(StyleManager::Theme::View, QPalette::Active).rgba()) {
        return visible;
    }
    return missingColor(color, visible.alphaF());
}

QColor WindowSurface::pageColor(const QQuickItem *item, const QColor &color) const
{
    QColor result(color);
    if (const auto opacity = this->opacity(areaBelow(item))) {
        result.setAlphaF(*opacity);
        return result;
    }

    const QColor below(colorBelow(color));
    const float alpha(color.alphaF() + below.alphaF() * (1 - color.alphaF()));
    if (!below.isValid() || qFuzzyIsNull(alpha)) {
        return result;
    }
    const auto mix = [&](const float top, const float bottom) {
        return qBound(0.0f, (top * color.alphaF() + bottom * below.alphaF() * (1 - color.alphaF())) / alpha, 1.0f);
    };
    result.setRgbF(mix(color.redF(), below.redF()), mix(color.greenF(), below.greenF()), mix(color.blueF(), below.blueF()), qMin(alpha, 1.0f));
    return result;
}

void WindowSurface::addBackground(WindowBackground *background)
{
    m_backgrounds.insert(background);
    update();
}

void WindowSurface::removeBackground(WindowBackground *background)
{
    m_backgrounds.remove(background);
    update();
}

bool WindowSurface::hasThemeColor() const
{
    // the window of a QQuickWidget has no color of its own
    return m_color.alpha() == 0 || StyleManager::self()->isWindowColor(m_color);
}

QQuickItem *WindowSurface::customBackground() const
{
    if (m_color.alpha() > 0 || m_renderWindow) {
        return nullptr;
    }
    const auto background = m_window->property("background").value<QQuickItem *>();
    if (!background || !background->isVisible() || !background->inherits("QQuickRectangle")) {
        return nullptr;
    }
    const QColor color(background->property("color").value<QColor>());
    const bool isTranslucent(color.alpha() > 0 && color.alpha() < 255);
    return isTranslucent && StyleManager::self()->backgroundSet(color) != StyleManager::Theme::ColorSetCount ? background : nullptr;
}

std::optional<qreal> WindowSurface::opacity(const StyleManager::Area area) const
{
    if (!supportsTranslucency()) {
        return std::nullopt;
    }
    std::optional<qreal> opacity = StyleManager::self()->opacity(area);
    // see effectiveOpacity in kstyle/darklyopacity.h
    if (opacity && StyleConfigData::opaqueInactiveWindows() && !isActive()) {
        opacity = 1;
    }
    return opacity;
}

StyleManager::Area WindowSurface::areaOf(const QQuickItem *item, const QSizeF &size, const StyleManager::Theme::ColorSet set) const
{
    // popups have an opacity of their own
    QPoint offset;
    const QWindow *renderWindow = QQuickRenderControl::renderWindowFor(m_window, &offset);
    if (isLine(size) || (m_color.alpha() == 0 && !renderWindow && !m_customBackground)) {
        return StyleManager::NoArea;
    }
    for (const QQuickItem *parent = item; parent; parent = parent->parentItem()) {
        if (!parent->inherits("QQuickPopupItem")) {
            continue;
        }
        // the panels of Kirigami are popups as well, but they are next to the contents if they are not modal
        const QObject *popup = parent->parent();
        if (!popup || !popup->inherits("QQuickDrawer") || popup->property("modal").toBool()) {
            return StyleManager::NoArea;
        }
        if (set == StyleManager::Theme::Header) {
            return StyleManager::ToolBar;
        }
        const int edge = popup->property("edge").toInt();
        const bool isBackground = size.width() > 0.9 * parent->width();
        return isBackground && (edge == Qt::LeftEdge || edge == Qt::RightEdge) ? StyleManager::SideBar : StyleManager::NoArea;
    }
    if (set == StyleManager::Theme::Header) {
        return StyleManager::ToolBar;
    }

    // Everything that is almost as high as the window belongs to its layout. It is a panel if it is narrow and at one of the sides
    const auto isAtSideOf = [](const QRectF &rect, const QRectF &surrounding) {
        constexpr int tolerance = 2;
        return rect.left() <= surrounding.left() + tolerance || rect.right() >= surrounding.right() - tolerance;
    };
    const QRectF window(QPointF(), renderWindow ? renderWindow->size() : m_window->size());
    const auto isPanel = [&](const QRectF &rect) {
        return isAtSideOf(rect, window) && rect.width() < 0.45 * window.width();
    };
    const QRectF rect = item->mapRectToScene(QRectF(QPointF(), size)).translated(offset);
    const bool isPage = item->parentItem() && item->parentItem()->inherits("QQuickPage");
    bool isSideBar = isPanel(rect);
    if (!isSideBar) {
        // there can be two of them next to each other in a page
        const QQuickItem *page = item->parentItem();
        while (page && !page->inherits("QQuickPage")) {
            page = page->parentItem();
        }
        const QRectF pageRect = page ? page->mapRectToScene(QRectF(QPointF(), page->size())).translated(offset) : QRectF();
        isSideBar = page && isPanel(pageRect) && isAtSideOf(rect, pageRect);
    }
    if (rect.height() < window.height() / 2 || (!isSideBar && !isPage && !isAtSideOf(rect, window))) {
        return StyleManager::NoArea;
    }

    // there can also be a page inside of a card
    const QQuickItem *background = backgroundBelow(item);
    if (background && !qobject_cast<const BackgroundPanel *>(background) && rectangleColor(background).alpha() == 0) {
        return StyleManager::NoArea;
    }
    return isSideBar ? StyleManager::SideBar : StyleManager::View;
}

StyleManager::Area WindowSurface::areaBelow(const QQuickItem *item, const std::optional<ColorSet> set) const
{
    if (!StyleManager::self()->hasTranslucentPanels()) {
        return StyleManager::NoArea;
    }

    while (const QQuickItem *background = backgroundBelow(item)) {
        const auto panel = qobject_cast<const BackgroundPanel *>(background);
        const QColor color(rectangleColor(background));
        const ColorSet backgroundSet = colorSetOf(background);
        if (panel ? !panel->hasSchemeColor() : color.alpha() == 0 || !StyleManager::self()->isBackgroundColor(color, backgroundSet)) {
            break;
        }
        if (set && *set != backgroundSet) {
            break;
        }
        const StyleManager::Area area = panel ? panel->area() : areaOf(background, background->size(), backgroundSet);
        if (area != StyleManager::NoArea) {
            return area;
        }
        // it has the one that is below of it
        if (!set) {
            return areaBelow(background, backgroundSet);
        }
        item = background;
    }
    return StyleManager::NoArea;
}

void WindowSurface::setTranslucent(QQuickItem *item, const QQuickItem *source, const qreal opacity)
{
    if (!source || opacity >= 1) {
        if (m_translucentItems.remove(item)) {
            update();
        }
        if (m_translucentItems.isEmpty()) {
            disconnect(m_frameConnection);
        }
        return;
    }

    const auto found = m_translucentItems.find(item);
    if (found == m_translucentItems.end()) {
        m_translucentItems.insert(item, {source, source->mapRectToScene(source->boundingRect()), opacity});
        update();
    } else if (found->opacity != opacity) {
        // there can be others on top of it, see areaBelow
        found->opacity = opacity;
        update();
    }
    if (!m_frameConnection) {
        m_frameConnection = connect(m_window, &QQuickWindow::afterAnimating, this, &WindowSurface::updateTranslucentItems);
    }
}

void WindowSurface::updateTranslucentItems()
{
    // panels and pages can move without any other change
    QList<QQuickItem *> movedItems;
    for (auto it = m_translucentItems.begin(); it != m_translucentItems.end(); ++it) {
        const QRectF rect = it->source->mapRectToScene(it->source->boundingRect());
        if (it->rect != rect) {
            it->rect = rect;
            movedItems.append(it.key());
        }
    }
    if (movedItems.isEmpty()) {
        return;
    }
    for (QQuickItem *item : std::as_const(movedItems)) {
        item->polish();
    }
    if (supportsCutouts()) {
        updateBlur();
    } else {
        update();
    }
}

QList<QRectF> WindowSurface::holes() const
{
    QList<QRectF> holes;
    if (m_colorReplaced && !supportsCutouts()) {
        for (const TranslucentItem &item : m_translucentItems) {
            holes.append(item.rect);
        }
    }
    return holes;
}

void WindowSurface::updateColor()
{
    if (!m_updating) {
        m_color = m_window->color();
        update();
    }
}

void WindowSurface::update()
{
    if (m_updating) {
        return;
    }
    const QScopedValueRollback updating(m_updating, true);
    m_customBackground = customBackground();
    updateWidget();
    updateBackground();

    // This is only possible before the window is created, but some applications do not have a background until then
    if (!m_window->handle() && m_color.alpha() > 0 && StyleManager::self()->hasTranslucentWindows()) {
        QSurfaceFormat format = m_window->requestedFormat();
        if (format.alphaBufferSize() <= 0) {
            format.setAlphaBufferSize(8);
            m_window->setFormat(format);
        }
    }

    // The window has no hole in its color, so that this has to be done by an item. It is also needed for translucent colors, because
    // Qt Quick does not multiply them with their alpha channel, and the window would be too bright
    m_colorReplaced = !m_backgrounds.isEmpty() && supportsTranslucency() && (m_color.alpha() < 255 || StyleManager::self()->hasTranslucentWindows());
    const QColor color = m_colorReplaced ? QColor(Qt::transparent) : m_color;
    if (m_window->color() != color) {
        m_window->setColor(color);
    }

    // The widget style also requests the blur effect for translucent windows if it is used by the application, and it does not know
    // about bars. This happens as soon as the color changes, override it
    m_blurRegion.reset();
    updateBlur();
    Q_EMIT changed();
}

void WindowSurface::updateBackground()
{
    // Applications can have windows that are not an ApplicationWindow, for example for a dialog
    const bool isMissing = m_backgrounds.isEmpty() || (m_ownBackground && m_backgrounds.size() == 1);
    const bool isTranslucent = m_color.alpha() < 255 || StyleManager::self()->hasTranslucentWindows();
    const bool isNeeded = m_replacesWidget || (m_window->isVisible() && m_color.alpha() > 0 && isTranslucent && hasThemeColor());
    if (!isMissing || !isNeeded) {
        delete m_ownBackground;
        return;
    }

    if (!m_ownBackground) {
        QQuickItem *contentItem = m_window->contentItem();
        m_ownBackground = new WindowBackground;
        m_ownBackground->setParent(contentItem);
        m_ownBackground->setZ(-1e6);
        m_ownBackground->setSize(contentItem->size());
        connect(contentItem, &QQuickItem::widthChanged, m_ownBackground, [this]() {
            m_ownBackground->setWidth(m_window->contentItem()->width());
        });
        connect(contentItem, &QQuickItem::heightChanged, m_ownBackground, [this]() {
            m_ownBackground->setHeight(m_window->contentItem()->height());
        });
        m_ownBackground->setParentItem(contentItem);
    }
}

QRegion WindowSurface::blurRegion() const
{
    // see BlurHelper::blurRegion in kstyle/darklyblurhelper.cpp
    QRegion region;
    const QColor color = visibleColor();
    const QRect rect(QPoint(0, 0), m_window->size());
    if (color.alpha() < 255 && (m_color.alpha() > 0 || m_replacesWidget)) {
        return rect;
    }
    if (m_customBackground) {
        const QRectF background = m_customBackground->mapRectToScene(m_customBackground->boundingRect());
        return roundedRegion(background.toAlignedRect(), m_customBackground->property("radius").toInt());
    }
    for (const TranslucentItem &item : m_translucentItems) {
        region += item.rect.toAlignedRect() & rect;
    }
    return region;
}

void WindowSurface::updateBlur()
{
    requestBlur();

    // Some applications have an option for a translucent window. If it is not used, they disable the effect themselves, also each time the
    // size of the window changes
    m_blurTimer.start(0, this);
}

void WindowSurface::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_blurTimer.timerId()) {
        QObject::timerEvent(event);
        return;
    }
    m_blurTimer.stop();
    if (m_customBackground != customBackground()) {
        // it has the new color now
        update();
        return;
    }
    m_blurRegion.reset();
    requestBlur();
}

void WindowSurface::requestBlur()
{
    QRegion region;
    QWindow *window = m_window;
    if (m_renderWindow) {
        // The widget style already takes care of windows that are translucent as a whole. It does not know which parts of the others are,
        // and there can be more than one QQuickWidget
        const QColor color(StyleManager::self()->backgroundColor(StyleManager::Theme::Window, QPalette::Active));
        if (!StyleManager::self()->hasTranslucentPanels() || color.alpha() < 255) {
            return;
        }
        window = m_renderWindow;
        for (const WindowSurface *surface : std::as_const(s_surfaces)) {
            QPoint offset;
            if (surface->m_renderWindow == m_renderWindow && QQuickRenderControl::renderWindowFor(surface->m_window, &offset)) {
                region += surface->blurRegion().translated(offset);
            }
        }
    } else if (m_window->isVisible() && (!m_backgrounds.isEmpty() || m_customBackground) && supportsTranslucency()) {
        region = blurRegion();
    }

    if (m_blurRegion != region) {
        const bool wasBlurred = m_blurred;
        m_blurRegion = region;
        m_blurred = !region.isEmpty();
        if (m_blurred || wasBlurred) {
            KWindowEffects::enableBlurBehind(window, m_blurred, region);
        }
    }
}

//______________________________________________________________
WindowBackground::WindowBackground(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

WindowBackground::~WindowBackground()
{
    if (m_surface) {
        m_surface->removeBackground(this);
    }
}

void WindowBackground::itemChange(const ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);

    if (change == ItemSceneChange && m_surface != WindowSurface::of(value.window)) {
        if (m_surface) {
            disconnect(m_surface, nullptr, this, nullptr);
            m_surface->removeBackground(this);
        }
        m_surface = WindowSurface::of(value.window);
        if (m_surface) {
            connect(m_surface, &WindowSurface::changed, this, &QQuickItem::update);
            m_surface->addBackground(this);
        }
    }
}

void WindowBackground::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    update();
}

QSGNode *WindowBackground::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    if (!m_surface || !m_surface->needsBackground()) {
        delete oldNode;
        return nullptr;
    }

    // use physical pixels, there would be gaps or overlapping edges otherwise
    const qreal scale = window()->effectiveDevicePixelRatio();
    const auto toDevice = [scale](const QRectF &rect) {
        const QPoint topLeft(qRound(rect.left() * scale), qRound(rect.top() * scale));
        const QPoint bottomRight(qRound(rect.right() * scale), qRound(rect.bottom() * scale));
        return QRect(topLeft, bottomRight - QPoint(1, 1));
    };

    QRegion region(toDevice(mapRectToScene(boundingRect())));
    const QList<QRectF> holes = m_surface->holes();
    for (const QRectF &hole : holes) {
        region -= toDevice(hole);
    }

    const QColor color = m_surface->visibleColor();
    const QPointF offset = mapToScene(QPointF());
    const auto toItem = [scale, offset](const QRect &rect) {
        return QRectF(QPointF(rect.topLeft()) / scale - offset, QSizeF(rect.size()) / scale);
    };

    // exactly the same color as everything else that replaces it
    if (m_surface->supportsCutouts()) {
        auto node = static_cast<CutoutNode *>(oldNode);
        if (!node) {
            node = new CutoutNode(window());
        }
        QList<QRectF> rects;
        for (const QRect &rect : region) {
            rects.append(toItem(rect));
        }
        node->setColor(color);
        node->setRects(rects);
        return node;
    }

    // the number of rectangles does not change often
    if (!oldNode || oldNode->childCount() != region.rectCount()) {
        delete oldNode;
        oldNode = new QSGNode;
        for (int i = 0; i < region.rectCount(); ++i) {
            oldNode->appendChildNode(window()->createRectangleNode());
        }
    }

    int index = 0;
    for (const QRect &rect : region) {
        auto node = static_cast<QSGRectangleNode *>(oldNode->childAtIndex(index++));
        node->setRect(toItem(rect));
        node->setColor(color);
    }
    return oldNode;
}

//______________________________________________________________
class TextShiftNode : public QSGNode
{
public:
    TextShiftNode()
    {
        setFlag(QSGNode::UsePreprocess);
    }

    void preprocess() override
    {
        // the outermost one belongs to the content item, it does nothing otherwise
        QSGTransformNode *transformNode = nullptr;
        for (QSGNode *node = parent(); node; node = node->parent()) {
            if (node->type() == QSGNode::TransformNodeType) {
                transformNode = static_cast<QSGTransformNode *>(node);
            }
        }
        if (transformNode && transformNode->matrix().isIdentity()) {
            constexpr float distance = 1.0f / 512;
            QMatrix4x4 matrix;
            matrix.translate(distance, distance);
            transformNode->setMatrix(matrix);
        }
    }
};

TextShift::TextShift(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

QSGNode *TextShift::updatePaintNode(QSGNode *node, UpdatePaintNodeData *)
{
    return node ? node : new TextShiftNode;
}

//______________________________________________________________
BackgroundPanel::BackgroundPanel(QQuickItem *parent)
    : PaintedItem(parent)
{
}

BackgroundPanel::~BackgroundPanel()
{
    if (m_surface) {
        m_surface->setTranslucent(this, nullptr);
    }
}

void BackgroundPanel::itemChange(const ItemChange change, const ItemChangeData &value)
{
    // this is still the previous window
    if (m_surface && (change == ItemSceneChange || (change == ItemVisibleHasChanged && !value.boolValue))) {
        m_surface->setTranslucent(this, nullptr);
    }
    if (change == ItemSceneChange && m_surface != WindowSurface::of(value.window)) {
        if (m_surface) {
            disconnect(m_surface, nullptr, this, nullptr);
        }
        m_surface = WindowSurface::of(value.window);
        if (m_surface) {
            connect(m_surface, &WindowSurface::changed, this, &QQuickItem::polish);
        }
    }
    PaintedItem::itemChange(change, value);
}

bool BackgroundPanel::isSameAsWindow(const QColor &color) const
{
    if (color.alpha() == 255 || !m_surface) {
        return false;
    }
    // the visible color has another opacity if there is one for pages
    const QColor windowColor(m_surface->visibleColor(false));
    return color.alpha() == 0 || windowColor == color || windowColor == StyleManager::windowColor(color);
}

StyleManager::Area BackgroundPanel::area() const
{
    const bool isPossible = m_surface && StyleManager::self()->hasTranslucentPanels();
    const StyleManager::Area area = isPossible ? m_surface->areaOf(this, size(), colorSet()) : StyleManager::NoArea;
    return m_sideBarOnly && area != StyleManager::SideBar ? StyleManager::NoArea : area;
}

StyleManager::Area BackgroundPanel::areaBelow() const
{
    const bool isPossible = m_surface && !m_sideBarOnly && area() == StyleManager::NoArea && hasSchemeColor();
    return isPossible ? m_surface->areaBelow(this, colorSet()) : StyleManager::NoArea;
}

std::optional<qreal> BackgroundPanel::areaOpacity() const
{
    if (!m_surface) {
        return std::nullopt;
    }
    const StyleManager::Area area = this->area();
    return m_surface->opacity(area != StyleManager::NoArea ? area : areaBelow());
}

bool BackgroundPanel::hasSchemeColor() const
{
    return StyleManager::self()->isBackgroundColor(palette().color(QPalette::Window), colorSet());
}

void BackgroundPanel::updateAnimations()
{
    if (m_surface) {
        m_surface->setTranslucent(this, area() != StyleManager::NoArea ? this : nullptr, areaOpacity().value_or(1));
    }
}

bool BackgroundPanel::hasContents() const
{
    if (m_surface && !m_surface->supportsCutouts() && m_surface->opacity(areaBelow()).value_or(1) < 1) {
        // it would be added to the same color
        return false;
    }
    return areaOpacity() || (!m_sideBarOnly && !isSameAsWindow(palette().color(QPalette::Window)));
}

std::optional<PaintedItem::Cutout> BackgroundPanel::cutout() const
{
    if (areaOpacity().value_or(1) < 1) {
        return Cutout{Qt::transparent};
    }
    // an opaque color hides everything anyway
    const QColor color(m_surface ? m_surface->visibleColor() : QColor());
    if (m_sideBarOnly || !color.isValid() || palette().color(QPalette::Window).alpha() == 255) {
        return std::nullopt;
    }
    return Cutout{color};
}

std::optional<QMargins> BackgroundPanel::stretchMargins() const
{
    return QMargins();
}

void BackgroundPanel::paint(QPainter *painter, const QRect &rect)
{
    QColor color(palette().color(QPalette::Window));
    if (const auto opacity = areaOpacity()) {
        color.setAlphaF(*opacity);
    }
    painter->fillRect(rect, color);
}

//______________________________________________________________
RectangleCutout::RectangleCutout(QQuickItem *parent)
    : PaintedItem(parent)
{
    // Below of the rectangle and of its shadow. Qt puts the rectangle below of all children if the lowest of them is not visible
    setZ(-1e6);
}

RectangleCutout::~RectangleCutout()
{
    if (m_surface) {
        m_surface->setTranslucent(this, nullptr);
    }
}

void RectangleCutout::updateAnimations()
{
    const auto manager = StyleManager::self();
    std::optional<qreal> opacity;
    bool isArea = false;
    bool isTranslucent = true;
    if (m_rectangle && m_surface && m_surface->supportsCutouts() && manager->hasTranslucentPanels()) {
        const ColorSet set = colorSetOf(m_rectangle);
        StyleManager::Area area = m_surface->areaOf(m_rectangle, m_rectangle->size(), set);
        isArea = area != StyleManager::NoArea;
        if (!isArea && !isLine(m_rectangle->size()) && manager->isBackgroundColor(rectangleColor(m_rectangle), set)) {
            area = m_surface->areaBelow(m_rectangle, set);
        }
        opacity = m_surface->opacity(area);
        isTranslucent = manager->backgroundOpacity(set) <= opacity.value_or(1);
    }
    if (m_surface) {
        m_surface->setTranslucent(this, isArea ? m_rectangle.data() : nullptr, opacity.value_or(1));
    }
    m_areaOpacity = opacity.value_or(-1);

    // The cutout is able to make it more opaque, but not more translucent. This has to be done by PlasmaDesktopTheme. It has also an effect
    // on other colors, for example borders are often a mixture of the background and the text
    const qreal colorOpacity = isTranslucent ? -1 : m_areaOpacity;
    if (m_colorOpacity != colorOpacity) {
        m_colorOpacity = colorOpacity;
        Q_EMIT colorOpacityChanged();
    }
}

void RectangleCutout::itemChange(const ItemChange change, const ItemChangeData &value)
{
    if (m_surface && (change == ItemSceneChange || (change == ItemVisibleHasChanged && !value.boolValue))) {
        m_surface->setTranslucent(this, nullptr);
    }
    if (change == ItemSceneChange && m_surface != WindowSurface::of(value.window)) {
        if (m_surface) {
            disconnect(m_surface, nullptr, this, nullptr);
        }
        m_surface = WindowSurface::of(value.window);
        if (m_surface) {
            connect(m_surface, &WindowSurface::changed, this, &QQuickItem::polish);
        }

    } else if (change == ItemParentHasChanged) {
        if (m_rectangle) {
            disconnect(m_rectangle, nullptr, this, nullptr);
        }
        m_rectangle = value.item;
        if (m_rectangle) {
            connect(m_rectangle, &QQuickItem::widthChanged, this, &QQuickItem::polish);
            connect(m_rectangle, &QQuickItem::heightChanged, this, &QQuickItem::polish);
            connect(m_rectangle, &QQuickItem::opacityChanged, this, &QQuickItem::polish);

            // there is no public class for them
            const QMetaMethod slot = staticMetaObject.method(staticMetaObject.indexOfSlot("updateCutout()"));
            const QMetaObject *metaObject = m_rectangle->metaObject();
            for (const char *name : {"color", "radius", "topLeftRadius", "topRightRadius", "bottomLeftRadius", "bottomRightRadius"}) {
                const int index = metaObject->indexOfProperty(name);
                if (index >= 0 && metaObject->property(index).hasNotifySignal()) {
                    connect(m_rectangle, metaObject->property(index).notifySignal(), this, slot);
                }
            }
        }
        polish();
    }
    PaintedItem::itemChange(change, value);
}

void RectangleCutout::updateCutout()
{
    polish();
}

QSizeF RectangleCutout::contentsSize() const
{
    return m_rectangle ? m_rectangle->size() : QSizeF();
}

std::optional<PaintedItem::Cutout> RectangleCutout::cutout() const
{
    if (!m_rectangle || !m_surface) {
        return std::nullopt;
    }
    const QColor color(m_rectangle->property("color").value<QColor>());
    const float opacity = float(m_rectangle->opacity());
    Cutout cutout;
    if (color.alpha() < 255) {
        cutout.color = m_areaOpacity >= 0 ? missingColor(color, m_areaOpacity) : m_surface->colorBelow(color);
    } else if (opacity < 1) {
        // it must not be more translucent than the window
        cutout.color = m_surface->visibleColor();
        if (cutout.color.isValid()) {
            cutout.color.setAlphaF(missingOpacity(opacity, cutout.color.alphaF()));
        }
    }
    if (!cutout.color.isValid()) {
        return std::nullopt;
    }

    const qreal radius = m_rectangle->property("radius").toReal();
    const auto corner = [this, radius](const char *name) {
        QVariant value = m_rectangle->property(name);
        if (!value.isValid()) {
            // Kirigami.ShadowedRectangle
            value = QQmlProperty::read(m_rectangle, QLatin1String("corners.") + QLatin1String(name));
        }
        return value.isValid() && value.toReal() >= 0 ? value.toReal() : radius;
    };
    cutout.radii = {corner("topLeftRadius"), corner("topRightRadius"), corner("bottomRightRadius"), corner("bottomLeftRadius")};
    return cutout;
}

//______________________________________________________________
BarPanel::BarPanel(QQuickItem *parent)
    : BackgroundPanel(parent)
{
}

StyleManager::Area BarPanel::area() const
{
    // the others are a part of the page that they are in
    switch (m_type) {
    case MenuBar:
        return StyleManager::MenuBar;
    case ToolBar:
        return hasWindowColors() ? StyleManager::ToolBar : StyleManager::NoArea;
    case TabBar:
        return hasWindowColors() || StyleManager::self()->opacity(StyleManager::TabBar) ? StyleManager::TabBar : StyleManager::NoArea;
    }
    return StyleManager::NoArea;
}

bool BarPanel::hasWindowColors() const
{
    const ColorSet set = colorSet();
    return set == StyleManager::Theme::Header || set == StyleManager::Theme::Window;
}

bool BarPanel::isHeaderVisible() const
{
    // the background and the line are painted by the window in QtWidgets, see Style::drawWidgetPrimitive
    return !hasWindowColors() || !StyleManager::self()->hasTranslucentWindows() || (m_surface && !m_surface->supportsTranslucency());
}

QColor BarPanel::backgroundColor() const
{
    // see Helper::transparentBarBgColor. It is painted by the window in QtWidgets, which is still enabled if the bar is not
    const auto manager = StyleManager::self();
    const QPalette::ColorGroup group = isWindowActive() ? QPalette::Active : QPalette::Inactive;
    const QColor schemeColor = manager->backgroundColor(colorSet(), group);
    const QColor color = isEnabled() ? palette().color(QPalette::Window) : schemeColor;
    return areaOpacity() && color == schemeColor ? manager->barColor(colorSet(), group) : color;
}

std::optional<PaintedItem::Cutout> BarPanel::cutout() const
{
    if (areaOpacity().value_or(1) < 1) {
        return Cutout{Qt::transparent};
    }
    if (!m_surface || areaOpacity()) {
        return std::nullopt;
    }
    const QColor background(backgroundColor());
    const QColor color(hasWindowColors() ? m_surface->visibleColor(false) : m_surface->colorBelow(background));
    if (!color.isValid() || (isHeaderVisible() && background.alpha() == 255)) {
        return std::nullopt;
    }
    return Cutout{color};
}

bool BarPanel::hasContents() const
{
    return isHeaderVisible() || areaOpacity() || m_type == ToolBar;
}

std::optional<QMargins> BarPanel::stretchMargins() const
{
    // there are different lines and shadows at the top and the bottom
    return std::nullopt;
}

void BarPanel::paint(QPainter *painter, const QRect &rect)
{
    const StylePalette palette(this->palette());

    // the color is the only thing that is visible, there is a hole in the window
    QColor background(backgroundColor());
    if (const auto opacity = areaOpacity()) {
        background.setAlphaF(*opacity);
        painter->fillRect(rect, background);
    } else if (isHeaderVisible() && !isSameAsWindow(background)) {
        painter->fillRect(rect, background);
    }

    painter->setRenderHint(QPainter::Antialiasing, false);
    if (m_separator && isHeaderVisible()) {
        painter->setBrush(Qt::NoBrush);
        // it does not depend on the state of the window
        painter->setPen(helper().separatorColor(this->palette(QPalette::Active)));
        if (m_atBottom)
            painter->drawLine(rect.topLeft(), rect.topRight());
        else
            painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    }

    // see Style::drawToolBarBackgroundControl
    if (m_type != ToolBar) {
        return;
    }

    if (StyleConfigData::toolBarDrawSeparator()) {
        painter->setBrush(Qt::NoBrush);
        painter->setPen(QColor(0, 0, 0, 40));
        painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    }

    // stop here if the window is more transparent
    const int windowAlpha(StyleManager::self()->palette(colorGroup()).color(QPalette::Window).alpha());
    if (windowAlpha < StyleConfigData::toolBarOpacity() / 100.0 * 255)
        return;

    if (StyleConfigData::widgetDrawShadow() && StyleConfigData::widgetToolBarShadow() && !m_atBottom) {
        if (helper().isDarkTheme(palette)) {
            const QRect shadowRect(rect.bottomLeft() + QPoint(-1, 1), QSize(rect.width(), 50));
            helper().renderBoxShadow(painter, shadowRect, 0, 0, 3, 2);
        } else {
            constexpr int shadowSize = 4;
            const QRect shadowRect(rect.bottomLeft() - QPoint(shadowSize, -1), QSize(rect.width() + shadowSize * 2, shadowSize));
            helper().renderBoxShadow(painter, shadowRect, 0, 0, shadowSize, 2);
        }
    }
}

}

#include "moc_windowitems.cpp"
