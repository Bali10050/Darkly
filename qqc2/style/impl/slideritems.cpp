/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "slideritems.h"

#include "darklygeometry.h"
#include "darklystateanimation.h"

#include <KColorUtils>

#include <QPainter>
#include <QtMath>

namespace Darkly
{

//______________________________________________________________
SliderPanel::SliderPanel(QQuickItem *parent)
    : PaintedItem(parent)
{
    connect(this, &PaintedItem::stateChanged, this, &SliderPanel::sliderChanged);
    connect(this, &SliderPanel::sliderChanged, this, [this]() {
        updateImplicitSize();
        polish();
    });
    updateImplicitSize();
}

void SliderPanel::setPosition(const qreal position)
{
    // Media players change it with every frame of a video. The slider still looks the same until the handle is at the next pixel
    const QRect oldRect = handleRect();
    const bool isUnchanged = m_position == position;
    m_position = position;
    if (!isUnchanged && (m_tickInterval > 0 || handleRect() != oldRect)) {
        Q_EMIT sliderChanged();
    }
}

void SliderPanel::updateImplicitSize()
{
    // see QSlider::sizeHint and Style::sliderSizeFromContents
    constexpr int length(84);
    constexpr int tickLength(Metrics::Slider_TickLength + Metrics::Slider_TickMarginWidth
                             + (Metrics::Slider_GrooveThickness - Metrics::Slider_ControlThickness) / 2);
    const int thickness(Metrics::Slider_ControlThickness + (m_tickInterval > 0 ? tickLength : 0));
    setImplicitSize(m_horizontal ? length : thickness, m_horizontal ? thickness : length);
}

void SliderPanel::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    PaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        Q_EMIT sliderChanged();
    }
}

QRect SliderPanel::contentsRect(QRect rect) const
{
    // see Style::sliderRectWithoutTickMarks
    if (m_tickInterval > 0) {
        constexpr int tick(Metrics::Slider_TickLength + Metrics::Slider_TickMarginWidth
                           + (Metrics::Slider_GrooveThickness - Metrics::Slider_ControlThickness) / 2 - 5);
        if (m_horizontal)
            rect.setBottom(rect.bottom() + tick);
        else
            rect.setRight(rect.right() + tick);
    }
    return rect;
}

int SliderPanel::pixelPosition(const qreal position, const int length) const
{
    // same result as QStyle::sliderPositionFromValue
    return int(std::floor((isUpsideDown() ? 1 - position : position) * length + 0.5));
}

QRect SliderPanel::handleRect(const QRect &rect, const qreal position) const
{
    // see Style::sliderSubControlRect
    constexpr int length(Metrics::Slider_ControlThickness);
    const QRect contents(contentsRect(rect));
    QRect handleRect(centerRect(contents, length, length));
    if (m_horizontal)
        handleRect.moveLeft(contents.x() + pixelPosition(position, contents.width() - length));
    else
        handleRect.moveTop(contents.y() + pixelPosition(position, contents.height() - length));
    return handleRect;
}

QRect SliderPanel::handleRect() const
{
    return handleRect(QRect(0, 0, qRound(width()), qRound(height())), m_position);
}

QRect SliderPanel::secondHandleRect() const
{
    return handleRect(QRect(0, 0, qRound(width()), qRound(height())), m_secondPosition);
}

QRect SliderPanel::grooveRect(const QRect &rect) const
{
    const QRect contents(contentsRect(rect));
    const QRect grooveRect(insideMargin(contents, Metrics::Frame_FrameWidth));
    return m_horizontal ? centerRect(contents, grooveRect.width(), Metrics::Slider_GrooveThickness)
                        : centerRect(contents, Metrics::Slider_GrooveThickness, grooveRect.height());
}

void SliderPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawSliderComplexControl
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && m_focused);
    const bool upsideDown(isUpsideDown());

    // tickmarks and groove must not be visible through a translucent handle
    struct Handle {
        QRect rect;
        bool sunken = false;
        QImage behind;
    };
    QList<Handle> handles;
    handles << Handle{handleRect(rect, m_position), m_on || m_sunken, {}};
    if (m_secondPosition >= 0)
        handles << Handle{handleRect(rect, m_secondPosition), m_secondSunken, {}};

    const auto handleColor((hasFocus || mouseOver) ? palette.color(QPalette::Highlight).lighter(105) : palette.color(QPalette::Button).lighter(110));
    if (handleColor.alpha() < 255) {
        for (Handle &handle : handles)
            handle.behind = helper().copyPixels(painter, helper().deviceRect(painter, handle.rect));
    }

    const auto grooveRect(this->grooveRect(rect));

    // tickmarks
    if (m_tickInterval > 0) {
        const int length(m_horizontal ? rect.width() : rect.height());
        const int available(length - Metrics::Slider_ControlThickness);
        constexpr int fudge(Metrics::Slider_ControlThickness / 2);

        QLine tickLine;
        if (m_horizontal)
            tickLine = QLine(rect.left(),
                             grooveRect.bottom() + Metrics::Slider_TickMarginWidth,
                             rect.left(),
                             grooveRect.bottom() + Metrics::Slider_TickMarginWidth + Metrics::Slider_TickLength);
        else
            tickLine = QLine(grooveRect.right() + Metrics::Slider_TickMarginWidth,
                             rect.top(),
                             grooveRect.right() + Metrics::Slider_TickMarginWidth + Metrics::Slider_TickLength,
                             rect.top());

        const auto base(helper().separatorColor(palette));
        const auto highlight(palette.color(QPalette::Highlight));

        // There are at least 5 pixels between them, same as in org.kde.desktop. They would be a solid bar otherwise if there are a lot of steps
        const qreal interval(m_tickInterval * std::ceil(5 / (m_tickInterval * qMax(1, available))));
        for (int i = 0; i * interval < 1 + 1e-6; ++i) {
            const qreal current(i * interval);
            painter->setPen(enabled && current <= m_position + 1e-6 ? highlight : base);
            const int position(int(std::floor(current * available + 0.5)) + fudge);
            const int offset(upsideDown ? length - position : position);
            painter->drawLine(m_horizontal ? tickLine.translated(offset, 0) : tickLine.translated(0, offset));
        }
    }

    // groove
    const auto grooveColor(helper().alphaColor(palette.color(QPalette::WindowText), 0.3));
    if (!enabled) {
        helper().renderSliderGroove(painter, grooveRect, grooveColor);

    } else {
        const auto highlight(palette.color(QPalette::Highlight));

        // The part between two handles is highlighted, or the one between the start and a single handle. Everything else is thinner
        const auto renderPart = [&](const QRect *from, const QRect *to, const bool highlighted) {
            QRect part(grooveRect);
            if (m_horizontal) {
                if (from)
                    part.setLeft(from->left() + Metrics::Slider_ControlThickness / 2);
                if (to)
                    part.setRight(to->right() - Metrics::Slider_ControlThickness / 2);
                if (!highlighted)
                    part.adjust(0, 1, 0, -1);
            } else {
                if (from)
                    part.setTop(from->top() + Metrics::Slider_ControlThickness / 2);
                if (to)
                    part.setBottom(to->bottom() - Metrics::Slider_ControlThickness / 2);
                if (!highlighted)
                    part.adjust(1, 0, -1, 0);
            }
            helper().renderSliderGroove(painter, part, highlighted ? highlight : grooveColor);
        };

        const QRect &first(handles.first().rect);
        if (handles.size() == 1) {
            renderPart(nullptr, &first, !upsideDown);
            renderPart(&first, nullptr, upsideDown);
        } else {
            const QRect &second(handles.last().rect);
            const QRect &start(upsideDown ? second : first);
            const QRect &end(upsideDown ? first : second);
            renderPart(nullptr, &start, false);
            renderPart(&end, nullptr, false);
            renderPart(&start, &end, true);
        }
    }

    // handles
    for (const Handle &handle : std::as_const(handles)) {
        painter->save();
        helper().renderSliderHandle(painter, handle.rect, handleColor, palette, hasFocus || mouseOver, handle.sunken, handle.behind);
        painter->restore();
    }
}

//______________________________________________________________
DialPanel::DialPanel(QQuickItem *parent)
    : PaintedItem(parent)
{
}

void DialPanel::paint(QPainter *painter, const QRect &itemRect)
{
    // see Style::drawDialComplexControl and Style::dialSubControlRect
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && m_focused);

    // counterclockwise, starting from the right
    const auto toRadians = [](const qreal angle) {
        return (90 - angle) * M_PI / 180;
    };
    const qreal first(toRadians(m_startAngle));
    const qreal second(toRadians(m_angle));
    const qreal last(toRadians(m_endAngle));

    const int dimension(qMin(itemRect.width(), itemRect.height()));
    const QRect rect(centerRect(itemRect, dimension, dimension));
    const QRect grooveRect(insideMargin(rect, (Metrics::Slider_ControlThickness - Metrics::Slider_GrooveThickness) / 2));

    // handle
    const QRectF handleGroove(insideMargin(rect, Metrics::Slider_ControlThickness / 2));
    const qreal radius(handleGroove.width() / 2);
    const QPointF center(handleGroove.center() + QPointF(radius * std::cos(second), -radius * std::sin(second)));
    QRect handleRect(0, 0, Metrics::Slider_ControlThickness, Metrics::Slider_ControlThickness);
    handleRect.moveCenter(center.toPoint());

    // the groove must not be visible through a translucent handle
    const auto handleColor(palette.color(QPalette::Button));
    QImage behindHandle;
    if (handleColor.alpha() < 255)
        behindHandle = helper().copyPixels(painter, helper().deviceRect(painter, handleRect));

    const auto grooveColor(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.3));
    helper().renderDialGroove(painter, grooveRect, grooveColor, first, last);
    if (enabled)
        helper().renderDialContents(painter, grooveRect, palette.color(QPalette::Highlight), first, second);

    helper().renderSliderHandle(painter, handleRect, handleColor, palette, hasFocus || mouseOver, m_on || m_sunken, behindHandle);
}

//______________________________________________________________
ProgressBarPanel::ProgressBarPanel(QQuickItem *parent)
    : PaintedItem(parent)
    , m_busyAnimation(new FrameAnimation(this))
{
    // see BusyIndicatorEngine::setAnimated
    m_busyAnimation->setEasingCurve(QEasingCurve::InQuint);
    m_busyAnimation->setLoopCount(-1);
    addAnimation(m_busyAnimation);
}

void ProgressBarPanel::updateAnimations()
{
    const bool animated(m_indeterminate && StyleConfigData::progressBarAnimated());
    if (m_busyAnimation->duration() != StyleConfigData::progressBarBusyStepDuration())
        m_busyAnimation->setDuration(StyleConfigData::progressBarBusyStepDuration());

    if (animated && !m_busyAnimation->isRunning())
        m_busyAnimation->start();
    else if (!animated)
        m_busyAnimation->stop();
}

void ProgressBarPanel::itemChange(const ItemChange change, const ItemChangeData &value)
{
    // hidden items are not painted anymore, so that this would not happen otherwise
    if (change == ItemVisibleHasChanged && !value.boolValue)
        m_busyAnimation->stop();
    PaintedItem::itemChange(change, value);
}

void ProgressBarPanel::paint(QPainter *painter, const QRect &itemRect)
{
    const StylePalette palette(this->palette());

    // see Style::progressBarGrooveRect
    QRect rect(m_horizontal ? insideMargin(itemRect, Metrics::Frame_FrameWidth, 0) : insideMargin(itemRect, 0, Metrics::Frame_FrameWidth));
    rect = m_horizontal ? centerRect(rect, rect.width(), Metrics::ProgressBar_Thickness) : centerRect(rect, Metrics::ProgressBar_Thickness, rect.height());

    // see Style::drawProgressBarGrooveControl
    const auto grooveColor(helper().alphaColor(palette.color(QPalette::WindowText), 0.3));
    helper().renderProgressBarGroove(painter, rect.adjusted(1, 1, -1, -1), grooveColor);

    // see Style::drawProgressBarContentsControl
    const bool reverse(m_horizontal && m_mirrored);
    const auto first(palette.color(QPalette::Highlight));
    if (m_indeterminate) {
        const auto second(KColorUtils::mix(first, palette.color(QPalette::Window), 0.7));
        // widgets only move it by whole pixels
        constexpr int length(2 * Metrics::ProgressBar_BusyIndicatorSize);
        const qreal progress(m_busyAnimation->isRunning() ? m_busyAnimation->easedValue() * length : 0);
        helper().renderProgressBarBusyContents(painter, rect, first, second, m_horizontal, reverse, progress);
        return;
    }

    // see Style::progressBarContentsRect
    const int indicatorSize(qMin(1.0, m_position) * (m_horizontal ? rect.width() : rect.height()));
    QRect contentsRect;
    if (m_horizontal)
        contentsRect = QRect(reverse ? rect.right() - indicatorSize + 1 : rect.left(), rect.y(), indicatorSize, rect.height());
    else
        contentsRect = QRect(rect.x(), rect.bottom() - indicatorSize + 1, rect.width(), indicatorSize);

    painter->save();
    if (m_horizontal && contentsRect.width() < Metrics::ProgressBar_Thickness) {
        painter->setClipRect(contentsRect, Qt::IntersectClip);
        if (reverse)
            contentsRect.setLeft(contentsRect.left() - Metrics::ProgressBar_Thickness + contentsRect.width());
        else
            contentsRect.setWidth(Metrics::ProgressBar_Thickness);

    } else if (!m_horizontal && contentsRect.height() < Metrics::ProgressBar_Thickness) {
        painter->setClipRect(contentsRect, Qt::IntersectClip);
        contentsRect.setTop(contentsRect.top() - Metrics::ProgressBar_Thickness + contentsRect.height());
    }
    helper().renderProgressBarContents(painter, contentsRect, first);
    painter->restore();
}

//______________________________________________________________
void BusyPanel::paint(QPainter *painter, const QRect &rect)
{
    // same colors, thicknesses and round ends as in Helper::renderDialGroove and Helper::renderDialContents, but small ones are thinner
    const StylePalette palette(this->palette());
    const qreal size(qMin(rect.width(), rect.height()));
    const qreal contentsWidth(qBound(2.0, size / 9, qreal(Metrics::Slider_GrooveThickness)));
    const qreal grooveWidth(contentsWidth / 2);

    // the edges must be inside of the item, even if it is rotated
    const qreal radius((size - contentsWidth) / 2 - 1);
    if (radius <= 0)
        return;
    const QPointF center(QRectF(rect).center());

    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(QPen(helper().alphaColor(palette.color(QPalette::WindowText), 0.3), grooveWidth));
    painter->drawEllipse(center, radius, radius);

    painter->setPen(QPen(palette.color(QPalette::Highlight), contentsWidth, Qt::SolidLine, Qt::RoundCap));
    painter->drawArc(QRectF(center - QPointF(radius, radius), center + QPointF(radius, radius)), 0, 90 * 16);
}

//______________________________________________________________
namespace
{
int buttonLength(const int buttons)
{
    switch (buttons) {
    case 0:
        return Metrics::ScrollBar_NoButtonHeight;
    case 1:
        return Metrics::ScrollBar_SingleButtonHeight;
    default:
        return Metrics::ScrollBar_DoubleButtonHeight;
    }
}
}

ScrollBarPanel::ScrollBarPanel(QQuickItem *parent)
    : PaintedItem(parent)
    , m_grooveAnimation(createAnimation())
    , m_hoverAnimation(createAnimation())
    , m_focusAnimation(createAnimation())
    , m_subLineAnimation(createAnimation())
    , m_addLineAnimation(createAnimation())
{
    setImplicitSize(Metrics::ScrollBar_Extend, Metrics::ScrollBar_Extend);
    connect(this, &PaintedItem::stateChanged, this, &ScrollBarPanel::scrollBarChanged);
    connect(this, &ScrollBarPanel::scrollBarChanged, this, &QQuickItem::polish);
    connect(StyleManager::self(), &StyleManager::changed, this, &ScrollBarPanel::scrollBarChanged);
}

void ScrollBarPanel::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    PaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        Q_EMIT scrollBarChanged();
    }
}

QRect ScrollBarPanel::buttonsRect(const QRect &rect, const bool last) const
{
    // see Style::scrollBarInternalSubControlRect
    const int length(buttonLength(last ? StyleConfigData::scrollBarAddLineButtons() : StyleConfigData::scrollBarSubLineButtons()));
    if (!m_horizontal)
        return QRect(rect.left(), last ? rect.bottom() - length + 1 : rect.top(), rect.width(), length);
    return visualRect(rect, QRect(last ? rect.right() - length + 1 : rect.left(), rect.top(), length, rect.height()));
}

QRect ScrollBarPanel::grooveRect() const
{
    const QRect rect(itemRect());
    const QRect first(buttonsRect(rect, false));
    const QRect last(buttonsRect(rect, true));
    if (!m_horizontal)
        return QRect(QPoint(rect.left(), first.bottom() + 1), QPoint(rect.right(), last.top() - 1));
    return m_mirrored ? QRect(QPoint(last.right() + 1, rect.top()), QPoint(first.left() - 1, rect.bottom()))
                      : QRect(QPoint(first.right() + 1, rect.top()), QPoint(last.left() - 1, rect.bottom()));
}

QRect ScrollBarPanel::handleRect(const QRect &groove) const
{
    // see Style::scrollBarSubControlRect
    if (m_size >= 1)
        return groove;

    int space(m_horizontal ? groove.width() : groove.height());
    const int sliderSize(qMin(qMax(int(space * m_size), int(Metrics::ScrollBar_MinSliderHeight)), space));
    space -= sliderSize;
    if (space <= 0)
        return groove;

    const int position(qRound(qBound(0.0, m_position / (1 - m_size), 1.0) * space));
    return m_horizontal ? QRect(groove.left() + position, groove.top(), sliderSize, groove.height())
                        : QRect(groove.left(), groove.top() + position, groove.width(), sliderSize);
}

ScrollBarPanel::SubControl ScrollBarPanel::activeControl() const
{
    if (!m_hovered)
        return None;
    return m_sunken ? Handle : controlAt(QPoint(qFloor(m_mousePosition.x()), qFloor(m_mousePosition.y())));
}

ScrollBarPanel::SubControl ScrollBarPanel::controlAt(const QPoint &point) const
{
    // see Style::hitTestComplexControl
    const QRect rect(itemRect());
    const auto precedes = [this, &point](const QRect &bound) {
        if (!m_horizontal)
            return point.y() < bound.top();
        return m_mirrored ? point.x() > bound.right() : point.x() < bound.left();
    };

    const QRect groove(grooveRect());
    const QRect handle(handleRect(groove));
    if (groove.contains(point)) {
        if (handle.contains(point))
            return Handle;
        return precedes(handle) ? SubPage : AddPage;
    }

    const bool last(!precedes(groove));
    if ((last ? StyleConfigData::scrollBarAddLineButtons() : StyleConfigData::scrollBarSubLineButtons()) < 2)
        return last ? AddLine : SubLine;

    // there are buttons for both directions
    const QPoint center(buttonsRect(rect, last).center());
    if (!m_horizontal)
        return point.y() < center.y() ? SubLine : AddLine;
    return (point.x() < center.x()) != m_mirrored ? SubLine : AddLine;
}

qreal ScrollBarPanel::positionAt(const qreal x, const qreal y) const
{
    const QRect groove(grooveRect());
    const qreal length(qMax(1, m_horizontal ? groove.width() : groove.height()));
    const qreal offset(m_horizontal ? x - groove.left() : y - groove.top());
    return qBound(0.0, offset / length - m_size / 2, qMax(0.0, 1 - m_size));
}

bool ScrollBarPanel::isButtonActive(const SubControl control, const bool last) const
{
    return activeControl() == control && buttonsRect(itemRect(), last).contains(QPoint(qFloor(m_mousePosition.x()), qFloor(m_mousePosition.y())));
}

void ScrollBarPanel::updateAnimations()
{
    const bool enabled(isEnabled());
    const SubControl control(activeControl());
    m_grooveAnimation->updateState(m_hovered, AnimationInQuint);
    m_focusAnimation->updateState(enabled && m_focused);
    m_hoverAnimation->updateState(enabled && control == Handle);
    m_subLineAnimation->updateState(control == SubLine, AnimationInQuint);
    m_addLineAnimation->updateState(control == AddLine, AnimationInQuint);

    if (control == SubLine)
        m_subLineAtEnd = isButtonActive(control, true);
    else if (control == AddLine)
        m_addLineAtEnd = isButtonActive(control, true);
}

QRect ScrollBarPanel::centeredRect(QRect rect) const
{
    // there is one pixel for a separator between the scrollbar and the contents
    if (m_horizontal)
        rect.setTop(PenWidth::Frame);
    else if (m_mirrored)
        rect.setRight(rect.right() - PenWidth::Frame);
    else
        rect.setLeft(PenWidth::Frame);
    return rect;
}

void ScrollBarPanel::paint(QPainter *painter, const QRect &rect)
{
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && activeControl() == Handle);
    const bool hasFocus(enabled && m_focused);
    const bool grooveAnimated(m_grooveAnimation->isRunning());

    // see Style::drawScrollBarComplexControl
    if (StyleConfigData::renderThinSeperatorBetweenTheScrollBar()) {
        QRect separatorRect(0, 0, rect.width(), 1);
        if (!m_horizontal)
            separatorRect = visualRect(rect, QRect(0, 1, PenWidth::Frame, qMax(0, rect.height() - 2)));
        helper().renderScrollBarBorder(painter, separatorRect, helper().alphaColor(palette.color(QPalette::Text), 0.1));
    }

    const QRect groove(grooveRect());
    if (!StyleConfigData::animationsEnabled() || m_hovered || grooveAnimated) {
        QRect grooveRect(centeredRect(groove));
        grooveRect = m_horizontal ? centerRect(grooveRect, grooveRect.width(), Metrics::ScrollBar_SliderWidth)
                                  : centerRect(grooveRect, Metrics::ScrollBar_SliderWidth, grooveRect.height());
        const qreal opacity(grooveAnimated ? m_grooveAnimation->opacity() : 1);
        helper().renderScrollBarGroove(painter, grooveRect, helper().alphaColor(palette.color(QPalette::WindowText), 0.3 * opacity));
    }

    renderArrows(painter, rect, false);
    renderArrows(painter, rect, true);

    // there is no space for the handle if the scrollbar is shorter than its buttons, see QCommonStyle::drawComplexControl
    if (!groove.isValid())
        return;

    // see Style::drawScrollBarSliderControl
    const QRect handle(centeredRect(handleRect(groove)));
    // the handle remains thin if there are no animations
    const qreal grooveOpacity(grooveAnimated ? m_grooveAnimation->opacity() : (m_hovered && StyleConfigData::animationsEnabled() ? 1 : 0));

    AnimationMode mode(AnimationNone);
    qreal opacity(OpacityInvalid);
    if (m_hoverAnimation->isRunning()) {
        mode = AnimationHover;
        opacity = m_hoverAnimation->opacity();
    } else if (m_focusAnimation->isRunning()) {
        mode = AnimationFocus;
        opacity = m_focusAnimation->opacity();
    }

    auto color(helper().scrollBarHandleColor(palette, mouseOver, hasFocus, opacity, mode));
    if (StyleConfigData::animationsEnabled())
        color.setAlphaF(color.alphaF() * (0.7 + 0.3 * grooveOpacity));

    const qreal sliderWidth(qreal(Metrics::ScrollBar_SliderWidth) / (2 - grooveOpacity));
    helper().renderScrollBarHandle(painter,
                                   m_horizontal ? centerRectF(handle, handle.width(), sliderWidth) : centerRectF(handle, sliderWidth, handle.height()),
                                   color);
}

QColor ScrollBarPanel::arrowColor(const StylePalette &palette, const SubControl control, const bool last) const
{
    // see Style::scrollBarArrowColor
    auto color(helper().arrowColor(palette, QPalette::WindowText));

    // at the end of the scrollbar
    const bool addLine(control == AddLine);
    const qreal maximum(qMax(0.0, 1 - m_size));
    const bool towardsEnd(addLine != (m_horizontal && m_mirrored));
    const bool atLimit(towardsEnd ? m_position >= maximum - 1e-6 : m_position <= 1e-6);
    if (isEnabled() && atLimit) {
        color = helper().arrowColor(palette, QPalette::Disabled, QPalette::WindowText);

    } else if (isEnabled()) {
        const StateAnimation *animation(addLine ? m_addLineAnimation : m_subLineAnimation);
        const auto highlight(helper().hoverColor(palette));
        if (animation->isRunning() && last == (addLine ? m_addLineAtEnd : m_subLineAtEnd))
            color = KColorUtils::mix(color, highlight, animation->opacity());
        else if (isButtonActive(control, last) && StyleConfigData::animationsEnabled())
            color = highlight;
    }

    // arrows are only visible if there is a mouse cursor
    if (StyleConfigData::animationsEnabled()) {
        if (m_grooveAnimation->isRunning())
            color.setAlphaF(qBound(0.0, m_grooveAnimation->opacity(), 1.0));
        else if (!m_hovered)
            return Qt::transparent;
    }
    return color;
}

void ScrollBarPanel::renderArrows(QPainter *painter, const QRect &itemRect, const bool last) const
{
    // see Style::drawScrollBarAddLineControl and Style::drawScrollBarSubLineControl
    const int buttons(last ? StyleConfigData::scrollBarAddLineButtons() : StyleConfigData::scrollBarSubLineButtons());
    if (buttons == 0)
        return;

    const StylePalette palette(this->palette());
    const QRect rect(centeredRect(buttonsRect(itemRect, last)));
    if (buttons >= 2) {
        if (m_horizontal) {
            const QSize halfSize(rect.width() / 2, rect.height());
            const QRect leftSubButton(rect.topLeft(), halfSize);
            const QRect rightSubButton(leftSubButton.topRight() + QPoint(1, 0), halfSize);
            helper().renderArrow(painter, leftSubButton, arrowColor(palette, m_mirrored ? AddLine : SubLine, last), ArrowLeft);
            helper().renderArrow(painter, rightSubButton, arrowColor(palette, m_mirrored ? SubLine : AddLine, last), ArrowRight);
        } else {
            const QSize halfSize(rect.width(), rect.height() / 2);
            const QRect topSubButton(rect.topLeft(), halfSize);
            const QRect bottomSubButton(topSubButton.bottomLeft() + QPoint(0, 1), halfSize);
            helper().renderArrow(painter, topSubButton, arrowColor(palette, SubLine, last), ArrowUp);
            helper().renderArrow(painter, bottomSubButton, arrowColor(palette, AddLine, last), ArrowDown);
        }
        return;
    }

    const QColor color(arrowColor(palette, last ? AddLine : SubLine, last));
    if (!m_horizontal)
        helper().renderArrow(painter, last ? rect.translated(0, 1) : rect, color, last ? ArrowDown : ArrowUp);
    else if (last != m_mirrored)
        helper().renderArrow(painter, rect.translated(1, 0), color, ArrowRight);
    else
        helper().renderArrow(painter, rect, color, ArrowLeft);
}

}

#include "moc_slideritems.cpp"
