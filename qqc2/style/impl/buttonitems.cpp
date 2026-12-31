/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "buttonitems.h"

#include "darklygeometry.h"
#include "darklystateanimation.h"
#include "windowitems.h"

#include <KColorUtils>

#include <QPainter>

namespace Darkly
{

//______________________________________________________________
QColor LabeledItem::textColor() const
{
    return palette().color(textRole());
}

QIcon::Mode LabeledItem::iconMode() const
{
    if (!isEnabled())
        return QIcon::Disabled;
    return textRole() == QPalette::HighlightedText ? QIcon::Selected : QIcon::Normal;
}

void LabeledItem::updateAnimations()
{
    const QColor color(textColor());
    const QIcon::Mode mode(iconMode());
    if (m_textColor != color || m_iconMode != mode) {
        m_textColor = color;
        m_iconMode = mode;
        Q_EMIT labelChanged();
    }
}

//______________________________________________________________
ButtonPanel::ButtonPanel(QQuickItem *parent)
    : LabeledItem(parent)
    , m_pressAnimation(createAnimation())
{
}

void ButtonPanel::updateAnimations()
{
    LabeledItem::updateAnimations();
    m_pressAnimation->updateState(m_on || m_sunken, AnimationForwardOnly | AnimationLongDuration);
}

QPalette::ColorRole ButtonPanel::textRole() const
{
    // see Style::drawPushButtonLabelControl
    const bool hasFocus(isEnabled() && m_focused);
    if (m_flat) {
        return hasFocus && (m_on || m_sunken) ? QPalette::HighlightedText : QPalette::WindowText;
    }
    return hasFocus || m_on ? QPalette::HighlightedText : QPalette::ButtonText;
}

QIcon::Mode ButtonPanel::iconMode() const
{
    if (!isEnabled())
        return QIcon::Disabled;
    if (!m_flat && m_focused)
        return QIcon::Selected;
    return m_flat && m_hovered ? QIcon::Active : QIcon::Normal;
}

std::optional<PaintedItem::Cutout> ButtonPanel::cutout() const
{
    const WindowSurface *surface = m_floating && !m_flat ? WindowSurface::of(window()) : nullptr;
    const QColor color(surface ? surface->visibleColor() : QColor());
    if (!color.isValid() || palette().color(QPalette::Button).alpha() == 255) {
        return std::nullopt;
    }

    // see Helper::renderButtonFrame
    const Helper::RadiusOverride radiusOverride(helper(), m_radius);
    const qreal radius(helper().frameRadius() - qreal(Metrics::Frame_FrameWidth));
    return Cutout{color, {radius, radius, radius, radius}, Metrics::Frame_FrameWidth};
}

void ButtonPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawPanelButtonCommandPrimitive
    StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && m_focused);
    const bool sunken(m_on || m_sunken);

    const AnimationMode mode(m_pressAnimation->isRunning() ? AnimationPressed : AnimationNone);
    const qreal opacity(m_pressAnimation->opacity());

    const Helper::RadiusOverride radius(helper(), m_radius);

    if (m_flat) {
        const auto color(helper().toolButtonColor(palette, mouseOver, hasFocus, sunken, opacity, mode));
        helper().renderToolButtonFrame(painter, rect, color, sunken);

    } else {
        // update button color from palette in case button is default
        if (enabled && m_defaultButton) {
            const auto button(palette.color(QPalette::Button));
            const auto base(palette.color(QPalette::Base));
            palette.setColor(QPalette::Button, KColorUtils::mix(button, base, 0.7));
        }

        const auto background(helper().buttonBackgroundColor(palette, mouseOver, hasFocus, sunken, opacity, mode));
        helper().renderButtonFrame(painter, rect, background, palette, hasFocus, sunken, mouseOver, enabled, mode, opacity);
    }

    if (m_menuArrow) {
        auto contentsRect(insideMargin(rect, Metrics::Frame_FrameWidth));
        const QRect bounds(contentsRect);
        if (sunken && !m_flat)
            contentsRect.translate(0, 1);

        auto arrowRect(contentsRect);
        arrowRect.setLeft(contentsRect.right() - Metrics::MenuButton_IndicatorWidth + 1);
        arrowRect = centerRect(arrowRect, Metrics::MenuButton_IndicatorWidth, Metrics::MenuButton_IndicatorWidth);
        helper().renderArrow(painter, visualRect(bounds, arrowRect), helper().arrowColor(this->palette(), textRole()), ArrowDown);
    }
}

//______________________________________________________________
ToolButtonPanel::ToolButtonPanel(QQuickItem *parent)
    : LabeledItem(parent)
    , m_hoverAnimation(createAnimation())
    , m_focusAnimation(createAnimation())
{
}

void ToolButtonPanel::updateAnimations()
{
    LabeledItem::updateAnimations();

    // see Style::drawToolButtonComplexControl. Mouse over takes precedence over focus
    const bool mouseOver(isEnabled() && m_hovered);
    m_hoverAnimation->updateState(mouseOver);
    m_focusAnimation->updateState(isEnabled() && m_focused && !mouseOver);
}

bool ToolButtonPanel::hasContents() const
{
    return !m_flat || m_menuArrow || m_on || m_sunken || (isEnabled() && (m_hovered || m_focused)) || m_hoverAnimation->isRunning()
        || m_focusAnimation->isRunning();
}

QPalette::ColorRole ToolButtonPanel::textRole() const
{
    // see Style::drawToolButtonLabelControl
    const bool enabled(isEnabled());
    const bool sunken(m_on || m_sunken);
    const bool mouseOver(enabled && m_hovered);
    if (m_flat) {
        const bool hasFocus(enabled && !mouseOver && m_focused);
        return ((hasFocus && sunken) || m_sunken) && !mouseOver ? QPalette::HighlightedText : QPalette::WindowText;
    }

    const bool hasFocus(enabled && !mouseOver && (m_focused || m_sunken));
    return hasFocus || sunken ? QPalette::HighlightedText : QPalette::ButtonText;
}

QIcon::Mode ToolButtonPanel::iconMode() const
{
    if (!isEnabled())
        return QIcon::Disabled;
    if (!m_flat)
        return (m_focused && !m_hovered) || m_on || m_sunken ? QIcon::Selected : QIcon::Normal;
    if (m_hovered)
        return QIcon::Active;
    return m_sunken ? QIcon::Selected : QIcon::Normal;
}

void ToolButtonPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawPanelButtonToolPrimitive
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool sunken(m_on || m_sunken);
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && (m_focused || m_sunken));

    AnimationMode mode(AnimationNone);
    qreal opacity(OpacityInvalid);
    if (m_hoverAnimation->isRunning()) {
        mode = AnimationHover;
        opacity = m_hoverAnimation->opacity();
    } else if (m_focusAnimation->isRunning()) {
        mode = AnimationFocus;
        opacity = m_focusAnimation->opacity();
    }

    if (m_flat) {
        const auto color(helper().toolButtonColor(palette, mouseOver, hasFocus, sunken, opacity, mode));
        helper().renderToolButtonFrame(painter, rect, color, sunken);

    } else {
        const auto background(helper().buttonBackgroundColor(palette, mouseOver, hasFocus, sunken, opacity, mode));
        helper().renderButtonFrame(painter, rect, background, palette, hasFocus, sunken, mouseOver, enabled);
    }

    if (m_menuArrow) {
        // see Style::toolButtonSubControlRect and Style::drawIndicatorArrowPrimitive
        constexpr int width(Metrics::MenuButton_IndicatorWidth);
        QRect arrowRect(visualRect(rect, QRect(rect.right() - width + 1, rect.bottom() - width + 1, width, width)));
        if (sunken && !m_flat)
            arrowRect.translate(1, 1);

        QColor color;
        if (sunken && !(m_flat && mouseOver))
            color = palette.color(QPalette::HighlightedText);
        else if (!m_flat && hasFocus && !mouseOver)
            color = palette.color(QPalette::HighlightedText);
        else
            color = helper().arrowColor(palette, m_flat ? QPalette::WindowText : QPalette::ButtonText);
        helper().renderArrow(painter, arrowRect.adjusted(-3, 0, -3, 0), color, ArrowDown_Small);
    }
}

//______________________________________________________________
void IndicatorItem::setBounds(QQuickItem *bounds)
{
    if (m_bounds == bounds)
        return;

    if (m_bounds)
        disconnect(m_bounds, nullptr, this, nullptr);
    m_bounds = bounds;
    if (m_bounds) {
        connect(m_bounds, &QQuickItem::widthChanged, this, &PaintedItem::stateChanged);
        connect(m_bounds, &QQuickItem::heightChanged, this, &PaintedItem::stateChanged);
    }
    Q_EMIT boundsChanged();
    Q_EMIT stateChanged();
}

QMargins IndicatorItem::paintMargins() const
{
    if (!m_bounds)
        return QMargins();

    const auto margin = [](const qreal distance) {
        // there is nothing further away than that
        constexpr int maximum(8);
        return qBound(0, qRound(distance), maximum);
    };
    const QRectF bounds(mapRectFromItem(m_bounds, QRectF(0, 0, m_bounds->width(), m_bounds->height())));
    return QMargins(margin(-bounds.left()), margin(-bounds.top()), margin(bounds.right() - width()), margin(bounds.bottom() - height()));
}

//______________________________________________________________
CheckBoxIndicator::CheckBoxIndicator(QQuickItem *parent)
    : IndicatorItem(parent)
    , m_checkAnimation(createAnimation())
{
    setImplicitSize(Metrics::CheckBox_Size, Metrics::CheckBox_Size);
}

void CheckBoxIndicator::updateAnimations()
{
    if (!m_inMenu) {
        m_checkAnimation->updateState(m_checkState != Qt::Unchecked);
    }
}

void CheckBoxIndicator::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawIndicatorCheckBoxPrimitive
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool sunken(enabled && m_sunken);

    CheckBoxState checkBoxState(CheckOff);
    if (m_checkState == Qt::PartiallyChecked)
        checkBoxState = CheckPartial;
    else if (m_checkState == Qt::Checked)
        checkBoxState = CheckOn;

    if (m_inMenu) {
        helper().renderCheckBox(painter, rect, palette(), true, sunken, mouseOver || sunken, checkBoxState);
        return;
    }

    // Only needed for checking, everything disappears together when unchecking. This looks finished after half of the time,
    // so checking has to be faster than the duration of the animation as well. It is halfway between the two
    const qreal progress(checkBoxState == CheckOff ? OpacityInvalid : 1.45 * m_checkAnimation->progress());
    const bool finished(StyleConfigData::useNewCheckBox() && progress >= 1);
    if (m_checkAnimation->isRunning() && !finished)
        checkBoxState = CheckAnimated;

    helper().renderCheckBox(painter, rect, palette(), false, sunken, mouseOver, checkBoxState, m_checkAnimation->opacity(), progress);
}

//______________________________________________________________
RadioButtonIndicator::RadioButtonIndicator(QQuickItem *parent)
    : IndicatorItem(parent)
    , m_checkAnimation(createAnimation())
{
    setImplicitSize(Metrics::CheckBox_Size, Metrics::CheckBox_Size);
}

void RadioButtonIndicator::updateAnimations()
{
    if (!m_inMenu) {
        m_checkAnimation->updateState(m_on, AnimationOutBack);
    }
}

void RadioButtonIndicator::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawIndicatorRadioButtonPrimitive
    const bool mouseOver(isEnabled() && m_hovered);
    const bool sunken(m_sunken);

    RadioButtonState radioButtonState(m_on ? RadioOn : RadioOff);
    if (m_inMenu) {
        helper().renderRadioButton(painter, rect, palette(), mouseOver || sunken, sunken, radioButtonState, true);
        return;
    }

    if (m_checkAnimation->isRunning())
        radioButtonState = RadioAnimated;

    StylePalette palette(this->palette());
    if (!isEnabled()) {
        // The color of a disabled button is almost the same as the one of the window, so that a radio button would be hard to see. This is
        // different from QtWidgets
        const QColor button(StyleManager::self()->palette(QPalette::Active).color(QPalette::Button));
        const QColor background(KColorUtils::mix(palette.color(QPalette::Window), button, 0.6));
        palette.setColor(QPalette::Disabled, QPalette::Button, background);
        palette.setColor(QPalette::Disabled, QPalette::Highlight, background);
    }

    helper().renderRadioButton(painter, rect, palette, mouseOver, sunken, radioButtonState, false, m_checkAnimation->opacity());
}

//______________________________________________________________
SwitchIndicatorPanel::SwitchIndicatorPanel(QQuickItem *parent)
    : IndicatorItem(parent)
    , m_checkAnimation(createAnimation())
{
    // The handle is as large as the indicator of a checkbox, and there is the same margin around of it. It moves by less than its own size,
    // so that the switch does not become a long bar
    constexpr int travel(12);
    setImplicitSize(Metrics::CheckBox_Size + travel, Metrics::CheckBox_Size);
}

qreal SwitchIndicatorPanel::handlePosition() const
{
    if (m_dragPosition >= 0) {
        // the cursor is in the center of the handle
        constexpr qreal handleSize(Metrics::CheckBox_Size);
        return qBound(0.0, (m_dragPosition * width() - handleSize / 2) / qMax(1.0, width() - handleSize), 1.0);
    }

    if (m_checkAnimation->isRunning()) {
        const qreal opacity(qBound(0.0, m_checkAnimation->opacity(), 1.0));
        return m_on ? m_startPosition + (1 - m_startPosition) * opacity : m_startPosition * opacity;
    }
    return m_on ? 1 : 0;
}

void SwitchIndicatorPanel::updateAnimations()
{
    const bool dragged(m_dragPosition >= 0);
    const bool released(m_dragged && !dragged);
    if (released) {
        // move it to the end that is closer, even if the state is still the same
        m_checkAnimation->reset();
        m_checkAnimation->updateState(!m_on);
    }
    if (m_checkAnimation->updateState(m_on) && !released)
        m_startPosition = m_on ? 0 : 1;

    m_dragged = dragged;
    if (dragged)
        m_startPosition = handlePosition();
}

// whether something with the first color is hard to see on top of the second one
static bool isSimilar(const QColor &first, const QColor &second)
{
    const int red(first.red() - second.red());
    const int green(first.green() - second.green());
    const int blue(first.blue() - second.blue());
    constexpr int threshold(40);
    return red * red + green * green + blue * blue < threshold * threshold;
}

static constexpr qreal minimumContrast = 1.35;

/**
 * The gray between the colors of a window and its text that is the closest one to the given amount, but can still be seen next to all other
 * colors. This works with any color scheme and accent color
 */
static QColor visibleGray(const StylePalette &palette, const qreal amount, const std::initializer_list<QColor> &others)
{
    QColor window(palette.color(QPalette::Window));
    window.setAlpha(255);

    QColor result;
    qreal bestContrast(0);
    for (qreal difference = 0; difference <= 1; difference += 0.02) {
        for (const qreal current : {amount - difference, amount + difference}) {
            if (current < 0 || current > 1) {
                continue;
            }
            const QColor color(KColorUtils::mix(window, palette.color(QPalette::WindowText), current));
            qreal contrast(minimumContrast);
            for (const QColor &other : others) {
                contrast = qMin(contrast, KColorUtils::contrastRatio(color, other));
            }
            if (contrast >= minimumContrast) {
                return color;
            }
            if (contrast > bestContrast) {
                bestContrast = contrast;
                result = color;
            }
        }
    }
    return result;
}

SwitchIndicatorPanel::Colors SwitchIndicatorPanel::colors() const
{
    const StylePalette palette(this->palette());
    const StylePalette activePalette(this->palette(QPalette::Active));
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && m_focused);

    const QColor text(activePalette.color(QPalette::WindowText));
    const QColor accent(activePalette.color(QPalette::Highlight));
    Colors colors;
    colors.handle = activePalette.color(QPalette::Button).lighter(110);

    const bool hasBackground(m_backgroundColor.isValid() && m_backgroundColor.alphaF() > 0.5);
    if (hasBackground && isSimilar(accent, m_backgroundColor)) {
        // A selected row has the color that the groove usually has. It gets another shade of it, and is gray if the switch is off
        const bool darkTheme(helper().isDarkTheme(activePalette));
        colors.handle.setAlpha(255);
        if (enabled) {
            colors.on = darkTheme ? KColorUtils::mix(m_backgroundColor, Qt::black, 0.4) : KColorUtils::mix(m_backgroundColor, colors.handle, 0.7);
            // very dark or very bright accent colors
            for (qreal amount = 0.4; amount < 0.9 && KColorUtils::contrastRatio(colors.on, m_backgroundColor) < minimumContrast; amount += 0.05)
                colors.on = KColorUtils::mix(m_backgroundColor, Qt::black, amount);
            colors.off = visibleGray(activePalette, 0.4, {m_backgroundColor, colors.on});
        } else {
            colors.on = visibleGray(activePalette, darkTheme ? 0.25 : 0.2, {m_backgroundColor});
            colors.off = visibleGray(activePalette, 0.4, {m_backgroundColor, colors.on});
            colors.handle = visibleGray(activePalette, darkTheme ? 0.3 : 0.1, {m_backgroundColor});
        }
        if (hasFocus)
            colors.handle = text;

    } else {
        colors.on = palette.color(QPalette::Highlight);
        colors.off = helper().alphaColor(text, 0.1);
        if (!enabled) {
            // it would be almost invisible with the colors of disabled controls
            colors.on = helper().alphaColor(text, 0.2);
            colors.handle = KColorUtils::mix(activePalette.color(QPalette::Window), colors.handle, 0.6);
        } else if (isSimilar(colors.on, hasBackground ? m_backgroundColor : palette.color(QPalette::Window))) {
            // the accent color of inactive windows can be the same as the one of their background
            colors.on = helper().alphaColor(text, 0.3);
        }
        if (hasFocus)
            colors.handle = accent.lighter(105);
    }

    // same as a checkbox
    if (mouseOver && !hasFocus)
        colors.handle = colors.handle.lighter(110);
    return colors;
}

void SwitchIndicatorPanel::paint(QPainter *painter, const QRect &rect)
{
    // see SliderPanel::paint for the handle
    const Colors colors(this->colors());

    constexpr int margin(Metrics::Frame_FrameWidth - 1);
    const QRect frameRect(rect.adjusted(margin, margin, -margin, -margin));
    const int handleSize(frameRect.height());
    const qreal position(handlePosition());
    const qreal offset((m_mirrored ? 1 - position : position) * (frameRect.width() - handleSize));

    // Groove. There are two parts, and both of them end below of the handle. It is thicker than the one of a slider, and would be a lot
    // brighter than the indicator of a checkbox with the same color
    constexpr int thickness(2 * Metrics::Slider_GrooveThickness);
    const QRectF grooveRect(centerRect(frameRect, frameRect.width() - 2, thickness));
    const qreal center(frameRect.left() + offset + handleSize / 2.0);
    const auto renderGroove = [&](const qreal left, const qreal right, const QColor &color) {
        painter->setBrush(color);
        painter->drawRoundedRect(QRectF(QPointF(left, grooveRect.top()), QPointF(right, grooveRect.bottom())), thickness / 2, thickness / 2);
    };
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    renderGroove(grooveRect.left(), center, m_mirrored ? colors.off : colors.on);
    renderGroove(center, grooveRect.right(), m_mirrored ? colors.on : colors.off);

    // handle, there is a margin of three pixels around of it
    painter->translate(offset, 0);
    const QRect handleRect(frameRect.left() - 3, frameRect.top() - 3, handleSize + 6, handleSize + 6);
    if (colors.handle.alpha() < 255) {
        // the groove must not be visible through the handle, and there is nothing else below of it
        painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
        painter->setBrush(Qt::black);
        painter->drawEllipse(handleRect.adjusted(3, 3, -3, -3));
        painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
    }
    helper().renderSliderHandle(painter, handleRect, colors.handle, palette(), isEnabled() && (m_hovered || m_focused), m_sunken, QImage());
}

//______________________________________________________________
FocusLine::FocusLine(QQuickItem *parent)
    : PaintedItem(parent)
    , m_focusAnimation(createAnimation())
{
}

void FocusLine::updateAnimations()
{
    m_focusAnimation->updateState(isEnabled() && m_focused);
}

bool FocusLine::hasContents() const
{
    return (isEnabled() && m_focused) || m_focusAnimation->isRunning();
}

void FocusLine::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawCheckBoxLabelControl
    const StylePalette palette(this->palette());
    QColor color(helper().focusColor(palette));
    if (m_focusAnimation->isRunning())
        color = helper().alphaColor(color, m_focusAnimation->opacity());

    // it is painted two pixels below of the text
    helper().renderFocusLine(painter, rect.adjusted(0, 0, 0, -2), color);
}

}

#include "moc_buttonitems.cpp"
