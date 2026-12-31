/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "menuitems.h"

#include "darklygeometry.h"
#include "popupalignment.h"
#include "windowitems.h"

#include <KWindowEffects>
#include <KWindowShadow>
#include <KWindowSystem>

#include <QPainter>
#include <QQuickWindow>

namespace Darkly
{

//______________________________________________________________
PopupPanel::PopupPanel(QQuickItem *parent)
    : PaintedItem(parent)
{
    connect(StyleManager::self(), &StyleManager::changed, this, [this]() {
        m_shadow.reset();
        updateEffects();
    });
}

PopupPanel::~PopupPanel() = default;

void PopupPanel::itemChange(const ItemChange change, const ItemChangeData &value)
{
    // there are no public classes for the item and the window of a popup
    if (change == ItemParentHasChanged) {
        const bool isPopup = value.item && value.item->inherits("QQuickPopupItem");
        m_alignment.reset(isPopup ? new PopupAlignment(value.item) : nullptr);
    } else if (change == ItemDevicePixelRatioHasChanged && m_alignment) {
        m_alignment->updateOffset();
    }

    PaintedItem::itemChange(change, value);
    if (change != ItemSceneChange && change != ItemVisibleHasChanged) {
        return;
    }

    if (m_surface != WindowSurface::of(this->window())) {
        if (m_surface) {
            disconnect(m_surface, nullptr, this, nullptr);
        }
        m_surface = WindowSurface::of(this->window());
        if (m_surface) {
            connect(m_surface, &WindowSurface::changed, this, &QQuickItem::polish);
        }
    }

    QWindow *window = this->window() && this->window()->inherits("QQuickPopupWindow") ? this->window() : nullptr;
    if (m_popupWindow != window) {
        m_shadow.reset();
        m_blurred = false;
        m_popupWindow = window;
        Q_EMIT inWindowChanged();
        polish();
    }
    updateEffects();
}

void PopupPanel::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    PaintedItem::geometryChange(newGeometry, oldGeometry);
    updateEffects();
}

QColor PopupPanel::backgroundColor(const StylePalette &palette) const
{
    QColor color;
    switch (m_type) {
    case ToolTip:
        color = palette.color(QPalette::ToolTipBase);
        break;

    case ComboBox:
        // see Style::eventFilterComboBoxContainer
        color = helper().frameBackgroundColor(palette);
        break;

    case Dialog:
        // same as a window
        color = StyleManager::windowColor(palette.color(QPalette::Window));
        break;

    case Menu:
        // see Style::drawPanelMenuPrimitive
        color = palette.color(QPalette::Base);
        color.setAlphaF(qBound(0, StyleConfigData::menuOpacity(), 100) / 100.0);
        break;
    }

    // whatever is behind of the popup in the same window can not be blurred, and would make it unreadable
    if (!isInWindow() && !isCutOut())
        color.setAlpha(255);
    return color;
}

bool PopupPanel::isCutOut() const
{
    if (isInWindow() || !m_surface || !m_surface->supportsCutouts()) {
        return false;
    }
    const QColor color(m_surface->visibleColor());
    return color.isValid() && color.alpha() < 255;
}

std::optional<PaintedItem::Cutout> PopupPanel::cutout() const
{
    // an opaque color hides everything anyway
    if (!isCutOut() || backgroundColor(palette()).alpha() == 255) {
        return std::nullopt;
    }
    // Lists and tooltips have the window below of them. A dialog looks like a window of its own
    const qreal radius(helper().frameRadius(PenWidth::NoPen));
    return Cutout{m_type == Dialog ? QColor(Qt::transparent) : m_surface->visibleColor(), {radius, radius, radius, radius}};
}

void PopupPanel::updateEffects()
{
    if (!m_popupWindow || !isVisible() || width() < 1 || height() < 1) {
        return;
    }

    // there is no blur effect for tooltips, see Style::polish
    const bool blurred = m_type != ToolTip && backgroundColor(palette()).alpha() < 255;
    if (blurred || m_blurred) {
        const QRect rect(mapToScene(QPointF()).toPoint(), QSize(qRound(width()), qRound(height())));
        KWindowEffects::enableBlurBehind(m_popupWindow, blurred, blurred ? roundedRegion(rect, StyleConfigData::cornerRadius() + 1) : QRegion());
        m_blurred = blurred;
    }

    if (m_shadow) {
        return;
    }

    // see ShadowHelper::installShadows. Compositors on Wayland scale the shadow
    const qreal scale = KWindowSystem::isPlatformWayland() ? 1 : m_popupWindow->devicePixelRatio();
    const PopupShadow &shadow = StyleManager::self()->popupShadow(scale);
    if (shadow.isNull()) {
        return;
    }

    const auto createTile = [&shadow](const int x, const int y, const int width, const int height) {
        auto tile = KWindowShadowTile::Ptr::create();
        tile->setImage(shadow.image.copy(x, y, width, height));
        return tile;
    };

    // The width of the edges does not matter, since they are stretched. This is the one that Darkly uses
    constexpr int length = 32;
    const auto createEdge = [&shadow](const QRect &source, const bool horizontal) {
        QImage image(horizontal ? length : source.width(), horizontal ? source.height() : length, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.drawImage(image.rect(), shadow.image, source);
        painter.end();
        auto tile = KWindowShadowTile::Ptr::create();
        tile->setImage(image);
        return tile;
    };

    const QPoint center(shadow.center);
    const int right(shadow.image.width() - center.x() - 1);
    const int bottom(shadow.image.height() - center.y() - 1);

    m_shadow = std::make_unique<KWindowShadow>();
    m_shadow->setTopLeftTile(createTile(0, 0, center.x(), center.y()));
    m_shadow->setTopTile(createEdge(QRect(center.x(), 0, 1, center.y()), true));
    m_shadow->setTopRightTile(createTile(center.x() + 1, 0, right, center.y()));
    m_shadow->setRightTile(createEdge(QRect(center.x() + 1, center.y(), right, 1), false));
    m_shadow->setBottomRightTile(createTile(center.x() + 1, center.y() + 1, right, bottom));
    m_shadow->setBottomTile(createEdge(QRect(center.x(), center.y() + 1, 1, bottom), true));
    m_shadow->setBottomLeftTile(createTile(0, center.y() + 1, center.x(), bottom));
    m_shadow->setLeftTile(createEdge(QRect(0, center.y(), center.x(), 1), false));
    m_shadow->setPadding(shadow.margins);
    m_shadow->setWindow(m_popupWindow);
    m_shadow->create();
}

std::optional<QMargins> PopupPanel::stretchMargins() const
{
    const int margin(StyleConfigData::cornerRadius() + 1);
    return QMargins(margin, margin, margin, margin);
}

void PopupPanel::paint(QPainter *painter, const QRect &rect)
{
    const StylePalette palette(this->palette());

    QColor outline;
    if (m_type == ComboBox)
        outline = helper().frameOutlineColor(palette);
    else if (m_type != ToolTip && helper().isDarkTheme(palette))
        outline = helper().textTintColor(palette, 30);

    painter->setCompositionMode(QPainter::CompositionMode_Source);
    helper().renderMenuFrame(painter, rect, backgroundColor(palette), outline, true);
}

//______________________________________________________________
PopupShadowItem::PopupShadowItem(QQuickItem *parent)
    : PaintedItem(parent)
{
    connect(StyleManager::self(), &StyleManager::changed, this, &PopupShadowItem::marginsChanged);
}

int PopupShadowItem::leftMargin() const
{
    return StyleManager::self()->popupShadow(1).margins.left();
}

int PopupShadowItem::topMargin() const
{
    return StyleManager::self()->popupShadow(1).margins.top();
}

int PopupShadowItem::rightMargin() const
{
    return StyleManager::self()->popupShadow(1).margins.right();
}

int PopupShadowItem::bottomMargin() const
{
    return StyleManager::self()->popupShadow(1).margins.bottom();
}

bool PopupShadowItem::hasContents() const
{
    return !StyleManager::self()->popupShadow(1).isNull();
}

std::optional<QMargins> PopupShadowItem::stretchMargins() const
{
    const PopupShadow &shadow = StyleManager::self()->popupShadow(1);
    return QMargins(shadow.center.x(), shadow.center.y(), shadow.image.width() - shadow.center.x(), shadow.image.height() - shadow.center.y());
}

void PopupShadowItem::paint(QPainter *painter, const QRect &rect)
{
    // compositors on Wayland scale the shadow of windows as well
    painter->drawImage(rect, StyleManager::self()->popupShadow(1).composed(rect.size()));
}

//______________________________________________________________
bool MenuItemPanel::hasContents() const
{
    return isEnabled() && (m_on || m_sunken);
}

QPalette::ColorRole MenuItemPanel::textRole() const
{
    return hasContents() && (m_inComboBox || StyleConfigData::menuItemDrawStrongFocus()) ? QPalette::HighlightedText : QPalette::Text;
}

QIcon::Mode MenuItemPanel::iconMode() const
{
    if (!isEnabled())
        return QIcon::Disabled;
    return m_sunken ? QIcon::Selected : QIcon::Normal;
}

void MenuItemPanel::paint(QPainter *painter, const QRect &rect)
{
    const StylePalette palette(this->palette());
    if (m_inComboBox) {
        const QColor color(palette.color(QPalette::Highlight));
        helper().renderSelection(painter, rect, m_hovered ? color.lighter(110) : color, AllCorners);
        return;
    }

    // see Style::drawMenuItemControl
    const bool sunken(m_sunken);
    QColor color(helper().separatorColor(palette));
    if (StyleConfigData::menuItemDrawStrongFocus()) {
        color = helper().focusColor(palette);
        if (sunken)
            color = color.darker(120);
    }

    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(color);
    painter->setPen(Qt::NoPen);
    const qreal radius(helper().frameRadius(PenWidth::NoPen, -1));
    const int margin((StyleConfigData::cornerRadius() > 1 ? 1 : 0) + (sunken ? 1 : 0));
    painter->drawRoundedRect(insideMargin(rect, margin), radius, radius);
}

//______________________________________________________________
bool MenuBarItemPanel::hasContents() const
{
    return isEnabled() && (m_hovered || m_sunken);
}

QPalette::ColorRole MenuBarItemPanel::textRole() const
{
    return hasContents() && StyleConfigData::menuItemDrawStrongFocus() ? QPalette::HighlightedText : QPalette::WindowText;
}

void MenuBarItemPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawMenuBarItemControl
    const StylePalette palette(this->palette());
    const QColor color(m_sunken ? helper().focusColor(palette) : helper().hoverColor(palette));
    if (StyleConfigData::menuItemDrawStrongFocus()) {
        painter->setRenderHints(QPainter::Antialiasing);
        painter->setBrush(color);
        painter->setPen(Qt::NoPen);
        painter->drawRoundedRect(insideMargin(rect, 1), StyleConfigData::cornerRadius(), StyleConfigData::cornerRadius());
    } else {
        // below the text, which is as wide as the item without its margins
        const QRect textRect(insideMargin(rect, Metrics::MenuBarItem_MarginWidth, Metrics::MenuBarItem_MarginHeight));
        helper().renderFocusLine(painter, textRect, color);
    }
}

//______________________________________________________________
ArrowItem::ArrowItem(QQuickItem *parent)
    : PaintedItem(parent)
{
    setImplicitSize(Metrics::MenuButton_IndicatorWidth, Metrics::MenuButton_IndicatorWidth);
}

void ArrowItem::paint(QPainter *painter, const QRect &rect)
{
    ArrowOrientation orientation(ArrowNone);
    switch (m_type) {
    case Qt::UpArrow:
        orientation = ArrowUp;
        break;
    case Qt::DownArrow:
        orientation = ArrowDown;
        break;
    case Qt::LeftArrow:
        orientation = m_mirrored ? ArrowRight : ArrowLeft;
        break;
    case Qt::RightArrow:
        orientation = m_mirrored ? ArrowLeft : ArrowRight;
        break;
    default:
        return;
    }

    // see Style::drawMenuItemControl
    const StylePalette palette(this->palette());
    QColor color;
    if (m_on)
        color = palette.color(QPalette::HighlightedText);
    else if (m_sunken)
        color = helper().focusColor(palette);
    else if (m_hovered)
        color = helper().hoverColor(palette);
    else
        color = helper().arrowColor(palette, QPalette::WindowText);
    helper().renderArrow(painter, rect, color, orientation);
}

//______________________________________________________________
SeparatorItem::SeparatorItem(QQuickItem *parent)
    : PaintedItem(parent)
{
    setImplicitSize(1, 1);
}

void SeparatorItem::paint(QPainter *painter, const QRect &rect)
{
    helper().renderSeparator(painter, rect, helper().separatorColor(palette()), m_vertical);
}

}

#include "moc_menuitems.cpp"
