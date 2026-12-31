/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "inputitems.h"

#include "darklygeometry.h"
#include "darklystateanimation.h"

#include <KColorUtils>
#include <KWindowSystem>

#include <QFontMetrics>
#include <QLibraryInfo>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QVersionNumber>

#include <cmath>

namespace Darkly
{

namespace
{

//* the wipe animation runs at a longer duration than the fade
AnimationParameters focusParameters()
{
    return StyleConfigData::lineEditFocusAnimation() == StyleConfigData::LFA_WIPE ? AnimationLongDuration : AnimationDefault;
}

//* see Style::drawFrameLineEditPrimitive
void renderLineEdit(const Helper &helper,
                    QPainter *painter,
                    const QRect &rect,
                    const StylePalette &palette,
                    const bool hasFocus,
                    const bool enabled,
                    const StateAnimation *focusAnimation)
{
    helper.renderLineEdit(painter,
                          rect,
                          palette,
                          palette.color(QPalette::Base),
                          palette.color(QPalette::Highlight),
                          hasFocus,
                          enabled,
                          focusAnimation->isRunning() ? AnimationFocus : AnimationNone,
                          focusAnimation->opacity());
}

//* frameless editors, and those that are too small for a frame
//* make sure there is enough room to render the frame
bool hasLineEditFrame(const QRect &rect, const QFont &font)
{
    return rect.height() >= 2 * Metrics::LineEdit_FrameWidth + QFontMetrics(font).height();
}

void renderFlatLineEdit(QPainter *painter, const QRect &rect, const StylePalette &palette)
{
    painter->setPen(Qt::NoPen);
    painter->setBrush(palette.color(QPalette::Base));
    painter->drawRect(rect);
}

}

//______________________________________________________________
LineEditFrame::LineEditFrame(QQuickItem *parent)
    : PaintedItem(parent)
    , m_focusAnimation(createAnimation())
{
}

void LineEditFrame::updateAnimations()
{
    m_focusAnimation->updateState(isEnabled() && m_focused, focusParameters());
}

std::optional<QMargins> LineEditFrame::stretchMargins() const
{
    // the wipe animation is different everywhere
    if (m_focusAnimation->isRunning() && StyleConfigData::lineEditFocusAnimation() == StyleConfigData::LFA_WIPE) {
        return std::nullopt;
    }

    const int margin(StyleConfigData::cornerRadius() + 2 * Metrics::LineEdit_FrameWidth);
    return QMargins(margin, margin, margin, margin);
}

void LineEditFrame::paint(QPainter *painter, const QRect &rect)
{
    const StylePalette palette(this->palette());
    if (hasLineEditFrame(rect, m_font)) {
        renderLineEdit(helper(), painter, rect, palette, isEnabled() && m_focused, isEnabled(), m_focusAnimation);
    } else {
        renderFlatLineEdit(painter, rect, palette);
    }
}

//______________________________________________________________
void SelectionPanel::paint(QPainter *painter, const QRect &rect)
{
    // see QTextLayout::draw
    QPainterPath region;
    region.addRect(rect);
    painter->setPen(Qt::NoPen);
    painter->setBrush(m_color);
    painter->drawPath(region);
}

//______________________________________________________________
bool TextCursor::isInverted() const
{
    if (!m_inverted || !window() || window()->color().alpha() < 255)
        return false;

    // Not possible with an alpha channel. With X11, the images of QtWidgets always have one
    static const bool checksAlphaChannel(QLibraryInfo::version() >= QVersionNumber(6, 12));
    return !checksAlphaChannel || !KWindowSystem::isPlatformX11();
}

void TextCursor::paint(QPainter *painter, const QRect &)
{
    const auto invert = [](const QColor &color) {
        return QColor(255 - color.red(), 255 - color.green(), 255 - color.blue());
    };
    const bool inverted(isInverted());
    const QColor color(inverted ? invert(m_backgroundColor) : m_textColor);

    // the height of the line is rounded up, and it includes the leading
    QRectF rect(m_rectangle);
    const QFontMetricsF metrics(m_font);
    const qreal height(metrics.ascent() + metrics.descent());
    if (qRound(rect.height()) == qCeil(height) || qRound(rect.height()) == qCeil(height + qMax(0.0, metrics.leading())))
        rect.setHeight(height);

    // see QTextLayout::drawCursor
    const qreal scale(painter->deviceTransform().m11());
    if (std::trunc(scale) == scale) {
        painter->fillRect(rect, color);

    } else {
        QPen pen(color, qRound(rect.width() * scale), Qt::SolidLine, Qt::FlatCap);
        pen.setCosmetic(true);
        painter->setPen(pen);
        const qreal center(rect.left() + rect.width() / 2);
        painter->drawLine(QPointF(center, rect.top()), QPointF(center, qCeil(rect.bottom())));
    }

    if (inverted && !m_selection.isEmpty()) {
        // the background of the text, see QTextLayout::draw
        QPainterPath region;
        region.addRect(m_selection.toAlignedRect());
        painter->setCompositionMode(QPainter::CompositionMode_SourceAtop);
        painter->setPen(Qt::NoPen);
        painter->setBrush(invert(m_selectionColor));
        painter->drawPath(region);
    }
}

//______________________________________________________________
ComboBoxPanel::ComboBoxPanel(QQuickItem *parent)
    : LabeledItem(parent)
    , m_hoverAnimation(createAnimation())
    , m_focusAnimation(createAnimation())
    , m_arrowAnimation(createAnimation())
{
}

void ComboBoxPanel::updateAnimations()
{
    LabeledItem::updateAnimations();

    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    if (m_editable) {
        m_focusAnimation->updateState(enabled && m_focused, focusParameters());
        m_arrowAnimation->updateState(mouseOver && m_arrowHovered);
    } else {
        // hover takes precedence over focus
        m_hoverAnimation->updateState(mouseOver);
        m_focusAnimation->updateState(enabled && (m_focused || m_sunken) && !mouseOver);
    }
}

QPalette::ColorRole ComboBoxPanel::textRole() const
{
    // see Style::drawComboBoxLabelControl
    if (m_editable) {
        return QPalette::Text;
    }

    const bool enabled(isEnabled());
    const bool sunken(m_on || m_sunken);
    if (m_flat) {
        const bool hasFocus(enabled && !m_hovered && m_focused);
        return hasFocus && sunken ? QPalette::HighlightedText : QPalette::WindowText;
    }
    return m_focused || sunken ? QPalette::HighlightedText : QPalette::ButtonText;
}

QIcon::Mode ComboBoxPanel::iconMode() const
{
    if (!isEnabled())
        return QIcon::Disabled;
    if (!m_editable && !m_flat && m_focused && !m_hovered)
        return QIcon::Selected;
    return !m_editable && m_flat && m_hovered ? QIcon::Active : QIcon::Normal;
}

void ComboBoxPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawComboBoxComplexControl
    const StylePalette palette(this->palette());
    const bool enabled(isEnabled());
    const bool mouseOver(enabled && m_hovered);
    const bool hasFocus(enabled && (m_focused || m_sunken));
    const bool sunken(m_on || m_sunken);
    bool flat(m_flat);

    painter->save();
    if (m_editable) {
        flat |= (rect.height() <= 2 * Metrics::Frame_FrameWidth + Metrics::MenuButton_IndicatorWidth);
        if (flat || !hasLineEditFrame(rect, m_font)) {
            renderFlatLineEdit(painter, rect, palette);
        } else {
            renderLineEdit(helper(), painter, rect, palette, enabled && m_focused, enabled, m_focusAnimation);
        }

    } else {
        AnimationMode mode(AnimationNone);
        qreal opacity(OpacityInvalid);
        if (m_hoverAnimation->isRunning()) {
            mode = AnimationHover;
            opacity = m_hoverAnimation->opacity();
        } else if (m_focusAnimation->isRunning()) {
            mode = AnimationFocus;
            opacity = m_focusAnimation->opacity();
        }

        if (flat) {
            const auto color(helper().toolButtonColor(palette, mouseOver, hasFocus, sunken, opacity, mode));
            helper().renderToolButtonFrame(painter, rect, color, sunken);

        } else {
            const auto background(helper().buttonBackgroundColor(palette, mouseOver, hasFocus, false, opacity, mode));
            helper().renderButtonFrame(painter, rect, background, palette, hasFocus, sunken, mouseOver, enabled);
        }
    }
    painter->restore();

    // arrow color
    QColor arrowColor;
    if (m_editable) {
        if (m_empty || !enabled) {
            arrowColor = palette.color(QPalette::Disabled, QPalette::Text);
        } else {
            // combo box arrow should use focusColor (dark) when hovered
            const auto normal(helper().arrowColor(palette, QPalette::WindowText));
            const auto hover(helper().focusColor(palette));
            if (m_arrowAnimation->isRunning())
                arrowColor = KColorUtils::mix(normal, hover, m_arrowAnimation->opacity());
            else if (mouseOver && m_arrowHovered)
                arrowColor = hover;
            else
                arrowColor = normal;
        }

    } else if (flat) {
        if (m_empty || !enabled)
            arrowColor = helper().arrowColor(palette, QPalette::Disabled, QPalette::WindowText);
        else if (hasFocus && !mouseOver && sunken)
            arrowColor = palette.color(QPalette::HighlightedText);
        else
            arrowColor = helper().arrowColor(palette, QPalette::WindowText);

    } else if (m_empty || !enabled)
        arrowColor = helper().arrowColor(palette, QPalette::Disabled, QPalette::ButtonText);
    else if (hasFocus || m_on)
        arrowColor = palette.color(QPalette::HighlightedText);
    else
        arrowColor = helper().arrowColor(palette, QPalette::ButtonText);

    // see Style::comboBoxSubControlRect
    const QRect contentsRect(m_editable && m_flat ? rect : insideMargin(rect, Metrics::Frame_FrameWidth));
    QRect arrowRect(contentsRect.right() - Metrics::MenuButton_IndicatorWidth + 1,
                    contentsRect.top(),
                    Metrics::MenuButton_IndicatorWidth,
                    contentsRect.height());
    arrowRect = centerRect(arrowRect, Metrics::MenuButton_IndicatorWidth, Metrics::MenuButton_IndicatorWidth);
    arrowRect = visualRect(rect, arrowRect);

    // translate for non editable, non flat, sunken comboboxes
    if (sunken && !flat && !m_editable)
        arrowRect.translate(1, 1);

    arrowRect.translate(-3, 0);
    helper().renderArrow(painter, arrowRect, arrowColor, ArrowDown);
}

//______________________________________________________________
SpinBoxPanel::SpinBoxPanel(QQuickItem *parent)
    : PaintedItem(parent)
    , m_focusAnimation(createAnimation())
    , m_upAnimation(createAnimation())
    , m_downAnimation(createAnimation())
{
    connect(this, &PaintedItem::stateChanged, this, &SpinBoxPanel::geometryChanged);
}

void SpinBoxPanel::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    PaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        Q_EMIT geometryChanged();
    }
}

QRect SpinBoxPanel::upRect() const
{
    return arrowRect(QRect(0, 0, qRound(width()), qRound(height())), true);
}

QRect SpinBoxPanel::downRect() const
{
    return arrowRect(QRect(0, 0, qRound(width()), qRound(height())), false);
}

QRect SpinBoxPanel::arrowRect(QRect rect, const bool up) const
{
    // see Style::spinBoxSubControlRect
    const QRect bounds(rect);
    if (!m_flat && rect.height() >= 2 * Metrics::Frame_FrameWidth + Metrics::SpinBox_ArrowButtonWidth)
        rect = insideMargin(rect, Metrics::Frame_FrameWidth);

    QRect arrowRect(rect.right() - Metrics::SpinBox_ArrowButtonWidth + 1, rect.top(), Metrics::SpinBox_ArrowButtonWidth, rect.height());

    const int arrowHeight(qMin(rect.height(), int(Metrics::SpinBox_ArrowButtonWidth)));
    arrowRect = centerRect(arrowRect, Metrics::SpinBox_ArrowButtonWidth, arrowHeight);
    arrowRect.setHeight(arrowHeight / 2);
    if (!up)
        arrowRect.translate(0, arrowHeight / 2);

    return visualRect(bounds, arrowRect);
}

void SpinBoxPanel::updateAnimations()
{
    const bool enabled(isEnabled());
    m_focusAnimation->updateState(enabled && m_focused, focusParameters());
    m_upAnimation->updateState(enabled && m_hovered && m_upEnabled && m_upHovered, AnimationInQuint);
    m_downAnimation->updateState(enabled && m_hovered && m_downEnabled && m_downHovered, AnimationInQuint);
}

void SpinBoxPanel::paint(QPainter *painter, const QRect &rect)
{
    // see Style::drawSpinBoxComplexControl
    const StylePalette palette(this->palette());
    const bool flat(m_flat || rect.height() < 2 * Metrics::Frame_FrameWidth + Metrics::SpinBox_ArrowButtonWidth);
    if (flat || !hasLineEditFrame(rect, m_font)) {
        renderFlatLineEdit(painter, rect, palette);
    } else {
        painter->save();
        renderLineEdit(helper(), painter, rect, palette, isEnabled() && m_focused, isEnabled(), m_focusAnimation);
        painter->restore();
    }

    renderArrow(painter, rect, true);
    renderArrow(painter, rect, false);
}

void SpinBoxPanel::renderArrow(QPainter *painter, const QRect &rect, const bool up) const
{
    // see Style::renderSpinBoxArrow
    const StylePalette palette(this->palette());
    const bool atLimit(!(up ? m_upEnabled : m_downEnabled));
    const bool enabled(isEnabled() && !atLimit);
    const bool hovered(enabled && m_hovered && (up ? m_upHovered : m_downHovered));
    const StateAnimation *animation(up ? m_upAnimation : m_downAnimation);

    auto color = helper().arrowColor(palette, QPalette::Text);
    if (enabled && animation->isRunning()) {
        color = KColorUtils::mix(color, helper().hoverColor(palette), animation->opacity());
    } else if (hovered) {
        // use focusColor (dark) as mouseover color
        color = helper().focusColor(palette);
    } else if (atLimit) {
        color = helper().arrowColor(palette, QPalette::Disabled, QPalette::Text);
    }

    helper().renderArrow(painter, arrowRect(rect, up), color, up ? ArrowUp : ArrowDown);
}

}

#include "moc_inputitems.cpp"
