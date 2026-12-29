/*************************************************************************
 * Copyright (C) 2014 by Hugo Pereira Da Costa <hugo.pereira@free.fr>    *
 *                                                                       *
 * This program is free software; you can redistribute it and/or modify  *
 * it under the terms of the GNU General Public License as published by  *
 * the Free Software Foundation; either version 2 of the License, or     *
 * (at your option) any later version.                                   *
 *                                                                       *
 * This program is distributed in the hope that it will be useful,       *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of        *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the         *
 * GNU General Public License for more details.                          *
 *                                                                       *
 * You should have received a copy of the GNU General Public License     *
 * along with this program; if not, write to the                         *
 * Free Software Foundation, Inc.,                                       *
 * 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA .        *
 *************************************************************************/

#include "darklyhelper.h"

#include "darkly.h"
#include "darklypropertynames.h"

#include <KColorUtils>
#include <KIconLoader>
#include <KWindowSystem>

#include <QApplication>
#include <QEasingCurve>
#include <QPaintEngine>
#include <QPainter>
#include <QtMath>

#if __has_include(<KX11Extras>)
#include <KX11Extras>
#endif

#if DARKLY_HAVE_X11
#include <QX11Info>
#endif

#include <QDialog>
#include <algorithm>

#include <QEvent>

#include <QGraphicsBlurEffect>
#include <QGraphicsScene>
#include <QGraphicsPixmapItem>

// #include <QDebug>

namespace Darkly
{

//* contrast for arrow and treeline rendering
static const qreal arrowShade = 0.15;

//____________________________________________________________________
PaletteChangedEventFilter::PaletteChangedEventFilter(Helper *helper)
    : QObject(helper)
    , _helper(helper)
{
}

//____________________________________________________________________
bool PaletteChangedEventFilter::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() != QEvent::ApplicationPaletteChange || watched != qApp) {
        return QObject::eventFilter(watched, event);
    }
    if (!qApp->property("KDE_COLOR_SCHEME_PATH").isValid()) {
        return QObject::eventFilter(watched, event);
    }
    const auto path = qApp->property("KDE_COLOR_SCHEME_PATH").toString();
    if (!path.isEmpty()) {
        KConfig config(path, KConfig::SimpleConfig);
        KConfigGroup group(config.group(QStringLiteral("WM")));
        const QPalette palette(QApplication::palette());
        _helper->_activeTitleBarColor = group.readEntry("activeBackground", palette.color(QPalette::Active, QPalette::Highlight));
        _helper->_activeTitleBarTextColor = group.readEntry("activeForeground", palette.color(QPalette::Active, QPalette::HighlightedText));
        _helper->_inactiveTitleBarColor = group.readEntry("inactiveBackground", palette.color(QPalette::Disabled, QPalette::Highlight));
        _helper->_inactiveTitleBarTextColor = group.readEntry("inactiveForeground", palette.color(QPalette::Disabled, QPalette::HighlightedText));
    }
    return QObject::eventFilter(watched, event);
}

//____________________________________________________________________
Helper::Helper(KSharedConfig::Ptr config, QObject *parent)
    : QObject(parent)
    , _config(std::move(config))
    , _eventFilter(new PaletteChangedEventFilter(this))
{
}

//____________________________________________________________________
KSharedConfig::Ptr Helper::config() const
{
    return _config;
}

//____________________________________________________________________
void Helper::loadConfig()
{
    _viewFocusBrush = KStatefulBrush(KColorScheme::View, KColorScheme::FocusColor);
    _viewHoverBrush = KStatefulBrush(KColorScheme::View, KColorScheme::HoverColor);
    _viewNegativeTextBrush = KStatefulBrush(KColorScheme::View, KColorScheme::NegativeText);
    _windowAlternateBackgroundBrush = KStatefulBrush(KColorScheme::Window, KColorScheme::AlternateBackground);

    const QPalette palette(QApplication::palette());

    KConfig config(qApp->property("KDE_COLOR_SCHEME_PATH").toString(), KConfig::SimpleConfig);
    KConfigGroup appGroup(config.group("WM"));
    KConfigGroup globalGroup(_config->group("WM"));
    _activeTitleBarColor =
        appGroup.readEntry("activeBackground", globalGroup.readEntry("activeBackground", palette.color(QPalette::Active, QPalette::Highlight)));
    _activeTitleBarTextColor =
        appGroup.readEntry("activeForeground", globalGroup.readEntry("activeForeground", palette.color(QPalette::Active, QPalette::HighlightedText)));
    _inactiveTitleBarColor =
        appGroup.readEntry("inactiveBackground", globalGroup.readEntry("inactiveBackground", palette.color(QPalette::Disabled, QPalette::Highlight)));
    _inactiveTitleBarTextColor =
        appGroup.readEntry("inactiveForeground", globalGroup.readEntry("inactiveForeground", palette.color(QPalette::Disabled, QPalette::HighlightedText)));
}

//____________________________________________________________________
QColor Helper::frameOutlineColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.25));
    // QColor outline( palette.color( QPalette::QPalette::AlternateBase ) );

    // focus takes precedence over hover
    if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));

        if (mouseOver)
            outline = KColorUtils::mix(hover, focus, opacity);
        else
            outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focusColor(palette);

    } else if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        outline = KColorUtils::mix(outline, hover, opacity);

    } else if (mouseOver) {
        outline = hoverColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::hoverOutlineColor(const QPalette &palette) const
{
    return KColorUtils::mix(hoverColor(palette), palette.color(QPalette::WindowText), 0.15);
}

//____________________________________________________________________
QColor Helper::buttonFocusOutlineColor(const QPalette &palette) const
{
    return KColorUtils::mix(focusColor(palette), palette.color(QPalette::ButtonText), 0.15);
}

//____________________________________________________________________
QColor Helper::buttonHoverOutlineColor(const QPalette &palette) const
{
    return KColorUtils::mix(hoverColor(palette), palette.color(QPalette::ButtonText), 0.15);
}

//____________________________________________________________________
QColor Helper::sidePanelOutlineColor(const QPalette &palette) const
{
    QColor outline(qGray(palette.color(QPalette::Window).rgb()) > 150 ? QColor(0, 0, 0, 20) : QColor(0, 0, 0, 50));
    return outline;
}

//____________________________________________________________________
QColor Helper::frameBackgroundColor(const QPalette &palette, QPalette::ColorGroup group) const
{
    return KColorUtils::mix(palette.color(group, QPalette::Window), palette.color(group, QPalette::Base), 0.3);
}

//____________________________________________________________________
QColor Helper::arrowColor(const QPalette &palette, QPalette::ColorGroup group, QPalette::ColorRole role) const
{
    switch (role) {
    case QPalette::Text:
        return KColorUtils::mix(palette.color(group, QPalette::Text), palette.color(group, QPalette::Base), arrowShade);
    case QPalette::WindowText:
        return KColorUtils::mix(palette.color(group, QPalette::WindowText), palette.color(group, QPalette::Window), arrowShade);
    case QPalette::ButtonText:
        return KColorUtils::mix(palette.color(group, QPalette::ButtonText), palette.color(group, QPalette::Button), arrowShade);
    default:
        return palette.color(group, role);
    }
}

//____________________________________________________________________
QColor Helper::arrowColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(arrowColor(palette, QPalette::WindowText));
    if (mode == AnimationHover) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));
        if (hasFocus)
            outline = KColorUtils::mix(focus, hover, opacity);
        else
            outline = KColorUtils::mix(outline, hover, opacity);

    } else if (mouseOver) {
        // fix skanlite arrow color bug (mouseOver shows dark color (focusColor), not light color (hoverColor))
        outline = focusColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focusColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::buttonOutlineColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(KColorUtils::mix(palette.color(QPalette::Button), palette.color(QPalette::ButtonText), 0.3));
    if (mode == AnimationHover) {
        if (hasFocus) {
            const QColor focus(buttonFocusOutlineColor(palette));
            const QColor hover(buttonHoverOutlineColor(palette));
            outline = KColorUtils::mix(focus, hover, opacity);

        } else {
            const QColor hover(hoverColor(palette));
            outline = KColorUtils::mix(outline, hover, opacity);
        }

    } else if (mouseOver) {
        if (hasFocus)
            outline = buttonHoverOutlineColor(palette);
        else
            outline = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(buttonFocusOutlineColor(palette));
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = buttonFocusOutlineColor(palette);
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::buttonBackgroundColor(const QPalette &palette, bool mouseOver, bool hasFocus, bool sunken, qreal opacity, AnimationMode mode) const
{
    QColor background(sunken ? KColorUtils::mix(palette.color(QPalette::Button), palette.color(QPalette::ButtonText), 0.2) : palette.color(QPalette::Button));

    if (mode == AnimationHover) {
        const QColor focus(focusColor(palette));
        const QColor hover(focusColor(palette).lighter(115));
        if (hasFocus)
            background = KColorUtils::mix(focus, hover, opacity);

    } else if (mouseOver && hasFocus) {
        background = focusColor(palette).lighter(115);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        background = KColorUtils::mix(background, focus, opacity);

    } else if (hasFocus) {
        background = focusColor(palette);
    }

    return background;
}

//____________________________________________________________________
QColor Helper::toolButtonColor(const QPalette &palette, bool mouseOver, bool hasFocus, bool sunken, qreal opacity, AnimationMode mode) const
{
    QColor outline;
    const QColor hoverColor = alphaColor(palette.color(QPalette::WindowText), 0.1);
    const QColor focusColor(this->focusColor(palette));
    const QColor sunkenColor = alphaColor(palette.color(QPalette::WindowText), 0.2);

    // hover takes precedence over focus
    if (mode == AnimationHover) {
        if (hasFocus)
            outline = KColorUtils::mix(focusColor, hoverColor, opacity);
        else if (sunken)
            outline = sunkenColor;
        else
            outline = alphaColor(hoverColor, opacity);

    } else if (mouseOver) {
        outline = hoverColor;

    } else if (mode == AnimationFocus) {
        if (sunken)
            outline = KColorUtils::mix(sunkenColor, focusColor, opacity);
        else
            outline = alphaColor(focusColor, opacity);

    } else if (hasFocus) {
        outline = focusColor;

    } else if (sunken) {
        outline = sunkenColor;
    }

    return outline;
}

//____________________________________________________________________
QColor Helper::sliderOutlineColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor outline(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.4));

    // hover takes precedence over focus
    if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        const QColor focus(focusColor(palette));
        if (hasFocus)
            outline = KColorUtils::mix(focus, hover, opacity);
        else
            outline = KColorUtils::mix(outline, hover, opacity);

    } else if (mouseOver) {
        outline = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        outline = KColorUtils::mix(outline, focus, opacity);

    } else if (hasFocus) {
        outline = focusColor(palette);
    }

    if (hasFocus || mouseOver)
        outline = shineColor(palette);
    else
        outline = QColor();
    return outline;
}

//____________________________________________________________________
QColor Helper::scrollBarHandleColor(const QPalette &palette, bool mouseOver, bool hasFocus, qreal opacity, AnimationMode mode) const
{
    QColor color(alphaColor(palette.color(QPalette::WindowText), 0.5));

    // hover takes precedence over focus
    if (mode == AnimationHover) {
        const QColor hover(hoverColor(palette));
        const QColor focus(focusColor(palette));
        if (hasFocus)
            color = KColorUtils::mix(focus, hover, opacity);
        else
            color = KColorUtils::mix(color, hover, opacity);

    } else if (mouseOver) {
        color = hoverColor(palette);

    } else if (mode == AnimationFocus) {
        const QColor focus(focusColor(palette));
        color = KColorUtils::mix(color, focus, opacity);

    } else if (hasFocus) {
        color = focusColor(palette);
    }

    return color;
}

//______________________________________________________________________________
QColor Helper::checkBoxIndicatorColor(const QPalette &palette, bool mouseOver, bool active, qreal opacity, AnimationMode mode) const
{
    QColor color(KColorUtils::mix(palette.color(QPalette::Window), palette.color(QPalette::WindowText), 0.6));
    if (mode == AnimationHover) {
        const QColor focus(focusColor(palette));
        const QColor hover(hoverColor(palette));
        if (active)
            color = KColorUtils::mix(focus, hover, opacity);
        else
            color = KColorUtils::mix(color, hover, opacity);

    } else if (mouseOver) {
        color = hoverColor(palette);

    } else if (active) {
        color = focusColor(palette);
    }

    return color;
}

//______________________________________________________________________________
QColor Helper::separatorColor(const QPalette &palette) const
{
    return textTintColor(palette, 16);
}

//______________________________________________________________________________
QColor Helper::textTintColor(const QPalette &palette, int alpha) const
{
    QColor color(palette.color(QPalette::WindowText));
    color.setAlpha(alpha);
    return color;
}

//______________________________________________________________________________
QColor Helper::shineColor(const QPalette &palette) const
{
    return isDarkTheme(palette) ? textTintColor(palette, 30) : QColor(255, 255, 255, 30);
}

//______________________________________________________________________________
QPalette Helper::disabledPalette(const QPalette &source, qreal ratio) const
{
    QPalette copy(source);

    const QList<QPalette::ColorRole> roles =
        {QPalette::Window, QPalette::Highlight, QPalette::WindowText, QPalette::ButtonText, QPalette::Text, QPalette::Button};
    foreach (const QPalette::ColorRole &role, roles) {
        copy.setColor(role, KColorUtils::mix(source.color(QPalette::Active, role), source.color(QPalette::Disabled, role), 1.0 - ratio));
    }

    return copy;
}

//______________________________________________________________________________
void Helper::keepTranslucent(QPalette &palette) const
{
    // KDE's color schemes have effects for disabled widgets and inactive windows. They mix an opaque color into all others,
    // which makes these opaque as well
    for (const auto group : {QPalette::Disabled, QPalette::Inactive}) {
        for (const auto role : {QPalette::Window, QPalette::Base, QPalette::AlternateBase, QPalette::Button}) {
            const int alpha(palette.color(QPalette::Active, role).alpha());
            QColor color(palette.color(group, role));
            if (color.alpha() > alpha) {
                color.setAlpha(alpha);
                palette.setColor(group, role, color);
            }
        }
    }
}

//____________________________________________________________________
QColor Helper::alphaColor(QColor color, qreal alpha) const
{
    if (alpha >= 0 && alpha < 1.0) {
        color.setAlphaF(alpha * color.alphaF());
    }
    return color;
}

//______________________________________________________________________________
void Helper::renderDebugFrame(QPainter *painter, const QRect &rect) const
{
    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(Qt::red);
    painter->drawRect(strokedRect(rect));
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderFocusLine(QPainter *painter, const QRect &rect, const QColor &color) const
{
    if (!color.isValid())
        return;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(color);

    painter->translate(0, 2);
    painter->drawLine(rect.bottomLeft(), rect.bottomRight());
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderFrame(QPainter *painter, const QRect &rect, const QColor &color, const bool enabled, const bool isWindow) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    // QRectF frameRect( rect.adjusted( 1, 1, -1, -1 ) );
    QRectF frameRect(this->frameRect(rect, isWindow));
    // QRectF frameRect(rect);
    const QRectF backgroundRect(frameRect.adjusted(-1, -1, 1, 1));
    qreal radius(frameRadius(PenWidth::NoPen, -1));
    painter->setPen(Qt::NoPen);

    if (enabled) {
        /*if( isDarkTheme( palette ) )
            renderRectShadow(painter, frameRect, QColor( Qt::black ), 6, 2, 1, 0, 1, radius-1, true, 10);
        else*/
        renderBoxShadow(painter, frameRect, 0, 1, 5, radius, color, backgroundRect, radius);

    } else
        renderOutline(painter, frameRect, radius, 10);

    // set pen
    painter->setPen(Qt::NoPen);

    // set brush
    /*if( color.isValid() ) painter->setBrush( color );
    else*/
    painter->setBrush(color);

    // render
    painter->drawRoundedRect(backgroundRect, radius, radius);
}

//______________________________________________________________________________
QRect Helper::frameRect(const QRect &rect, const bool isWindow) const
{
    // fancy margins leave a gap on the right side of the frame, except for popups
    constexpr int margin(Metrics::Frame_FrameWidth);
    return rect.adjusted(margin, margin, StyleConfigData::fancyMargins() && !isWindow ? -6 : -margin, -margin);
}

//______________________________________________________________________________
qreal Helper::frameContentsRadius() const
{
    return qMax(0.0, frameRadius(PenWidth::NoPen, -1) - 1);
}

//______________________________________________________________________________
int Helper::frameCornerMargin() const
{
    // distance between the corner of the rect and its rounded edge. A tenth of a pixel is not visible
    return qMax(0, qCeil(frameContentsRadius() * (1 - M_SQRT1_2) - 0.1));
}

//______________________________________________________________________________
void Helper::renderSidePanelFrame(QPainter *painter, const QRect &rect, const QColor &outline, Side side) const
{
    // check color
    if (!outline.isValid())
        return;

    // adjust rect
    QRectF frameRect(strokedRect(rect));

    // setup painter
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(outline);

    // render
    switch (side) {
    default:
    case SideLeft:
        painter->drawLine(frameRect.topRight(), frameRect.bottomRight());
        break;

    case SideTop:
        painter->drawLine(frameRect.topLeft(), frameRect.topRight());
        break;

    case SideRight:
        painter->drawLine(frameRect.topLeft(), frameRect.bottomLeft());
        break;

    case SideBottom:
        painter->drawLine(frameRect.bottomLeft(), frameRect.bottomRight());
        break;

    case AllSides: {
        const qreal radius(frameRadius(PenWidth::Frame, -1));
        painter->drawRoundedRect(frameRect, radius, radius);
        break;
    }
    }
}

//______________________________________________________________________________
void Helper::renderMenuFrame(QPainter *painter, const QRect &rect, const QColor &color, const QColor &outline, bool roundCorners) const
{
    // set brush
    if (color.isValid())
        painter->setBrush(color);
    else
        painter->setBrush(Qt::NoBrush);

    if (roundCorners) {
        painter->setRenderHint(QPainter::Antialiasing);
        QRectF frameRect(rect);
        qreal radius(frameRadius(PenWidth::NoPen));

        painter->setPen(Qt::NoPen);

        // render
        painter->drawRoundedRect(frameRect, radius, radius);

        // outline
        if (outline.isValid()) {
            painter->setPen(outline);
            painter->setBrush(Qt::NoBrush);
            frameRect = strokedRect(frameRect);
            radius += 0.5; // enhance pixel aligment
            painter->setCompositionMode(QPainter::CompositionMode_SourceOver);

            painter->drawRoundedRect(frameRect, radius, radius);
        }

    } else {
        painter->setRenderHint(QPainter::Antialiasing, false);
        QRect frameRect(rect);
        if (outline.isValid()) {
            painter->setPen(outline);
            frameRect.adjust(0, 0, -1, -1);

        } else
            painter->setPen(Qt::NoPen);

        painter->drawRect(frameRect);
    }
}

//______________________________________________________________________________
void Helper::renderOutline(QPainter *painter, const QRectF &rect, const int radius, const int outlineStrength) const
{
    painter->setPen(QColor(0, 0, 0, outlineStrength));
    painter->setBrush(Qt::NoBrush);
    QRectF frameRect(QRectF(rect.left() - 1, rect.top() - 1, rect.width() + 2, rect.height() + 2));
    frameRect.adjust(0.5, 0.5, -0.5, -0.5);
    painter->drawRoundedRect(frameRect, radius, radius);
    painter->setPen(Qt::NoPen);
}

//______________________________________________________________________________
void Helper::renderEllipseShadow(QPainter *painter,
                                 const QRectF &rect,
                                 QColor color,
                                 const int size,
                                 const float param1,
                                 const float param2,
                                 const int xOffset,
                                 const int yOffset,
                                 const bool outline,
                                 const int outlineStrength) const
{
    if (!StyleConfigData::widgetDrawShadow())
        return;

    painter->setPen(Qt::NoPen);

    if (outline) {
        painter->setBrush(QColor(0, 0, 0, outlineStrength));
        painter->drawEllipse(QRect(rect.left() - 1, rect.top() - 1, rect.width() + 2, rect.height() + 2));
    }

    if (size < 1)
        return;
    if (color.alphaF() < 0.01)
        return;

    // temporaty values
    int tx = rect.left() - size + xOffset;
    int ty = rect.top() - size + yOffset;
    int tw = rect.width() + size * 2;
    int th = rect.height() + size * 2;
    float alpha = color.alphaF();

    while (tx <= rect.left() + qMax(xOffset, yOffset)) {
        color.setAlpha(alpha);
        painter->setBrush(color);

        painter->drawEllipse(QRect(tx, ty, tw, th));

        tx++;
        ty++;
        tw -= 2;
        th -= 2;
        alpha += param1 + alpha / param2;
    }
}

//______________________________________________________________________________
void Helper::topHighlight(QPainter *painter, const QRectF &rect, const qreal radius, const QPalette &palette) const
{
    topHighlight(painter, rect, AllCorners, radius, palette);
}

namespace
{
// grid for snapping outline geometry to whole device pixels. this lets thin lines
// maintain consistent thickness and brightness at fractional scale factors
struct DevicePixelGrid {
    QTransform toDevice;
    QTransform toLogical;
    qreal scale = 1;
    int thickness = 1;
    qreal alphaFactor = 1;
    bool isValid = false;

    explicit DevicePixelGrid(const QPainter *painter)
    {
        const QTransform transform = painter->deviceTransform();
        if (transform.type() <= QTransform::TxScale && transform.m11() > 0 && transform.m22() > 0 && transform.isInvertible()) {
            toDevice = transform;
            toLogical = transform.inverted();
            scale = transform.m11();
            isValid = true;
        }

        thickness = qMax(1, qRound(scale));
        alphaFactor = scale / thickness;
    }

    QColor adjusted(QColor color) const
    {
        color.setAlphaF(qMin(1.0, color.alphaF() * alphaFactor));
        return color;
    }

    //* the device pixels of a widget. They are always whole ones, Qt does not paint the others
    QRect widgetRect(const QRect &rect) const
    {
        // the result must not depend on rounding errors, which are different for every widget
        const QRectF deviceRect(toDevice.mapRect(QRectF(rect)).translated(1e-6, 1e-6));
        return QRect(QPoint(qRound(deviceRect.left()), qRound(deviceRect.top())), QPoint(qRound(deviceRect.right()) - 1, qRound(deviceRect.bottom()) - 1));
    }
};
}

//______________________________________________________________________________
QRectF Helper::alignedRect(const QPainter *painter, const QRect &rect) const
{
    const DevicePixelGrid grid(painter);
    return grid.toLogical.mapRect(QRectF(grid.widgetRect(rect)));
}

namespace
{
//* cut out the part of an image that is going to be covered by \p path, painted with \p color. The result is smaller by \p factor
QImage cutOut(const QImage &source, const QPainterPath &path, const QColor &color, const int factor = 1)
{
    QImage mask(source.size(), QImage::Format_ARGB32_Premultiplied);
    mask.fill(Qt::transparent);
    QPainter painter(&mask);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillPath(path, Qt::black);
    painter.end();

    // Pixels at the antialiased edge have to become a mixture of the image and the color, according to their coverage.
    // Painting the color on top is going to hide some of the image as well, depending on the opacity. Make up for that
    const qreal opacity(color.isValid() ? color.alphaF() : 0);
    const int total(255 * factor * factor);

    QImage image(source.width() / factor, source.height() / factor, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < image.height(); ++y) {
        const auto line = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            int red(0), green(0), blue(0), alpha(0), covered(0);
            for (int row = 0; row < factor; ++row) {
                const auto pixels = reinterpret_cast<const QRgb *>(source.constScanLine(y * factor + row)) + x * factor;
                const auto coverage = reinterpret_cast<const QRgb *>(mask.constScanLine(y * factor + row)) + x * factor;
                for (int column = 0; column < factor; ++column) {
                    const int visible(255 - qAlpha(coverage[column]));
                    red += visible * qRed(pixels[column]);
                    green += visible * qGreen(pixels[column]);
                    blue += visible * qBlue(pixels[column]);
                    alpha += visible * qAlpha(pixels[column]);
                    covered += 255 - visible;
                }
            }

            const qreal scale(covered < total ? 1 / (total - covered * opacity) : 0);
            line[x] = qRgba(qRound(red * scale), qRound(green * scale), qRound(blue * scale), qRound(alpha * scale));
        }
    }

    return image;
}

//* positions are rounded to the precision of the rasterizer
int subPixels(const qreal value)
{
    return qRound(64 * value);
}
}

//______________________________________________________________________________
template<class Render>
QPixmap Helper::cachedPixmap(const QVector<int> &key, const Render &render) const
{
    if (const QPixmap *cached = _pixmaps.object(key))
        return *cached;

    const QPixmap pixmap(QPixmap::fromImage(render()));
    _pixmaps.insert(key, new QPixmap(pixmap), 1 + pixmap.width() * pixmap.height() / 256);
    return pixmap;
}

//______________________________________________________________________________
QRect Helper::deviceRect(const QPainter *painter, const QRect &rect) const
{
    const DevicePixelGrid grid(painter);
    return grid.isValid ? grid.widgetRect(rect) : QRect();
}

//______________________________________________________________________________
QImage Helper::copyPixels(const QPainter *painter, const QRect &deviceRect) const
{
    QImage pixels;
    if (deviceRect.isEmpty())
        return pixels;

    const auto device = painter->paintEngine()->paintDevice();
    if (const auto image = dynamic_cast<const QImage *>(device))
        pixels = image->copy(deviceRect);
    else if (const auto pixmap = dynamic_cast<const QPixmap *>(device))
        pixels = pixmap->copy(deviceRect).toImage();

    pixels.setDevicePixelRatio(1);
    return pixels.format() == QImage::Format_RGB32 ? pixels : pixels.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

//______________________________________________________________________________
void Helper::restorePixels(QPainter *painter,
                           const QRect &deviceRect,
                           QImage pixels,
                           const QRectF &covered,
                           const qreal radius,
                           const QColor &background) const
{
    if (pixels.isNull())
        return;

    const QImage painted(copyPixels(painter, deviceRect));
    if (painted.size() != pixels.size())
        return;

    const DevicePixelGrid grid(painter);
    QRectF hole(grid.toDevice.mapRect(covered).translated(-deviceRect.topLeft()));
    const qreal margin(std::max({0.0, hole.left(), hole.top(), pixels.width() - hole.right(), pixels.height() - hole.bottom()}));
    const int cornerSize(qCeil(margin + radius * grid.scale));
    if (cornerSize > 0) {
        // Weight of what has been painted since then, which remains visible next to the antialiased corners.
        // These always look the same, no matter how large the widget is
        const QSize size(pixels.size().boundedTo(QSize(2 * cornerSize, 2 * cornerSize)));
        hole.adjust(0, 0, size.width() - pixels.width(), size.height() - pixels.height());
        const QVector<int> key{size.width(),
                               size.height(),
                               subPixels(hole.x()),
                               subPixels(hole.y()),
                               subPixels(hole.width()),
                               subPixels(hole.height()),
                               subPixels(radius * grid.scale),
                               background.alpha()};
        const QImage visible(cachedPixmap(key, [&]() {
                                 QImage image(size, QImage::Format_ARGB32_Premultiplied);
                                 image.fill(Qt::black);
                                 QPainterPath path;
                                 path.addRoundedRect(hole, radius * grid.scale, radius * grid.scale);
                                 return cutOut(image, path, background);
                             }).toImage());

        for (int y = 0; y < size.height(); ++y) {
            const int row(y < size.height() / 2 ? y : pixels.height() - size.height() + y);
            const auto weights = reinterpret_cast<const QRgb *>(visible.constScanLine(y));
            const auto source = reinterpret_cast<const QRgb *>(painted.constScanLine(row));
            const auto target = reinterpret_cast<QRgb *>(pixels.scanLine(row));
            for (int x = 0; x < size.width(); ++x) {
                const int weight(qAlpha(weights[x]));
                if (weight == 0)
                    continue;

                const int column(x < size.width() / 2 ? x : pixels.width() - size.width() + x);
                const QRgb from(source[column]);
                QRgb &to(target[column]);
                if (weight == 255) {
                    to = from;
                    continue;
                }

                const auto mix = [weight](const int painted, const int restored) {
                    return (weight * painted + (255 - weight) * restored + 127) / 255;
                };
                to = qRgba(mix(qRed(from), qRed(to)), mix(qGreen(from), qGreen(to)), mix(qBlue(from), qBlue(to)), mix(qAlpha(from), qAlpha(to)));
            }
        }
    }

    painter->save();
    painter->setTransform(grid.toLogical, true);
    painter->setCompositionMode(QPainter::CompositionMode_Source);
    painter->drawImage(deviceRect.topLeft(), pixels);
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderEllipseShadow(QPainter *painter,
                                 const QRectF &rect,
                                 const QColor &color,
                                 const int size,
                                 const float param1,
                                 const float param2,
                                 const int xOffset,
                                 const int yOffset,
                                 const bool outline,
                                 const int outlineStrength,
                                 const QColor &background,
                                 const QRectF &covered) const
{
    // opaque colors hide everything below
    if (background.alpha() == 255) {
        renderEllipseShadow(painter, rect, color, size, param1, param2, xOffset, yOffset, outline, outlineStrength);
        return;
    }

    if (!StyleConfigData::widgetDrawShadow())
        return;

    const DevicePixelGrid grid(painter);
    const int padding(size + 2 + qMax(qAbs(xOffset), qAbs(yOffset)));
    const QRect target(grid.toDevice.mapRect(rect.united(covered).adjusted(-padding, -padding, padding, padding)).toAlignedRect());
    const QTransform transform(grid.toDevice * QTransform::fromTranslate(-target.x(), -target.y()));
    const QRectF ellipse(transform.mapRect(rect));
    const QRectF hole(transform.mapRect(covered));

    const QVector<int> key{subPixels(ellipse.x()),
                           subPixels(ellipse.y()),
                           subPixels(ellipse.width()),
                           subPixels(ellipse.height()),
                           subPixels(hole.x()),
                           subPixels(hole.y()),
                           subPixels(hole.width()),
                           subPixels(hole.height()),
                           size,
                           subPixels(param1),
                           subPixels(param2),
                           xOffset,
                           yOffset,
                           outline ? outlineStrength : 0,
                           subPixels(grid.scale),
                           int(color.rgb()),
                           qRound(16 * color.alphaF()), // this is only where the gradient starts
                           background.alpha()};

    const QPixmap pixmap(cachedPixmap(key, [&]() {
        // these shadows are steep, they already change within the pixels at the edge
        constexpr int factor(4);
        const QTransform enlarged(transform * QTransform::fromScale(factor, factor));

        QImage image(target.size() * factor, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter imagePainter(&image);
        imagePainter.setRenderHint(QPainter::Antialiasing);
        imagePainter.setTransform(enlarged);
        renderEllipseShadow(&imagePainter, rect, color, size, param1, param2, xOffset, yOffset, outline, outlineStrength);
        imagePainter.end();

        QPainterPath path;
        path.addEllipse(covered);
        return cutOut(image, enlarged.map(path), background, factor);
    }));

    painter->save();
    painter->setTransform(grid.toLogical, true);
    painter->drawPixmap(target.topLeft(), pixmap);
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderBoxShadow(QPainter *painter,
                             const QRectF &rect,
                             const int xOffset,
                             const int yOffset,
                             const int blurRadius,
                             const int cornerRadius,
                             const QColor &background,
                             const QRectF &covered,
                             const qreal coveredRadius,
                             const Corners corners) const
{
    if (StyleConfigData::widgetDrawShadow() && blurRadius > 0)
        renderBox(painter, rect.translated(xOffset, yOffset), cornerRadius, QColor(0, 0, 0, 40), blurRadius, background, covered, coveredRadius, corners);
}

//______________________________________________________________________________
void Helper::renderBox(QPainter *painter,
                       const QRectF &rect,
                       const qreal radius,
                       const QColor &color,
                       const int blurRadius,
                       const QColor &background,
                       const QRectF &covered,
                       const qreal coveredRadius,
                       const Corners corners) const
{
    if (rect.isEmpty() || !qobject_cast<QApplication *>(QCoreApplication::instance()))
        return;

    // use device pixels, so that everything is smooth and starts exactly at the edge of the widget at fractional scale factors
    const DevicePixelGrid grid(painter);
    const int padding(qCeil((8 + blurRadius) * grid.scale));
    QRectF box(grid.toDevice.mapRect(rect));
    const QPoint origin(qFloor(box.left()) - padding, qFloor(box.top()) - padding);
    QRectF hole(covered.isEmpty() ? QRectF() : grid.toDevice.mapRect(covered).translated(-origin));
    box.translate(-origin);

    // The middle of large boxes always looks the same. Take it out, and stretch a single row and column of pixels instead.
    // Only remove an even number of pixels, because the blur effect works with half of the resolution
    const QSizeF size(hole.isEmpty() ? box.size() : box.size().boundedTo(hole.size()));
    const qreal minimumLength(2 * (qMax(radius, coveredRadius) + 4 * blurRadius + 6) * grid.scale);
    const int stretchX(2 * qMax(0, qFloor((size.width() - minimumLength) / 2)));
    const int stretchY(2 * qMax(0, qFloor((size.height() - minimumLength) / 2)));
    box.adjust(0, 0, -stretchX, -stretchY);
    if (!hole.isEmpty())
        hole.adjust(0, 0, -stretchX, -stretchY);

    const QVector<int> key{subPixels(box.x()),
                           subPixels(box.y()),
                           subPixels(box.width()),
                           subPixels(box.height()),
                           subPixels(hole.x()),
                           subPixels(hole.y()),
                           subPixels(hole.width()),
                           subPixels(hole.height()),
                           subPixels(radius),
                           subPixels(coveredRadius),
                           int(corners),
                           blurRadius,
                           qRound(1024 * grid.scale),
                           int(color.rgba()),
                           background.isValid() ? background.alpha() : 0};

    const QPixmap pixmap(cachedPixmap(key, [&]() {
        QImage image(qCeil(box.right()) + padding, qCeil(box.bottom()) + padding, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter imagePainter(&image);
        imagePainter.setRenderHint(QPainter::Antialiasing);
        imagePainter.setPen(Qt::NoPen);
        imagePainter.setBrush(color);
        imagePainter.drawRoundedRect(box, radius * grid.scale, radius * grid.scale);
        imagePainter.end();

        if (blurRadius > 0) {
            QGraphicsScene scene;
            QGraphicsPixmapItem item(QPixmap::fromImage(image));
            QGraphicsBlurEffect blur;
            blur.setBlurRadius(blurRadius * grid.scale);
            item.setGraphicsEffect(&blur);
            scene.addItem(&item);

            image.fill(Qt::transparent);
            QPainter blurPainter(&image);
            scene.render(&blurPainter, QRectF(), image.rect());
        }

        // there must not be anything below the widget, since translucent colors would reveal it
        return hole.isEmpty() ? image : cutOut(image, roundedPath(hole, corners, qMax(0.0, coveredRadius * grid.scale)), background);
    }));

    painter->save();
    painter->setTransform(grid.toLogical, true);

    if (stretchX == 0 && stretchY == 0) {
        painter->drawPixmap(origin, pixmap);

    } else {
        // parts next to the stretched row or column move, parts inside of it grow
        const QPoint center(qFloor(box.center().x()), qFloor(box.center().y()));
        const auto drawPart = [&](const QRect &source) {
            if (source.isEmpty())
                return;

            QRect target(source.translated(origin));
            if (source.x() == center.x())
                target.setWidth(1 + stretchX);
            else if (source.x() > center.x())
                target.translate(stretchX, 0);

            if (source.y() == center.y())
                target.setHeight(1 + stretchY);
            else if (source.y() > center.y())
                target.translate(0, stretchY);

            painter->drawPixmap(target, pixmap, source);
        };

        // corners
        const QSize remaining(pixmap.width() - center.x() - 1, pixmap.height() - center.y() - 1);
        drawPart(QRect(0, 0, center.x(), center.y()));
        drawPart(QRect(center.x() + 1, 0, remaining.width(), center.y()));
        drawPart(QRect(0, center.y() + 1, center.x(), remaining.height()));
        drawPart(QRect(center.x() + 1, center.y() + 1, remaining.width(), remaining.height()));

        // edges, without the part that is covered
        const bool isHollow = hole.contains(center + QPointF(0.5, 0.5));
        const QRect inner = isHollow ? QRect(QPoint(qCeil(hole.left()), qCeil(hole.top())), QPoint(qFloor(hole.right()) - 1, qFloor(hole.bottom()) - 1))
                                     : QRect(center, QSize(1, 1));
        drawPart(QRect(center.x(), 0, 1, inner.top()));
        drawPart(QRect(center.x(), inner.bottom() + 1, 1, pixmap.height() - inner.bottom() - 1));
        drawPart(QRect(0, center.y(), inner.left(), 1));
        drawPart(QRect(inner.right() + 1, center.y(), pixmap.width() - inner.right() - 1, 1));
        if (!isHollow)
            drawPart(inner);
    }

    painter->restore();
}

//______________________________________________________________________________
void Helper::setClipAround(QPainter *painter, const QRect &rect, const Qt::Edges edges) const
{
    // widgets are aligned to whole device pixels
    const DevicePixelGrid grid(painter);
    const QRectF deviceRect(grid.toDevice.mapRect(QRectF(rect)));
    const QRect widgetRect(QPoint(qRound(deviceRect.left()), qRound(deviceRect.top())), QPoint(qRound(deviceRect.right()) - 1, qRound(deviceRect.bottom()) - 1));

    // far enough to reach the edge of the parent
    const int distance(qCeil(50 * grid.scale));
    const QRect outerRect(widgetRect.adjusted(edges & Qt::LeftEdge ? -distance : 0,
                                              edges & Qt::TopEdge ? -distance : 0,
                                              edges & Qt::RightEdge ? distance : 0,
                                              edges & Qt::BottomEdge ? distance : 0));

    const QTransform transform(painter->transform());
    painter->setTransform(grid.toLogical, true);
    painter->setClipRegion(QRegion(outerRect) - widgetRect, Qt::IntersectClip);
    painter->setTransform(transform);
}

//______________________________________________________________________________
void Helper::topHighlight(QPainter *painter, const QRectF &rect, Corners corners, const qreal radius, const QPalette &palette) const
{
    if (StyleConfigData::noOutline())
        return;

    const DevicePixelGrid grid(painter);

    // snap the outer edges to device pixels
    const QRectF deviceRect = grid.toDevice.mapRect(rect);
    const QRectF outerRect(QPointF(qRound(deviceRect.left()), qRound(deviceRect.top())), QPointF(qRound(deviceRect.right()), qRound(deviceRect.bottom())));

    if (outerRect.isEmpty())
        return;

    const qreal deviceRadius = radius * grid.scale;
    const qreal t = grid.thickness;

    // subtracting paths is slow, but the result only depends on the size
    const QVector<int> key{int(outerRect.width()), int(outerRect.height()), int(corners), subPixels(deviceRadius), grid.thickness, StyleConfigData::fullOutline()};
    if (!_highlightPaths.contains(key)) {
        const QRectF pathRect(QPointF(0, 0), outerRect.size());
        QPainterPath path = roundedPath(pathRect, corners, deviceRadius);

        if (StyleConfigData::fullOutline()) {
            const QRectF innerRect = pathRect.adjusted(t, t, -t, -t);
            if (innerRect.width() > 0 && innerRect.height() > 0)
                path.addPath(roundedPath(innerRect, corners, qMax(deviceRadius - t, 0.0)));

            path.setFillRule(Qt::OddEvenFill);
        } else {
            path = path.subtracted(roundedPath(pathRect.translated(0, t), corners, deviceRadius));
        }

        _highlightPaths.insert(key, new QPainterPath(path));
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(grid.adjusted(shineColor(palette)));
    painter->drawPath((QTransform::fromTranslate(outerRect.x(), outerRect.y()) * grid.toLogical).map(*_highlightPaths.object(key)));
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderOutlineLine(QPainter *painter, const QRectF &rect, const QPalette &palette, Qt::Edges anchoredEdges, Qt::Edges trimmedEdges) const
{
    if (rect.isEmpty())
        return;

    const DevicePixelGrid grid(painter);
    const QColor color = grid.adjusted(textTintColor(palette, 30));

    // snap to device pixels. dimensions of one logical pixel become exactly `thickness` device pixels,
    // growing inward from the anchored edge so that the line stays within its own item
    const QRectF deviceRect = grid.toDevice.mapRect(rect);
    qreal x0 = qRound(deviceRect.left());
    qreal y0 = qRound(deviceRect.top());
    qreal x1 = qRound(deviceRect.right());
    qreal y1 = qRound(deviceRect.bottom());

    if (rect.width() <= 1) {
        if (anchoredEdges & Qt::RightEdge)
            x0 = x1 - grid.thickness;
        else
            x1 = x0 + grid.thickness;
    }

    if (rect.height() <= 1) {
        if (anchoredEdges & Qt::BottomEdge)
            y0 = y1 - grid.thickness;
        else
            y1 = y0 + grid.thickness;
    }

    if (trimmedEdges & Qt::LeftEdge)
        x0 += grid.thickness;
    if (trimmedEdges & Qt::RightEdge)
        x1 -= grid.thickness;
    if (trimmedEdges & Qt::TopEdge)
        y0 += grid.thickness;
    if (trimmedEdges & Qt::BottomEdge)
        y1 -= grid.thickness;

    if (x1 <= x0 || y1 <= y0)
        return;

    const QRectF snapped(QPointF(x0, y0), QPointF(qMax(x1, x0 + 1), qMax(y1, y0 + 1)));

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawRect(grid.toLogical.mapRect(snapped));
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderButtonFrame(QPainter *painter,
                               const QRect &rect,
                               const QColor &color,
                               const QPalette &palette,
                               const bool hasFocus,
                               const bool sunken,
                               const bool mouseOver,
                               const bool enabled,
                               const AnimationMode mode,
                               const qreal opacity) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    painter->setPen(Qt::NoPen);

    // reduce the size of the actual button, the rest will be the shadow
    QRectF frameRect(rect.adjusted(Metrics::Frame_FrameWidth, Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth));
    qreal radius(frameRadius() - qreal(Metrics::Frame_FrameWidth));

    if (sunken) {
        frameRect.translate(0, 1);
        renderBoxShadow(painter, frameRect, 0, 1, 2, radius, focusColor(palette));

    } else if (enabled && color.alphaF() == 1) { // shadow

        if (mouseOver || hasFocus) {
            // frameRect.translate( 0, -1 ); feels cheap without animations

            renderBoxShadow(painter, frameRect, 0, 1, 6, radius, color);

        } else
            renderBoxShadow(painter, frameRect, 0, 1, 3, radius, color);
    }

    // content
    if (color.isValid())
        painter->setBrush(sunken ? focusColor(palette).darker(110) : mouseOver ? color.lighter(hasFocus ? 102 : 105) : color);

    else
        painter->setBrush(Qt::NoBrush);

    // render
    painter->drawRoundedRect(frameRect, radius, radius);

    if (isDarkTheme(palette) && enabled)
        topHighlight(painter, frameRect, radius, palette);

    // pressed animation
    if (mode == AnimationPressed) {
        QRegion oldRegion(painter->clipRegion());
        // constrain ripple effect area
        painter->setClipRect(frameRect, Qt::IntersectClip);

        // ripple color
        painter->setBrush(alphaColor(color.darker(200), sunken ? 0.5 : 0.5 * (1 - opacity)));

        // Pythagorean theorem
        int finalRadius = qCeil(qSqrt(qPow(frameRect.width() / 2, 2) + qPow(frameRect.height() / 2, 2)));

        // the animaiton looks choppy if the initial radius is 0, we choose something else
        int initRadius = qCeil(frameRect.height() / 2);
        painter->drawEllipse(frameRect.center(), initRadius + (finalRadius - initRadius) * opacity, initRadius + (finalRadius - initRadius) * opacity);
        painter->setClipRegion(oldRegion);

    }

    // pressed button background when animation is done
    else if (sunken && mouseOver) {
        // fix kcharselect combobox sunken: use the same background color when combobox is sunken
        const auto fc = focusColor(palette);
        painter->setBrush(alphaColor(fc.darker(200), 0.5));
        painter->drawRoundedRect(frameRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderToolButtonFrame(QPainter *painter, const QRect &rect, const QColor &color, bool sunken) const
{
    // do nothing for invalid color
    if (!color.isValid())
        return;

    // setup painter
    painter->setRenderHints(QPainter::Antialiasing);

    const QRectF baseRect(rect.adjusted(1, 1, -1, -1));

    if (sunken) {
        const qreal radius(frameRadius(PenWidth::NoPen));

        painter->setPen(Qt::NoPen);
        painter->setBrush(color);

        painter->drawRoundedRect(baseRect, radius, radius);

    } else {
        const qreal radius(frameRadius(PenWidth::Frame));

        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderToolBoxFrame(QPainter *painter, const QRect &rect, int tabWidth, const QColor &outline) const
{
    if (!outline.isValid())
        return;

    // round radius
    const qreal radius(frameRadius(PenWidth::Frame));
    const QSizeF cornerSize(2 * radius, 2 * radius);

    // if rect - tabwidth is even, need to increase tabWidth by 1 unit
    // for anti aliasing
    if (!((rect.width() - tabWidth) % 2))
        ++tabWidth;

    // adjust rect for antialiasing
    QRectF baseRect(strokedRect(rect));

    // create path
    QPainterPath path;
    path.moveTo(0, baseRect.height() - 1);
    path.lineTo((baseRect.width() - tabWidth) / 2 - radius, baseRect.height() - 1);
    path.arcTo(QRectF(QPointF((baseRect.width() - tabWidth) / 2 - 2 * radius, baseRect.height() - 1 - 2 * radius), cornerSize), 270, 90);
    path.lineTo((baseRect.width() - tabWidth) / 2, radius);
    path.arcTo(QRectF(QPointF((baseRect.width() - tabWidth) / 2, 0), cornerSize), 180, -90);
    path.lineTo((baseRect.width() + tabWidth) / 2 - 1 - radius, 0);
    path.arcTo(QRectF(QPointF((baseRect.width() + tabWidth) / 2 - 1 - 2 * radius, 0), cornerSize), 90, -90);
    path.lineTo((baseRect.width() + tabWidth) / 2 - 1, baseRect.height() - 1 - radius);
    path.arcTo(QRectF(QPointF((baseRect.width() + tabWidth) / 2 - 1, baseRect.height() - 1 - 2 * radius), cornerSize), 180, 90);
    path.lineTo(baseRect.width() - 1, baseRect.height() - 1);

    // render
    painter->setRenderHints(QPainter::Antialiasing);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(outline);
    painter->translate(baseRect.topLeft());
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderTabWidgetFrame(QPainter *painter, const QRect &rect, const QColor &color, Corners corners) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    // QRectF frameRect( rect.adjusted( 1, 1, -1, -1 ) );
    QRectF frameRect(rect.adjusted(Metrics::Frame_FrameWidth, Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth));
    qreal radius(frameRadius(PenWidth::NoPen, -1));

    // shadow
    renderBoxShadow(painter, frameRect, 0, 1, 5, radius, color, frameRect, radius, corners);

    painter->setPen(Qt::NoPen);

    // set brush
    if (color.isValid())
        painter->setBrush(color);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    QPainterPath path(roundedPath(frameRect, corners, radius));
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderSelection(QPainter *painter, const QRect &rect, const QColor &color, Corners corners) const
{
    painter->setRenderHint(QPainter::Antialiasing);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);

    QPainterPath path(roundedPath(rect, corners, StyleConfigData::cornerRadius()));
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderSeparator(QPainter *painter, const QRect &rect, const QColor &color, bool vertical) const
{
    painter->setRenderHint(QPainter::Antialiasing, false);
    painter->setBrush(Qt::NoBrush);
    painter->setPen(color);

    if (vertical) {
        painter->translate(rect.width() / 2, 0);
        painter->drawLine(rect.topLeft(), rect.bottomLeft());

    } else {
        painter->translate(0, rect.height() / 2);
        painter->drawLine(rect.topLeft(), rect.topRight());
    }
}

//______________________________________________________________________________
void Helper::renderLineEdit(QPainter *painter,
                            const QRect &rect,
                            const QPalette &palette,
                            const QColor &background,
                            const QColor &outline,
                            const bool hasFocus,
                            bool enabled,
                            const AnimationMode mode,
                            const qreal opacity) const
{
    switch (StyleConfigData::lineEditFocusAnimation()) {
    case StyleConfigData::LFA_WIPE:
        renderLineEditWipe(painter, rect, palette, background, outline, hasFocus, enabled, mode, opacity);
        break;

    case StyleConfigData::LFA_FADE:
    default:
        renderLineEditFade(painter, rect, palette, background, outline, hasFocus, enabled, mode, opacity);
        break;
    }
}

//______________________________________________________________________________
void Helper::renderLineEditOutline(QPainter *painter,
                                   const QRectF &rect,
                                   const qreal radius,
                                   const QColor &color,
                                   const QColor &background,
                                   const QRectF &frameRect,
                                   const qreal frameRadius) const
{
    // opaque colors hide everything below
    if (background.alpha() == 255) {
        painter->setBrush(color);
        painter->drawRoundedRect(rect, radius, radius);

    } else
        renderBox(painter, rect, radius, color, 0, background, frameRect, frameRadius, AllCorners);
}

//______________________________________________________________________________
void Helper::renderLineEditFade(QPainter *painter,
                                const QRect &rect,
                                const QPalette &palette,
                                const QColor &background,
                                const QColor &outline,
                                const bool hasFocus,
                                const bool enabled,
                                const AnimationMode mode,
                                const qreal opacity) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    const QRect baseRect(rect.adjusted(Metrics::Frame_FrameWidth, Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth));
    const qreal baseRadius(frameRadius(PenWidth::NoPen, -1));

    qreal focus(hasFocus ? 1 : 0);
    if (mode == AnimationFocus && opacity >= 0) {
        focus = qBound<qreal>(0, opacity, 1);
    }

    // the frame shrinks by one pixel when focused
    const qreal shrink(hasFocus ? 1 : 0);
    const QRectF frameRect(QRectF(baseRect).adjusted(shrink, shrink, -shrink, -shrink));
    const qreal radius(baseRadius - shrink);

    painter->setPen(Qt::NoPen);
    if (enabled) {
        const qreal painterOpacity(painter->opacity());

        // unfocused shadow fades out as the focused look fades in
        if (focus < 1) {
            painter->setOpacity(painterOpacity * (1 - focus));
            renderBoxShadow(painter, baseRect, 0, 1, 5, baseRadius, background, frameRect, radius);
        }

        if (focus > 0) {
            painter->setOpacity(painterOpacity * focus);
            renderBoxShadow(painter, baseRect.adjusted(1, 1, -1, -1), 0, 1, 7, baseRadius, background, frameRect, radius);
            renderLineEditOutline(painter,
                                  QRectF(baseRect).adjusted(-1, -1, 1, 1),
                                  baseRadius + 1,
                                  alphaColor(outline, 0.6),
                                  background,
                                  frameRect,
                                  radius);
        }

        painter->setOpacity(painterOpacity);
    }

    // set brush
    if (background.isValid())
        painter->setBrush(background);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    painter->drawRoundedRect(frameRect, radius, radius);

    // fade out the regular outline when the focus highlight is showing
    if (enabled && focus < 1 && StyleConfigData::fullOutline() && isDarkTheme(palette)) {
        painter->save();
        painter->setOpacity(painter->opacity() * (1 - focus));
        topHighlight(painter, frameRect, radius, palette);
        painter->restore();
    }
}

//______________________________________________________________________________
void Helper::renderLineEditWipeLayer(QPainter *painter,
                                     const QRect &rect,
                                     const QRectF &frameRect,
                                     const QColor &background,
                                     const QColor &outline,
                                     const qreal radius,
                                     const qreal backgroundRadius,
                                     const qreal progress,
                                     const qreal layerOpacity,
                                     const int outlineGrow) const
{
    // work in the pixmaps' local coordinates, at the device pixel ratio of the target
    const qreal ratio(painter->device()->devicePixelRatioF());
    const QSize pixmapSize((QSizeF(rect.size()) * ratio).toSize());
    const QRect localRect(QPoint(0, 0), rect.size());
    const QRectF localFrameRect(frameRect.translated(-rect.topLeft()));
    const qreal wipeRadius((localFrameRect.width() + static_cast<qreal>(Metrics::Frame_FrameWidth)) * progress);

    QPixmap mask(pixmapSize);
    mask.setDevicePixelRatio(ratio);
    mask.fill(Qt::transparent);

    QPainter pmask(&mask);
    pmask.setRenderHint(QPainter::Antialiasing);
    pmask.fillRect(localRect, Qt::black);
    pmask.setPen(Qt::NoPen);
    pmask.setBrush(Qt::black);
    pmask.setCompositionMode(QPainter::CompositionMode_SourceOut);
    pmask.drawEllipse(QPointF(localFrameRect.x(), localFrameRect.y() + localFrameRect.height() / 2), wipeRadius, wipeRadius);
    pmask.end();

    QPixmap pixmap(pixmapSize);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);

    QPainter p(&pixmap);
    p.setOpacity(layerOpacity);
    p.setRenderHint(QPainter::Antialiasing);
    p.setCompositionMode(QPainter::CompositionMode_SourceOver);
    p.setPen(Qt::NoPen);
    renderBoxShadow(&p, localFrameRect, 0, 1, 6, radius, background, localFrameRect, backgroundRadius);
    renderLineEditOutline(&p,
                          localFrameRect.adjusted(-outlineGrow, -outlineGrow, outlineGrow, outlineGrow),
                          radius + 1,
                          alphaColor(outline, 0.6),
                          background,
                          localFrameRect,
                          backgroundRadius);

    p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    p.drawPixmap(QPoint(0, 0), mask);
    p.end();

    painter->drawPixmap(rect.topLeft(), pixmap);
}

//______________________________________________________________________________
void Helper::renderLineEditWipe(QPainter *painter,
                                const QRect &rect,
                                const QPalette &palette,
                                const QColor &background,
                                const QColor &outline,
                                const bool hasFocus,
                                const bool enabled,
                                const AnimationMode mode,
                                const qreal opacity) const
{
    painter->setRenderHint(QPainter::Antialiasing);

    QRectF frameRect(rect.adjusted(Metrics::Frame_FrameWidth, Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth));
    const qreal radius(frameRadius(PenWidth::NoPen, -1));
    const qreal backgroundRadius(hasFocus ? radius - 1 : radius);

    // the focused look is wiped in (or out) from the left edge by a growing circular mask
    const bool animated(mode == AnimationFocus && opacity > 0 && opacity < 1);

    painter->setPen(Qt::NoPen);
    if (enabled) {
        if (hasFocus) {
            frameRect.adjust(1, 1, -1, -1);

            if (animated) {
                renderLineEditWipeLayer(painter, rect, frameRect, background, outline, radius, backgroundRadius, opacity, 0.3 + 0.7 * opacity, 2);
            }

            // focus animation done
            else {
                renderBoxShadow(painter, frameRect, 0, 1, 7, radius, background, frameRect, backgroundRadius);
                renderLineEditOutline(painter,
                                      frameRect.adjusted(-2, -2, 2, 2),
                                      radius + 1,
                                      alphaColor(outline, 0.6),
                                      background,
                                      frameRect,
                                      backgroundRadius);
            }
        }

        // normal state
        else {
            if (animated) {
                renderLineEditWipeLayer(painter, rect, frameRect, background, outline, radius, backgroundRadius, opacity, 1, 1);

                // unfocused line edit shadow effect
                renderBoxShadow(painter, frameRect, 0, 1, 5, radius, background);
                renderOutline(painter, frameRect, radius, 6 * (1 - opacity));
                painter->setPen(Qt::NoPen);
            }

            else {
                renderBoxShadow(painter, frameRect, 0, 1, 5, radius, background);
            }
        }
    }

    // set brush
    if (background.isValid())
        painter->setBrush(background);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    painter->drawRoundedRect(frameRect, backgroundRadius, backgroundRadius);

    // fade out the regular outline when the focus highlight is showing
    if (enabled && (!hasFocus || animated) && StyleConfigData::fullOutline() && isDarkTheme(palette)) {
        painter->save();
        if (animated)
            painter->setOpacity(painter->opacity() * (1 - opacity));

        topHighlight(painter, frameRect, backgroundRadius, palette);
        painter->restore();
    }
}

//______________________________________________________________________________
void Helper::renderGroupBox(QPainter *painter, const QRect &rect, const QColor &color, const bool mouseOver) const
{
    Q_UNUSED(mouseOver)
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);

    QRectF frameRect(rect.adjusted(Metrics::Frame_FrameWidth, Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth, -Metrics::Frame_FrameWidth));
    qreal radius(frameRadius(PenWidth::NoPen, -1));

    // draw shadow
    /*if( mouseOver ) {

        renderBoxShadow( painter, frameRect, CustomShadowParams( QPoint( 0, 1 ), 7, QColor(0,0,0,125) ), radius );
        renderOutline( painter, frameRect, radius, 6);
    }
    else {*/
    renderBoxShadow(painter, frameRect, 0, 1, 4, radius, color);
    renderOutline(painter, frameRect, radius, 6);
    //}
    painter->setPen(Qt::NoPen);

    // set brush
    if (color.isValid())
        painter->setBrush(color);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    painter->drawRoundedRect(frameRect, radius, radius);

    /*if( mouseOver ) {
        painter->setBrush(QColor(255, 255, 255, 30));
        painter->drawRoundedRect( frameRect, radius, radius );
    }*/
}

//______________________________________________________________________________
void Helper::renderCheckBox(QPainter *painter,
                            const QRect &rect,
                            const QPalette &palette,
                            const bool isInMenu,
                            bool sunken,
                            const bool mouseOver,
                            CheckBoxState state,
                            qreal animation,
                            const qreal progress) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);

    // copy rect and radius
    QRectF frameRect(rect);
    frameRect.adjust(Metrics::Frame_FrameWidth - 1, Metrics::Frame_FrameWidth - 1, -Metrics::Frame_FrameWidth + 1, -Metrics::Frame_FrameWidth + 1);
    qreal radius(qRound(frameRadius(PenWidth::NoPen) / 2));

    // setup colors
    const bool darkTheme(isDarkTheme(palette));
    const QColor color(palette.color(QPalette::HighlightedText));
    QColor background(state == CheckOn ? palette.color(QPalette::Highlight) : palette.color(QPalette::Button));
    if (isInMenu)
        background = background.lighter(115);

    // float and sunken effect
    if (StyleConfigData::sunkenEffect())
    {
    if (sunken) {
        frameRect.translate(1, 1);
        background = background.darker(115);
    } else if (state == CheckOn || (state == CheckOff && mouseOver))
        frameRect.translate(-1, -1);
    }

    if (state == CheckOff) {
        // shadow
        renderBoxShadow(painter, frameRect, 0, 1, 2, radius, background);
        if (!(mouseOver && !sunken))
            renderOutline(painter, frameRect, radius, 4);
        painter->setBrush(mouseOver ? background.lighter(110) : background);
        painter->drawRoundedRect(frameRect, radius, radius);

    } else if (state == CheckOn) { // mark

        renderBoxShadow(painter, frameRect, 0, 1, 4, radius, background);
        if (!darkTheme)
            renderOutline(painter, frameRect, radius, 4);
        painter->setBrush(mouseOver ? background.lighter(110) : background);
        painter->drawRoundedRect(frameRect, radius, radius);

        // draw check mark
        const int x = frameRect.x();
        const int y = frameRect.y();

        QPen pen = QPen();
        pen.setWidth(2);
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        pen.setColor(QColor(0, 0, 0, 100));

        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);

        if (StyleConfigData::useNewCheckBox())
        {
        QPainterPath checkShadow;
        checkShadow.moveTo(5 + x, 9.5 + y);
        checkShadow.lineTo(7 + x, 12 + y);
        checkShadow.lineTo(12 + x, 6 + y);
        painter->drawPath(checkShadow);

        QPainterPath check;
        pen.setColor(color);
        painter->setPen(pen);
        check.moveTo(5 + x, 8.5 + y);
        check.lineTo(7 + x, 11 + y);
        check.lineTo(12 + x, 5 + y);
        painter->drawPath(check);
        }
        else
        {
        QPainterPath checkShadow;
        checkShadow.moveTo(5 + x, 8 + y);
        checkShadow.lineTo(6 + x, 12 + y);
        checkShadow.lineTo(12 + x, 6 + y);
        painter->drawPath(checkShadow);

        QPainterPath check;
        pen.setColor(color);
        painter->setPen(pen);
        check.moveTo(5 + x, 7 + y);
        check.lineTo(6 + x, 11 + y);
        check.lineTo(12 + x, 5 + y);
        painter->drawPath(check);
        }

    } else if (state == CheckPartial) {
        renderBoxShadow(painter, frameRect, 0, 1, 4, radius, background);
        if (!darkTheme)
            renderOutline(painter, frameRect, radius, 4);
        painter->setBrush(mouseOver ? background.lighter(110) : background);
        painter->drawRoundedRect(frameRect, radius, radius);

        const int x = frameRect.x();
        const int y = frameRect.y();

        painter->setBrush(color);
        painter->drawEllipse(3 + x, 7 + y, 2, 2);
        painter->drawEllipse(7 + x, 7 + y, 2, 2);
        painter->drawEllipse(11 + x, 7 + y, 2, 2);

    } else if (state == CheckAnimated) {
        const bool newCheckBox(StyleConfigData::useNewCheckBox());

        // when unchecking, the mark is only a dot at the end, fade it
        qreal markLength(animation);
        qreal markOpacity(qMin(1.0, 12 * markLength - 0.4));
        if (newCheckBox && progress >= 0) {
            // the line is drawn faster and faster, the first half of it takes 2/3 of the time
            markLength = progress * (1 + 3 * progress) / 4;
            markOpacity = qMin(1.0, 8 * progress);

            // The background starts slowly as well, and it looks half done when half of the line is drawn. Perceptually, this is
            // around 46% of the way between the two colors. The same curve in CSS is cubic-bezier(0.8, 0.2, 0.8, 0.95)
            static const QEasingCurve backgroundCurve = []() {
                QEasingCurve curve(QEasingCurve::BezierSpline);
                curve.addCubicBezierSegment(QPointF(0.8, 0.2), QPointF(0.8, 0.95), QPointF(1, 1));
                return curve;
            }();
            animation = backgroundCurve.valueForProgress(progress);
        }

        if (animation == 0 && !newCheckBox) {
            // small shadow
            if (StyleConfigData::sunkenEffect()){
                renderBoxShadow(painter, frameRect, 0, 1, 2, radius, background);
                if (!(mouseOver && !sunken))
                    renderOutline(painter, frameRect, radius, 4);
            }
            painter->setBrush(mouseOver ? background.lighter(115) : background);
            painter->drawRoundedRect(frameRect, radius, radius);

        } else if (newCheckBox || (animation > 0 && animation < 1) || animation == -1) {
            if (animation == -1)
                animation = 1.0;
            if (StyleConfigData::sunkenEffect()){
            frameRect.translate(-1, -1);}
            if (darkTheme)
                renderBoxShadow(painter, frameRect, 0, 1, 4, radius, background);
            else {
                renderBoxShadow(painter, frameRect, 0, 1, 2, radius, background);
            }
            painter->setBrush(mouseOver ? background.lighter(110) : background);
            // painter->setBrush(background);
            painter->drawRoundedRect(frameRect, radius, radius);

            background = mouseOver ? palette.color(QPalette::Highlight).lighter(110) : palette.color(QPalette::Highlight);
            painter->setBrush(alphaColor(background, animation));
            painter->drawRoundedRect(frameRect, radius, radius);

            // draw check mark
            const int x = frameRect.x();
            const int y = frameRect.y();

            QPen pen = QPen();
            pen.setWidth(2);
            pen.setCapStyle(Qt::RoundCap);
            pen.setColor(QColor(0, 0, 0, 100 * animation));

            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);

            if (StyleConfigData::useNewCheckBox())
            {
            if (markOpacity > 0) {
                // the mark is a single line that goes down, and then up. Draw the first part of it
                const QLineF down(5 + x, 8.5 + y, 7 + x, 11 + y);
                const QLineF up(7 + x, 11 + y, 12 + x, 5 + y);
                const qreal downLength(down.length());
                const qreal upLength(up.length());
                const qreal drawn(markLength * (downLength + upLength));

                QPainterPath check(down.p1());
                check.lineTo(down.pointAt(qMin(1.0, drawn / downLength)));
                if (drawn > downLength)
                    check.lineTo(up.pointAt(qMin(1.0, (drawn - downLength) / upLength)));

                // the shadow is the same line, one pixel below
                pen.setJoinStyle(Qt::RoundJoin);
                pen.setColor(QColor(0, 0, 0, 100 * markOpacity));
                painter->setPen(pen);
                painter->drawPath(check.translated(0, 1));

                pen.setColor(alphaColor(color, markOpacity));
                painter->setPen(pen);
                painter->drawPath(check);
            }
            }
            else
            {
            QPainterPath checkShadow;
            checkShadow.moveTo(animation * 5 + x, 8 + y);
            checkShadow.lineTo(animation * 6 + x, 12 + y);
            checkShadow.lineTo(animation * 12 + x, 6 + y);
            painter->drawPath(checkShadow);

            QPainterPath check;
            pen.setColor(alphaColor(color, 1.0 * animation));
            painter->setPen(pen);
            check.moveTo(animation * 5 + x, 7 + y);
            check.lineTo(animation * 6 + x, 11 + y);
            check.lineTo(animation * 12 + x, 5 + y);
            painter->drawPath(check);
            }

        }
    }

    if (darkTheme)
        topHighlight(painter, frameRect, radius, palette);
}

//______________________________________________________________________________
void Helper::renderRadioButton(QPainter *painter,
                               const QRect &rect,
                               const QPalette &palette,
                               const bool mouseOver,
                               bool sunken,
                               RadioButtonState state,
                               const bool isInMenu,
                               qreal animation) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);

    // setup colors
    const bool darkTheme(isDarkTheme(palette));
    const QColor color(palette.color(QPalette::HighlightedText));
    QColor background(state == RadioOn ? palette.color(QPalette::Highlight) : palette.color(QPalette::Button));
    if (isInMenu)
        background = background.lighter(115);

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(Metrics::Frame_FrameWidth - 1, Metrics::Frame_FrameWidth - 1, -Metrics::Frame_FrameWidth + 1, -Metrics::Frame_FrameWidth + 1);

    // float and sunken effect
    if (StyleConfigData::sunkenEffect())
    {
    if (sunken)
        frameRect.translate(1, 1);
    else if (state == RadioOn || (state == RadioOff && mouseOver))
        frameRect.translate(-1, -1);
    }

    // the shadows, outlines and hover colors are the same as in renderCheckBox
    const int radius(frameRect.width() / 2);
    const int outlineOff(mouseOver && !sunken ? 0 : 4);
    const int outlineOn(darkTheme ? 0 : 4);

    // mark
    if (state == RadioOn) {
        renderBoxShadow(painter, frameRect, 0, 1, 4, radius, background);
        if (outlineOn > 0)
            renderOutline(painter, frameRect, radius, outlineOn);

        painter->setBrush(mouseOver ? background.lighter(110) : background);
        painter->drawEllipse(frameRect);

        // inner ellipse
        const QRectF markerRect(frameRect.adjusted(4, 4, -4, -4));

        renderOutline(painter, markerRect, markerRect.width() / 2, 35);

        painter->setBrush(color);
        painter->drawEllipse(markerRect);

    } else if (state == RadioOff) {
        renderBoxShadow(painter, frameRect, 0, 1, 2, radius, background);
        if (outlineOff > 0)
            renderOutline(painter, frameRect, radius, outlineOff);

        painter->setBrush(mouseOver ? background.lighter(110) : background);
        painter->drawEllipse(frameRect);

    } else if (state == RadioAnimated) {
        // the easing curve goes past 1 before it settles, make it more elastic
        if (animation > 1)
            animation = 1 + 2.1 * (animation - 1);

        // only the size and the position can overshoot, there are no colors above 1
        const qreal progress(qBound(0.0, animation, 1.0));
        const qreal opacity(painter->opacity());
        const QColor highlight(palette.color(QPalette::Highlight));
        const bool visible(progress > 0.02); // unchecking spends most of the time close to 0

        // radioOff shadow fade
        if (progress < 1) {
            painter->setOpacity(opacity * (1 - progress));
            renderBoxShadow(painter, frameRect, 0, 1, 2, radius, background);
        }

        if (StyleConfigData::sunkenEffect())
            frameRect.translate(-animation, -animation);

        // radioOn shadow fade
        if (visible) {
            painter->setOpacity(opacity * progress);
            renderBoxShadow(painter, frameRect, 0, 1, 4, radius, progress < 1 ? background : highlight);
        }
        painter->setOpacity(opacity);

        const int outline(qRound((1 - progress) * outlineOff + progress * outlineOn));
        if (outline > 0)
            renderOutline(painter, frameRect, radius, outline);

        // a single ellipse in the resulting color is faster than two translucent ones
        painter->setBrush(KColorUtils::mix(mouseOver ? background.lighter(110) : background, mouseOver ? highlight.lighter(110) : highlight, progress));
        painter->drawEllipse(frameRect);

        if (visible) {
            // inner ellipse
            const QPointF markerRadius(animation * (frameRect.width() / 2 - 4), animation * (frameRect.height() / 2 - 4));
            const QRectF markerRect(frameRect.center() - markerRadius, frameRect.center() + markerRadius);

            // same as the outline of RadioOn, but faster
            painter->setBrush(QColor(0, 0, 0, qRound(35 * progress)));
            painter->drawEllipse(markerRect.adjusted(-1, -1, 1, 1));

            painter->setBrush(color);
            painter->drawEllipse(markerRect);
        }
    }
    if (darkTheme)
        topHighlight(painter, frameRect, frameRect.width() / 2, palette);
}

//______________________________________________________________________________
void Helper::renderSliderGroove(QPainter *painter, const QRect &rect, const QColor &color) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);
    const qreal radius(0.5 * static_cast<qreal>(Metrics::Slider_GrooveThickness));

    // content
    if (color.isValid()) {
        if (color.alpha() == 255) {
            QColor c = color;
            QLinearGradient gradient(rect.topLeft(), rect.bottomRight());

            c.setHsv(color.hue() < 5 ? 0 : color.hue() - 5, color.saturation(), color.value());
            gradient.setColorAt(0, c);

            c.setHsv(color.hue() + 5, color.saturation(), color.value());
            gradient.setColorAt(1, c);

            painter->setBrush(gradient);
        } else
            painter->setBrush(color);

        painter->setPen(Qt::NoPen);
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderDialGroove(QPainter *painter, const QRect &rect, const QColor &color, qreal first, qreal last) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);

    // content
    if (color.isValid()) {
        const qreal penWidth(Metrics::Slider_GrooveThickness - 2);
        const QRectF grooveRect(rect.adjusted(penWidth / 2, penWidth / 2, -penWidth / 2, -penWidth / 2));

        // setup angles
        const int angleStart(first * 180 * 16 / M_PI);
        const int angleSpan((last - first) * 180 * 16 / M_PI);

        // setup pen
        if (angleSpan != 0) {
            QPen pen(color, penWidth);
            pen.setCapStyle(Qt::RoundCap);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            painter->drawArc(grooveRect, angleStart, angleSpan);
        }
    }
}

//______________________________________________________________________________
void Helper::renderDialContents(QPainter *painter, const QRect &rect, const QColor &color, qreal first, qreal second) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);

    // content
    if (color.isValid()) {
        // setup groove rect
        const qreal penWidth(Metrics::Slider_GrooveThickness);
        const QRectF grooveRect(rect.adjusted(penWidth / 2, penWidth / 2, -penWidth / 2, -penWidth / 2));

        // setup angles
        const int angleStart(first * 180 * 16 / M_PI);
        const int angleSpan((second - first) * 180 * 16 / M_PI);

        // setup pen
        if (angleSpan != 0) {
            QPen pen(color, penWidth);
            pen.setCapStyle(Qt::RoundCap);
            painter->setPen(pen);
            painter->setBrush(Qt::NoBrush);
            painter->drawArc(grooveRect, angleStart, angleSpan);
        }
    }
}

//______________________________________________________________________________
void Helper::renderSliderHandle(QPainter *painter, const QRect &rect, const QColor &color, const QPalette &palette, const bool focus, bool sunken, const QImage &behind) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    // copy rect
    QRectF frameRect(rect);
    frameRect.adjust(3, 3, -3, -3);

    // remove the groove
    if (!behind.isNull())
        restorePixels(painter, deviceRect(painter, rect), behind, frameRect, frameRect.width() / 2, color);

    // shadow
    if (!sunken) {
        renderEllipseShadow(painter,
                            frameRect,
                            focus ? QColor(0, 0, 0) : QColor(0, 0, 0),
                            5,
                            2,
                            5,
                            0,
                            1,
                            true,
                            20,
                            color,
                            frameRect);
    }

    painter->setPen(Qt::NoPen);

    // set brush
    if (color.isValid())
        painter->setBrush(color);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    painter->drawEllipse(frameRect);

    topHighlight(painter, frameRect, frameRect.width() / 2, palette);
}

//______________________________________________________________________________
void Helper::renderProgressBarGroove(QPainter *painter, const QRect &rect, const QColor &color) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);

    const qreal radius(0.5 * static_cast<qreal>(Metrics::ProgressBar_Thickness));

    // content
    if (color.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderProgressBarBusyContents(QPainter *painter,
                                           const QRect &rect,
                                           const QColor &first,
                                           const QColor &second,
                                           bool horizontal,
                                           bool reverse,
                                           int progress) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);
    const qreal radius(0.5 * static_cast<qreal>(Metrics::ProgressBar_Thickness));

    // setup brush
    QPixmap pixmap(horizontal ? 2 * Metrics::ProgressBar_BusyIndicatorSize : 1, horizontal ? 1 : 2 * Metrics::ProgressBar_BusyIndicatorSize);
    pixmap.fill(second);
    if (horizontal) {
        QPainter painter(&pixmap);
        painter.setBrush(first);
        painter.setPen(Qt::NoPen);

        progress %= 2 * Metrics::ProgressBar_BusyIndicatorSize;
        if (reverse)
            progress = 2 * Metrics::ProgressBar_BusyIndicatorSize - progress - 1;
        painter.drawRect(QRect(0, 0, Metrics::ProgressBar_BusyIndicatorSize, 1).translated(progress, 0));

        if (progress > Metrics::ProgressBar_BusyIndicatorSize) {
            painter.drawRect(QRect(0, 0, Metrics::ProgressBar_BusyIndicatorSize, 1).translated(progress - 2 * Metrics::ProgressBar_BusyIndicatorSize, 0));
        }

    } else {
        QPainter painter(&pixmap);
        painter.setBrush(first);
        painter.setPen(Qt::NoPen);

        progress %= 2 * Metrics::ProgressBar_BusyIndicatorSize;
        progress = 2 * Metrics::ProgressBar_BusyIndicatorSize - progress - 1;
        painter.drawRect(QRect(0, 0, 1, Metrics::ProgressBar_BusyIndicatorSize).translated(0, progress));

        if (progress > Metrics::ProgressBar_BusyIndicatorSize) {
            painter.drawRect(QRect(0, 0, 1, Metrics::ProgressBar_BusyIndicatorSize).translated(0, progress - 2 * Metrics::ProgressBar_BusyIndicatorSize));
        }
    }

    painter->setPen(Qt::NoPen);
    painter->setBrush(pixmap);
    painter->drawRoundedRect(baseRect, radius, radius);
}

//______________________________________________________________________________
void Helper::renderScrollBarHandle(QPainter *painter, const QRectF &rect, const QColor &color) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QRectF baseRect(rect);
    const qreal radius(0.5 * std::min({baseRect.width(), baseRect.height()}));

    // content
    if (color.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRoundedRect(baseRect, radius, radius);
    }
}

//______________________________________________________________________________
void Helper::renderScrollBarBorder(QPainter *painter, const QRect &rect, const QColor &color) const
{
    // content
    if (color.isValid()) {
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawRect(rect);
    }
}

//______________________________________________________________________________
void Helper::renderTabBarTab(QPainter *painter, const QRect &rect, const QColor &color, Corners corners) const
{
    // setup painter
    painter->setRenderHint(QPainter::Antialiasing, true);

    QRectF frameRect(rect);
    qreal radius(frameRadius(PenWidth::NoPen, -1));

    painter->setPen(Qt::NoPen);

    // brush
    if (color.isValid())
        painter->setBrush(color);
    else
        painter->setBrush(Qt::NoBrush);

    // render
    QPainterPath path(roundedPath(frameRect, corners, radius));
    painter->drawPath(path);
}

//______________________________________________________________________________
void Helper::renderArrow(QPainter *painter, const QRect &rect, const QColor &color, ArrowOrientation orientation) const
{
    // define polygon
    QPolygonF arrow;
    switch (orientation) {
    /* The inner points of the normal arrows are not on half pixels because
     * they need to have an even width (up/down) or height (left/right).
     * An even width/height makes them easier to align with other UI elements.
     */
    case ArrowUp:
        arrow = QVector<QPointF>{QPointF(-4.5, 1.5), QPointF(0, -3), QPointF(4.5, 1.5)};
        break;
    case ArrowDown:
        arrow = QVector<QPointF>{QPointF(-4.5, -1.5), QPointF(0, 3), QPointF(4.5, -1.5)};
        break;
    case ArrowLeft:
        arrow = QVector<QPointF>{QPointF(1.5, -4.5), QPointF(-3, 0), QPointF(1.5, 4.5)};
        break;
    case ArrowRight:
        arrow = QVector<QPointF>{QPointF(-1.5, -4.5), QPointF(3, 0), QPointF(-1.5, 4.5)};
        break;
    case ArrowDown_Small:
        arrow = QVector<QPointF>{QPointF(1.5, 3.5), QPointF(3.5, 5.5), QPointF(5.5, 3.5)};
        break;
    default:
        break;
    }

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing);
    painter->translate(QRectF(rect).center());
    painter->setBrush(Qt::NoBrush);
    QPen pen(color, PenWidth::Symbol);
    pen.setCapStyle(Qt::SquareCap);
    pen.setJoinStyle(Qt::MiterJoin);
    painter->setPen(pen);
    painter->drawPolyline(arrow);
    painter->restore();
}

//______________________________________________________________________________
void Helper::renderDecorationButton(QPainter *painter, const QRect &rect, const QColor &color, ButtonType buttonType, bool inverted) const
{
    painter->save();
    painter->setViewport(rect);
    painter->setWindow(0, 0, 18, 18);
    painter->setRenderHints(QPainter::Antialiasing);

    // initialize pen
    QPen pen;
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);

    if (inverted) {
        // render circle
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawEllipse(QRectF(0, 0, 18, 18));

        // take out the inner part
        painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
        painter->setBrush(Qt::NoBrush);
        pen.setColor(Qt::black);

    } else {
        painter->setBrush(Qt::NoBrush);
        pen.setColor(color);
    }

    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::MiterJoin);
    pen.setWidthF(PenWidth::Symbol * qMax(1.0, 18.0 / rect.width()));
    painter->setPen(pen);

    switch (buttonType) {
    case ButtonClose: {
        painter->drawLine(QPointF(5, 5), QPointF(13, 13));
        painter->drawLine(13, 5, 5, 13);
        break;
    }

    case ButtonMaximize: {
        painter->drawPolyline(QVector<QPointF>{QPointF(4, 11), QPointF(9, 6), QPointF(14, 11)});
        break;
    }

    case ButtonMinimize: {
        painter->drawPolyline(QVector<QPointF>{QPointF(4, 7), QPointF(9, 12), QPointF(14, 7)});
        break;
    }

    case ButtonRestore: {
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->drawPolygon(QVector<QPointF>{QPointF(4.5, 9), QPointF(9, 4.5), QPointF(13.5, 9), QPointF(9, 13.5)});
        break;
    }

    default:
        break;
    }

    painter->restore();
}

//______________________________________________________________________________
void Helper::renderTransparentArea(QPainter *painter, const QRect &rect) const
{
    painter->setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter->fillRect(rect, Qt::black);
    painter->setCompositionMode(QPainter::CompositionMode_SourceOver);
}

//______________________________________________________________________________
bool Helper::isX11()
{
#if DARKLY_HAVE_X11
    static const bool s_isX11 = KWindowSystem::isPlatformX11();
    return s_isX11;
#endif

    return false;
}

//______________________________________________________________________________
bool Helper::isWayland()
{
    static const bool s_isWayland = KWindowSystem::isPlatformWayland();
    return s_isWayland;
}

//______________________________________________________________________________
QRectF Helper::strokedRect(const QRectF &rect, const qreal penWidth) const
{
    /* With a pen stroke width of 1, the rectangle should have each of its
     * sides moved inwards by half a pixel. This allows the stroke to be
     * pixel perfect instead of blurry from sitting between pixels and
     * prevents the rectangle with a stroke from becoming larger than the
     * original size of the rectangle.
     */
    qreal adjustment = 0.5 * penWidth;
    return QRectF(rect).adjusted(adjustment, adjustment, -adjustment, -adjustment);
}

//______________________________________________________________________________
QPainterPath Helper::roundedPath(const QRectF &rect, Corners corners, qreal radius) const
{
    QPainterPath path;

    // simple cases
    if (corners == 0) {
        path.addRect(rect);
        return path;
    }

    if (corners == AllCorners) {
        path.addRoundedRect(rect, radius, radius);
        return path;
    }

    const QSizeF cornerSize(2 * radius, 2 * radius);

    // rotate counterclockwise
    // top left corner
    if (corners & CornerTopLeft) {
        path.moveTo(rect.topLeft() + QPointF(radius, 0));
        path.arcTo(QRectF(rect.topLeft(), cornerSize), 90, 90);

    } else
        path.moveTo(rect.topLeft());

    // bottom left corner
    if (corners & CornerBottomLeft) {
        path.lineTo(rect.bottomLeft() - QPointF(0, radius));
        path.arcTo(QRectF(rect.bottomLeft() - QPointF(0, 2 * radius), cornerSize), 180, 90);

    } else
        path.lineTo(rect.bottomLeft());

    // bottom right corner
    if (corners & CornerBottomRight) {
        path.lineTo(rect.bottomRight() - QPointF(radius, 0));
        path.arcTo(QRectF(rect.bottomRight() - QPointF(2 * radius, 2 * radius), cornerSize), 270, 90);

    } else
        path.lineTo(rect.bottomRight());

    // top right corner
    if (corners & CornerTopRight) {
        path.lineTo(rect.topRight() + QPointF(0, radius));
        path.arcTo(QRectF(rect.topRight() - QPointF(2 * radius, 0), cornerSize), 0, 90);

    } else
        path.lineTo(rect.topRight());

    path.closeSubpath();
    return path;
}

//________________________________________________________________________________________________________
bool Helper::compositingActive() const
{
#if DARKLY_HAVE_X11
    if (isX11()) {
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        return KWindowSystem::compositingActive();
#elif __has_include(<KX11Extras>)
        return KX11Extras::compositingActive();
#endif
    }
#endif

    return true;
}

//____________________________________________________________________
bool Helper::hasAlphaChannel(const QWidget *widget) const
{
    return compositingActive() && widget && widget->testAttribute(Qt::WA_TranslucentBackground);
}

//____________________________________________________________________
bool Helper::shouldWindowHaveAlpha(const QPalette &palette, bool isDolphin) const
{
    if (_activeTitleBarColor.alphaF() < 1.0 || (StyleConfigData::dolphinSidebarOpacity() < 100 && isDolphin)
        || (StyleConfigData::dolphinViewOpacity() < 100 && isDolphin) || palette.color(QPalette::Window).alpha() < 255) {
        return true;
    }
    return false;
}

//______________________________________________________________________________________
qreal Helper::devicePixelRatio(const QPixmap &pixmap) const
{
    return pixmap.devicePixelRatio();
}

QPixmap Helper::coloredIcon(const QIcon &icon, const QPalette &palette, const QSize &size, qreal devicePixelRatio, QIcon::Mode mode, QIcon::State state)
{
    const QPalette activePalette = KIconLoader::global()->customPalette();
    const bool changePalette = activePalette != palette;
    if (changePalette) {
        KIconLoader::global()->setCustomPalette(palette);
    }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    const QPixmap pixmap = icon.pixmap(size, devicePixelRatio, mode, state);
#else
    Q_UNUSED(devicePixelRatio);
    const QPixmap pixmap = icon.pixmap(size, mode, state);
#endif
    if (changePalette) {
        if (activePalette == QPalette()) {
            KIconLoader::global()->resetPalette();
        } else {
            KIconLoader::global()->setCustomPalette(activePalette);
        }
    }
    return pixmap;
}

bool Helper::shouldDrawToolsArea(const QWidget *widget) const
{
    if (!widget) {
        return false;
    }
    static bool isAuto = false;
    static QString borderSize;
    if (!_cachedAutoValid) {
        KConfigGroup kdecorationGroup(_config->group(QStringLiteral("org.kde.kdecoration3")));
        isAuto = kdecorationGroup.readEntry("BorderSizeAuto", true);
        borderSize = kdecorationGroup.readEntry("BorderSize", "Normal");
        _cachedAutoValid = true;
    }
    if (isAuto) {
        auto window = widget->window();
        if (qobject_cast<const QDialog *>(widget)) {
            return true;
        }
        if (window) {
            auto handle = window->windowHandle();
            if (handle) {
                auto toolbar = qobject_cast<const QToolBar *>(widget);
                if (toolbar) {
                    if (toolbar->isFloating()) {
                        return false;
                    }
                }
                return true;
            }
        } else {
            return false;
        }
    }
    if (borderSize != "None" && borderSize != "NoSides") {
        return false;
    }
    return true;
}

//______________________________________________________________________________________
QColor Helper::transparentBarBgColor(QColor bgColor, QPainter *painter, const QRect &rect, BarType barType, const QWidget *widget) const
{
    if (effectiveOpacity(0, widget) == 100) {
        // inactive window with OpaqueInactiveWindows
        bgColor.setAlphaF(1.0);
        return bgColor;
    }

    switch (barType) {
    case BarType::MenuBar: {
        if (StyleConfigData::menuBarOpacity() == 100) {
            // opacity is at 100%
            bgColor.setAlphaF(1.0);
        } else if (StyleConfigData::menuBarOpacity() == 0) {
            // fully transparent
            bgColor.setAlphaF(0.0);
            renderTransparentArea(painter, rect);
        } else if (StyleConfigData::menuBarOpacity() < 100 && StyleConfigData::menuBarOpacity() > 0) {
            // lower the opacity
            bgColor.setAlphaF(StyleConfigData::menuBarOpacity() / 100.0);
            renderTransparentArea(painter, rect);
        }
        return bgColor;
    }
    case BarType::ToolBar: {
        if (StyleConfigData::toolBarOpacity() == 100) {
            // opacity is at 100%
            bgColor.setAlphaF(1.0);
        } else if (StyleConfigData::toolBarOpacity() == 0) {
            // fully transparent
            bgColor.setAlphaF(0.0);
            renderTransparentArea(painter, rect);
        } else if (StyleConfigData::toolBarOpacity() < 100 && StyleConfigData::toolBarOpacity() > 0) {
            // lower the opacity
            bgColor.setAlphaF(StyleConfigData::toolBarOpacity() / 100.0);
            renderTransparentArea(painter, rect);
        }
        return bgColor;
    }
    case BarType::TabBar: {
        if (StyleConfigData::tabBarOpacity() == 100) {
            // opacity is at 100%
            bgColor.setAlphaF(1.0);
        } else if (StyleConfigData::tabBarOpacity() == 0) {
            // fully transparent
            bgColor.setAlphaF(0.0);
            renderTransparentArea(painter, rect);
        } else if (StyleConfigData::tabBarOpacity() < 100 && StyleConfigData::tabBarOpacity() > 0) {
            // lower the opacity
            bgColor.setAlphaF(StyleConfigData::tabBarOpacity() / 100.0);
            renderTransparentArea(painter, rect);
        }
        return bgColor;
    }
    default:
        return bgColor;
    }
}
} // namespace
