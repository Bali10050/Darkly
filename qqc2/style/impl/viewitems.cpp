/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "viewitems.h"

#include "darklygeometry.h"
#include "darklystateanimation.h"
#include "windowitems.h"

#include <KColorUtils>

#include <QPainter>
#include <QPainterPath>

#include <utility>

namespace Darkly
{

namespace
{
//* rounded corners and the shadows of frames
std::optional<QMargins> frameStretchMargins()
{
    // the blur effect reaches further than its radius
    constexpr int shadow(24);
    const int margin(StyleConfigData::cornerRadius() + shadow);
    return QMargins(margin, margin, margin, margin);
}
}

//______________________________________________________________
FramePanel::FramePanel(QQuickItem *parent)
    : PaintedItem(parent)
{
    connect(StyleManager::self(), &StyleManager::changed, this, &FramePanel::paddingChanged);
    connect(this, &FramePanel::paddingChanged, this, &FramePanel::polish);
}

QMargins FramePanel::padding() const
{
    // see Style::frameContentsRect
    constexpr int length(1000);
    const QRect rect(0, 0, length, length);
    const QRect contentsRect(insideMargin(helper().frameRect(rect, m_filled), helper().frameCornerMargin()));
    return QMargins(contentsRect.left(), contentsRect.top(), rect.right() - contentsRect.right(), rect.bottom() - contentsRect.bottom());
}

int FramePanel::leftPadding() const
{
    return padding().left();
}

int FramePanel::topPadding() const
{
    return padding().top();
}

int FramePanel::rightPadding() const
{
    return padding().right();
}

int FramePanel::bottomPadding() const
{
    return padding().bottom();
}

std::optional<QMargins> FramePanel::stretchMargins() const
{
    return frameStretchMargins();
}

void FramePanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawFramePrimitive
    helper().renderFrame(painter, rect, palette().color(QPalette::Base), isEnabled(), m_filled);
}

//______________________________________________________________
qreal FrameCornerMask::cornerRadius() const
{
    return helper().frameRadius(PenWidth::NoPen, -1);
}

std::optional<PaintedItem::Cutout> FrameCornerMask::cutout() const
{
    const WindowSurface *surface = WindowSurface::of(window());
    if (!surface || !surface->supportsCutouts() || !parentItem()) {
        return std::nullopt;
    }
    // a translucent color is not able to cover anything
    const QColor color(surface->pageColor(parentItem(), m_color));
    if (color.alpha() == 255 && m_color.alpha() == 255) {
        return std::nullopt;
    }
    // the visible part of a frame is one pixel larger than its contents, see Helper::renderFrame
    const qreal radius(cornerRadius());
    return Cutout{color, {radius, radius, radius, radius}, Metrics::Frame_FrameWidth - 1, true};
}

std::optional<QMargins> FrameCornerMask::stretchMargins() const
{
    return frameStretchMargins();
}

void FrameCornerMask::paint(QPainter *painter, const QRect &rect)
{
    // see Helper::renderFrame
    const QRectF frameRect(helper().frameRect(rect, true).adjusted(-1, -1, 1, 1));
    painter->setClipRect(frameRect);

    if (!cutout()) {
        const qreal radius(cornerRadius());
        QPainterPath path;
        path.addRect(frameRect);
        path.addRoundedRect(frameRect, radius, radius);

        painter->setRenderHint(QPainter::Antialiasing);
        painter->fillPath(path, m_color);
    }

    // it was covered as well
    helper().renderFrameShadow(painter, rect, palette().color(QPalette::Base), isEnabled(), true);
}

//______________________________________________________________
std::optional<QMargins> GroupBoxPanel::stretchMargins() const
{
    return frameStretchMargins();
}

QPalette::ColorRole GroupBoxPanel::textRole() const
{
    // see SH_GroupBox_TextLabelColor in QCommonStyle
    return QPalette::Text;
}

QColor GroupBoxPanel::textColor() const
{
    // the style hint is not able to return translucent colors
    QColor color(LabeledItem::textColor());
    color.setAlpha(255);
    return color;
}

void GroupBoxPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawFrameGroupBoxPrimitive
    helper().renderGroupBox(painter, rect, helper().frameBackgroundColor(palette()), false);
}

//______________________________________________________________
QPalette::ColorRole TabPanel::textRole() const
{
    // see Style::drawTabBarTabLabelControl
    return m_on && StyleConfigData::tabUseHighlightColor() && !StyleConfigData::tabBarAltStyle() ? QPalette::HighlightedText : QPalette::WindowText;
}

QColor TabPanel::textColor() const
{
    // see Style::drawTabBarTabLabelControl
    const QColor color(LabeledItem::textColor());
    if (m_on)
        return color;
    if (!isEnabled())
        return helper().alphaColor(color, 0.5);
    return m_hovered && isWindowActive() ? color : helper().alphaColor(color, 0.75);
}

QMargins TabPanel::paintMargins() const
{
    // All tabs are painted into the same widget by QTabBar. At fractional scale factors, two of them can share a pixel. Only the
    // selected one is cut off at its edges, and the first and the last one end at the edges of the widget
    if (m_on && !StyleConfigData::tabBarAltStyle()) {
        return QMargins();
    }
    const int previous = m_first ? 0 : 1;
    const int next = m_last ? 0 : 1;
    return m_mirrored ? QMargins(next, 0, previous, 0) : QMargins(previous, 0, next, 0);
}

void TabPanel::paint(QPainter *painter, const QRect &itemRect)
{
    // see Style::drawTabBarTabShapeControl. A TabBar is the same as a QTabBar that is not inside of a QTabWidget
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool selected(m_on);
    const bool mouseOver(enabled && !selected && m_hovered);

    auto rect(itemRect);
    bool isFirst(m_first && !m_previousSelected);
    bool isLast(m_last && !m_nextSelected);
    bool isLeftOfSelected(m_nextSelected);
    bool isRightOfSelected(m_previousSelected);
    if (m_mirrored) {
        std::swap(isFirst, isLast);
        std::swap(isLeftOfSelected, isRightOfSelected);
    }

    // define the 'tabbar' background color
    const QColor configTabBgColor = StyleConfigData::adjustToDarkThemes() ? QColor(StyleConfigData::tabBGColor()) : palette.color(QPalette::Shadow);
    const QColor backgroundColor = helper().alphaColor(configTabBgColor, helper().isDarkTheme(palette) ? 0.4 : 0.2);

    // shadow size
    constexpr int shadowSize = 4;
    QRect shadowRect;

    // tab color
    const QColor color(palette.color(StyleConfigData::tabUseHighlightColor() ? QPalette::Highlight : QPalette::Window));

    // adjust rect and define corners based on tabbar orientation
    Corners corners;
    Corners backgroundCorners;
    const Side side(m_atBottom ? SideBottom : SideTop);
    const bool oldTabbar(StyleConfigData::oldTabbar());

    if (side == SideTop) {
        shadowRect = QRect(rect.bottomLeft() + QPoint(0, 1), QSize(rect.width(), shadowSize));
        if (isLeftOfSelected)
            shadowRect.adjust(0, 0, shadowSize, 0);
        corners = oldTabbar ? CornersTop : AllCorners;
    } else {
        shadowRect = QRect(rect.topLeft() - QPoint(0, shadowSize + 1), QSize(rect.width(), shadowSize));
        corners = oldTabbar ? CornersBottom : AllCorners;
    }

    if (isFirst)
        backgroundCorners |= oldTabbar ? (side == SideTop ? CornerTopLeft : CornerBottomLeft) : CornersLeft;
    else
        shadowRect.adjust(-shadowSize, 0, 0, 0);
    if (isLast)
        backgroundCorners |= oldTabbar ? (side == SideTop ? CornerTopRight : CornerBottomRight) : CornersRight;

    QRect backgroundRect(rect);
    if (!oldTabbar)
        rect.adjust(4, 4, -4, -4);
    else if (side == SideTop)
        rect.adjust(3, 3, -3, 0);
    else
        rect.adjust(3, 0, -3, -3);

    // render
    if (StyleConfigData::tabBarAltStyle()) {
        const int highlightHeight = selected ? 4 : 2;
        const QColor highlightColor(selected ? helper().focusColor(palette) : helper().textTintColor(palette, 30));

        const int offset = selected ? 0 : 1;
        const int radius = isFirst || isLast || selected ? highlightHeight / 2 : 0;

        painter->setPen(Qt::NoPen);
        painter->setBrush(highlightColor);
        painter->setRenderHint(QPainter::Antialiasing, true);
        if (side == SideTop)
            backgroundRect.adjust(0, backgroundRect.height() - (highlightHeight + offset), 0, selected ? 0 : -1);
        else
            backgroundRect.adjust(0, selected ? 0 : 1, 0, -backgroundRect.height() + (highlightHeight + offset));
        painter->drawRoundedRect(backgroundRect, radius, radius);

    } else if (selected) {
        const qreal radius(helper().frameRadius(PenWidth::NoPen, -1));
        helper().renderTabBarTab(painter, backgroundRect, backgroundColor, backgroundCorners);
        helper().renderBoxShadow(painter, shadowRect, 0, 1, shadowSize, StyleConfigData::cornerRadius(), color, rect, radius, corners);
        helper().renderTabBarTab(painter, rect, color, corners);

        if (StyleConfigData::fullOutline() && helper().isDarkTheme(palette))
            helper().topHighlight(painter, rect, corners, radius, palette);

        // highlight
        if (StyleConfigData::tabDrawHighlight()) {
            constexpr int hh = 2; // highlight height

            // render only whats inside the highlight rect
            painter->setClipRect(rect.adjusted(0, side == SideBottom ? rect.height() - hh : 0, 0, side == SideTop ? -rect.height() + hh : 0),
                                 Qt::IntersectClip);

            // when the highlight is too thin, it's not rendered properly,
            // so we increase its size by one, the extra part will not be rendered anyway.
            helper().renderTabBarTab(painter,
                                     rect.adjusted(0, side == SideBottom ? rect.height() - (hh + 1) : 0, 0, side == SideTop ? -rect.height() + (hh + 1) : 0),
                                     helper().focusColor(palette),
                                     corners);
        }

    } else {
        helper().renderTabBarTab(painter, backgroundRect, backgroundColor, backgroundCorners);
        if (mouseOver) {
            backgroundRect.adjust(4, 4, -4, -4);
            painter->setBrush(helper().alphaColor(helper().hoverColor(palette), 0.2));
            painter->drawRoundedRect(backgroundRect, StyleConfigData::cornerRadius(), StyleConfigData::cornerRadius());
        }
    }
}

//______________________________________________________________
HeaderSectionPanel::HeaderSectionPanel(QQuickItem *parent)
    : LabeledItem(parent)
    , m_hoverAnimation(createAnimation())
{
}

void HeaderSectionPanel::updateAnimations()
{
    LabeledItem::updateAnimations();
    m_hoverAnimation->updateState(isEnabled() && m_hovered, AnimationInQuint | AnimationRestart);
}

void HeaderSectionPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawHeaderSectionControl
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool sunken(enabled && (m_on || m_sunken));

    // fill
    const auto normal(palette.color(QPalette::Button));
    const auto focus(KColorUtils::mix(normal, helper().focusColor(palette), 0.2));
    const auto hover(KColorUtils::mix(normal, helper().hoverColor(palette), 0.2));

    QColor color;
    if (sunken)
        color = focus;
    else if (enabled && m_hoverAnimation->isRunning())
        color = KColorUtils::mix(normal, hover, m_hoverAnimation->opacity());
    else if (mouseOver)
        color = hover;
    else
        color = normal;

    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(color);
    painter->setPen(Qt::NoPen);
    painter->drawRect(rect);

    // outline and separators
    const QRectF bottomLine(rect.left(), rect.bottom(), rect.width(), 1);
    const QRectF sideLine(m_mirrored ? rect.left() : rect.right(), rect.top(), 1, rect.height());
    const Qt::Edges sideAnchor = m_mirrored ? Qt::Edges() : Qt::Edges(Qt::RightEdge);
    if (m_horizontal) {
        helper().renderOutlineLine(painter, bottomLine, palette, Qt::BottomEdge);
        if (!m_last)
            helper().renderOutlineLine(painter, sideLine, palette, sideAnchor, Qt::BottomEdge);
    } else {
        helper().renderOutlineLine(painter, sideLine, palette, sideAnchor);
        if (!m_last)
            helper().renderOutlineLine(painter, bottomLine, palette, Qt::BottomEdge, m_mirrored ? Qt::LeftEdge : Qt::RightEdge);
    }

    // see Style::drawIndicatorHeaderArrowPrimitive and Style::headerArrowRect
    if (m_sortOrder != 0) {
        const QRect contentsRect(insideMargin(rect, Metrics::Header_MarginWidth));
        QRect arrowRect(contentsRect);
        arrowRect.setLeft(contentsRect.right() - Metrics::Header_ArrowSize + 1);
        const bool up((m_sortOrder < 0) != StyleConfigData::viewInvertSortIndicator());
        helper().renderArrow(painter, visualRect(rect, arrowRect), helper().arrowColor(palette, QPalette::ButtonText), up ? ArrowUp : ArrowDown);
    }
}

//______________________________________________________________
QPalette::ColorGroup ItemViewPanel::colorGroup() const
{
    // Selected items have the accent color, no matter if their view or their window is active. This is different from QtWidgets, but it is
    // what applications for Qt Quick expect, and they choose the color of their texts and icons for it
    const QPalette::ColorGroup group(LabeledItem::colorGroup());
    return group == QPalette::Inactive && m_selected ? QPalette::Active : group;
}

bool ItemViewPanel::hasContents() const
{
    return m_opaque || m_alternate || m_selected || m_hovered || m_focused;
}

std::optional<QMargins> ItemViewPanel::stretchMargins() const
{
    const int margin(StyleConfigData::cornerRadius());
    return QMargins(margin, margin, margin, margin);
}

QMargins ItemViewPanel::paintMargins() const
{
    return m_opaque || m_alternate ? QMargins(m_leftRowMargin, m_topRowMargin, m_rightRowMargin, m_bottomRowMargin) : QMargins();
}

QPalette::ColorRole ItemViewPanel::textRole() const
{
    // the colors of the theme are used for both of them, no matter what is behind of the item
    return m_selected ? QPalette::HighlightedText : QPalette::WindowText;
}

void ItemViewPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawPanelItemViewItemPrimitive
    const StylePalette palette(this->palette());

    const QRect row(rect.marginsAdded(paintMargins()));

    if (m_opaque)
        painter->fillRect(row, palette.color(QPalette::Window));

    if (m_alternate) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(palette.color(QPalette::AlternateBase));
        painter->drawRect(row);
    }

    if (m_selected || m_hovered) {
        QColor color(palette.color(QPalette::Highlight));

        // change color to implement mouse over
        if (m_hovered) {
            if (!m_selected)
                color.setAlphaF(0.2);
            else
                color = color.lighter(110);
        }

        Corners corners;
        if (m_roundedLeft)
            corners |= CornersLeft;
        if (m_roundedRight)
            corners |= CornersRight;
        helper().renderSelection(painter, rect, color, corners);
    }

    // see Style::drawFrameFocusRectPrimitive
    if (m_focused && !m_selected && StyleConfigData::viewDrawFocusIndicator() && rect.width() >= 10) {
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setPen(palette.color(QPalette::Highlight));
        painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    }
}

//______________________________________________________________
void TreeBranchPanel::setModelIndex(const QModelIndex &index)
{
    if (m_modelIndex == index)
        return;
    m_modelIndex = index;

    // the lines depend on the items below
    const QAbstractItemModel *model(index.model());
    if (m_model != model) {
        if (m_model)
            disconnect(m_model, nullptr, this, nullptr);
        m_model = model;
        if (m_model) {
            connect(m_model, &QAbstractItemModel::rowsInserted, this, &TreeBranchPanel::stateChanged);
            connect(m_model, &QAbstractItemModel::rowsRemoved, this, &TreeBranchPanel::stateChanged);
            connect(m_model, &QAbstractItemModel::rowsMoved, this, &TreeBranchPanel::stateChanged);
            connect(m_model, &QAbstractItemModel::layoutChanged, this, &TreeBranchPanel::stateChanged);
        }
    }

    Q_EMIT modelIndexChanged();
    Q_EMIT stateChanged();
}

void TreeBranchPanel::setRootIndex(const QModelIndex &index)
{
    if (m_rootIndex == index)
        return;
    m_rootIndex = index;
    Q_EMIT rootIndexChanged();
    Q_EMIT stateChanged();
}

bool TreeBranchPanel::hasNextSibling(const QModelIndex &index)
{
    return index.isValid() && index.row() < index.model()->rowCount(index.parent()) - 1;
}

void TreeBranchPanel::paint(QPainter *painter, const QRect &rect)
{
    // the innermost one is next to the item
    QRect branch(m_mirrored ? rect.left() : rect.right() + 1 - m_indentation, rect.top(), m_indentation, rect.height());
    BranchFlags flags(Item);
    flags.setFlag(Children, m_hasChildren);
    flags.setFlag(Sibling, hasNextSibling(m_modelIndex));
    paintBranch(painter, branch, flags);

    const int step(m_mirrored ? m_indentation : -m_indentation);
    for (QModelIndex index = m_modelIndex.parent(); index.isValid() && index != m_rootIndex; index = index.parent()) {
        branch.translate(step, 0);
        paintBranch(painter, branch, hasNextSibling(index) ? BranchFlags(Sibling) : BranchFlags());
    }
}

void TreeBranchPanel::paintBranch(QPainter *painter, const QRect &rect, const BranchFlags flags) const
{
    const StylePalette palette(this->palette());

    // draw expander
    int expanderAdjust = 0;
    if (flags & Children) {
        // expander rect
        const int expanderSize(qMin(qMin(rect.width(), rect.height()), int(Metrics::ItemView_ArrowSize)));
        expanderAdjust = expanderSize / 2 + 1;
        const QRect arrowRect(centerRect(rect, expanderSize, expanderSize));

        ArrowOrientation orientation(m_mirrored ? ArrowLeft : ArrowRight);
        if (m_expanded)
            orientation = ArrowDown;

        const QColor arrowColor(isEnabled() && m_hovered ? helper().hoverColor(palette) : helper().arrowColor(palette, QPalette::Text));
        helper().renderArrow(painter, arrowRect, arrowColor, orientation);
    }

    // tree branches
    if (!StyleConfigData::viewDrawTreeBranchLines())
        return;

    const QPoint center(rect.center());
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->translate(0.5, 0.5);
    painter->setPen(QPen(KColorUtils::mix(palette.color(QPalette::Base), palette.color(QPalette::Text), 0.25), 1));
    if (flags)
        painter->drawLine(QLineF(center.x(), rect.top(), center.x(), center.y() - expanderAdjust - 1));

    // the line to the item
    if (flags & Item) {
        painter->drawLine(m_mirrored ? QLineF(rect.left(), center.y(), center.x() - expanderAdjust, center.y())
                                     : QLineF(center.x() + expanderAdjust, center.y(), rect.right(), center.y()));
    }

    // the bottom if there is a sibling
    if (flags & Sibling)
        painter->drawLine(QLineF(center.x(), center.y() + expanderAdjust, center.x(), rect.bottom()));
    painter->restore();
}

}

#include "moc_viewitems.cpp"
