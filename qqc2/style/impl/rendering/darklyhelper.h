/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYHELPER_H
#define DARKLYHELPER_H

#include "darkly.h"
#include "darklypalette.h"
#include "darklystyleconfigdata.h"

#include <QCache>
#include <QImage>
#include <QList>
#include <QPainterPath>
#include <QPixmap>

class QPainter;

namespace Darkly
{

/**
 * Paints everything that the widget style paints, with the same code.
 *
 * This is the part of kstyle/darklyhelper.cpp in https://github.com/Bali10050/Darkly that does not depend on QtWidgets.
 * The functions have been kept as they are, so that changes can be merged from there. What has been changed is
 * - the palette, see StylePalette
 * - the blur effect of the shadows, see blurredShadow
 *
 * It must only be used in the GUI thread
 */
class Helper
{
public:
    //*@name color utilities
    //@{

    //* add alpha channel multiplier to color
    QColor alphaColor(QColor color, qreal alpha) const;

    //* mouse over color
    QColor hoverColor(const StylePalette &palette) const
    {
        return palette.hover;
    }

    //* focus color
    QColor focusColor(const StylePalette &palette) const
    {
        return palette.focus;
    }

    //* frame outline color, using animations
    QColor
    frameOutlineColor(const StylePalette &, bool mouseOver = false, bool hasFocus = false, qreal opacity = OpacityInvalid, AnimationMode = AnimationNone) const;

    //* frame background color
    QColor frameBackgroundColor(const StylePalette &palette) const
    {
        return frameBackgroundColor(palette, palette.currentColorGroup());
    }

    //* frame background color
    QColor frameBackgroundColor(const StylePalette &, QPalette::ColorGroup) const;

    //* arrow outline color
    QColor arrowColor(const StylePalette &, QPalette::ColorGroup, QPalette::ColorRole) const;

    //* arrow outline color
    QColor arrowColor(const StylePalette &palette, QPalette::ColorRole role) const
    {
        return arrowColor(palette, palette.currentColorGroup(), role);
    }

    //* arrow outline color, using animations
    QColor arrowColor(const StylePalette &, bool mouseOver, bool hasFocus, qreal opacity = OpacityInvalid, AnimationMode = AnimationNone) const;

    //* button panel color, using animations
    QColor buttonBackgroundColor(const StylePalette &,
                                 bool mouseOver,
                                 bool hasFocus,
                                 bool sunken,
                                 qreal opacity = OpacityInvalid,
                                 AnimationMode = AnimationNone) const;

    //* tool button color
    QColor
    toolButtonColor(const StylePalette &, bool mouseOver, bool hasFocus, bool sunken, qreal opacity = OpacityInvalid, AnimationMode = AnimationNone) const;

    //* scrollbar handle color, using animations
    QColor scrollBarHandleColor(const StylePalette &, bool mouseOver, bool hasFocus, qreal opacity = OpacityInvalid, AnimationMode = AnimationNone) const;

    //* separator color
    QColor separatorColor(const StylePalette &) const;

    //* window text color with the given alpha
    QColor textTintColor(const StylePalette &, int alpha) const;

    //* top highlight color, text tint on dark themes and white on light themes
    QColor shineColor(const StylePalette &) const;

    //* make the backgrounds of disabled and inactive widgets as translucent as the ones of active widgets
    void keepTranslucent(QPalette &) const;

    //* returns true if a given palette has dark colors
    bool isDarkTheme(const StylePalette &palette) const
    {
        return qGray(palette.color(QPalette::Window).rgb()) > 110 ? false : true;
    }

    //@}

    //*@name rendering utilities
    //@{

    //* focus line
    void renderFocusLine(QPainter *, const QRect &, const QColor &) const;

    //* generic frame
    void renderFrame(QPainter *, const QRect &, const QColor &color, const bool enabled = true, const bool isWindow = false) const;

    //* what is around of the background of a frame, see renderFrame
    void renderFrameShadow(QPainter *, const QRect &, const QColor &color, const bool enabled = true, const bool isWindow = false) const;

    //* menu frame
    void renderMenuFrame(QPainter *, const QRect &, const QColor &color, const QColor &outline, bool roundCorners = true) const;

    //* rectangle of a widget, aligned to device pixels. Antialiased edges would be cut off at fractional scale factors otherwise
    QRectF alignedRect(const QPainter *, const QRect &) const;

    //* the device pixels of a widget with the given rectangle. Empty if there are none, because the painter is rotated for example
    QRect deviceRect(const QPainter *, const QRect &) const;

    //* copy of the given device pixels
    QImage copyPixels(const QPainter *, const QRect &deviceRect) const;

    //* put the copied pixels back where a translucent \p background with rounded corners is going to be painted in \p covered.
    //* Its straight edges have to be aligned to device pixels, circles can be anywhere
    void restorePixels(QPainter *, const QRect &deviceRect, QImage pixels, const QRectF &covered, const qreal radius, const QColor &background) const;

    //* outline for widgets
    void renderOutline(QPainter *painter, const QRectF &rect, const int radius, const int outlineStrength) const;

    //* shadow for widgets
    void renderBoxShadow(QPainter *painter, const QRectF &rect, const int xOffset, const int yOffset, const int blurRadius, const int cornerRadius) const
    {
        renderBoxShadow(painter, rect, xOffset, yOffset, blurRadius, cornerRadius, QColor(), QRectF(), 0);
    }

    //* shadow for widgets that paint a \p background as large as their shadow
    /**
    It starts at the edge of the background. There is nothing below, because translucent colors would reveal it
    */
    void renderBoxShadow(QPainter *painter,
                         const QRectF &rect,
                         const int xOffset,
                         const int yOffset,
                         const int blurRadius,
                         const int cornerRadius,
                         const QColor &background) const
    {
        renderBoxShadow(painter, rect, xOffset, yOffset, blurRadius, cornerRadius, background, rect, cornerRadius);
    }

    //* shadow for widgets that paint a \p background with rounded \p corners in the rectangle \p covered
    void renderBoxShadow(QPainter *,
                         const QRectF &,
                         const int xOffset,
                         const int yOffset,
                         const int blurRadius,
                         const int cornerRadius,
                         const QColor &background,
                         const QRectF &covered,
                         const qreal coveredRadius,
                         const Corners corners = AllCorners) const;

    //* shadow for ellipses
    void renderEllipseShadow(QPainter *,
                             const QRectF &,
                             QColor color,
                             const int size,
                             const float param1,
                             const float param2,
                             const int xOffset,
                             const int yOffset,
                             const bool outline = false,
                             const int outlineStrength = 0) const;

    //* shadow for ellipses that paint a \p background, there is nothing below of what is \p covered
    void renderEllipseShadow(QPainter *,
                             const QRectF &,
                             const QColor &color,
                             const int size,
                             const float param1,
                             const float param2,
                             const int xOffset,
                             const int yOffset,
                             const bool outline,
                             const int outlineStrength,
                             const QColor &background,
                             const QRectF &covered) const;

    //* top outline highlight in dark themes
    void topHighlight(QPainter *, const QRectF &, const qreal radius, const StylePalette &) const;
    void topHighlight(QPainter *, const QRectF &, Corners, const qreal radius, const StylePalette &) const;
    void renderOutlineLine(QPainter *, const QRectF &, const StylePalette &, Qt::Edges anchoredEdges = Qt::Edges(), Qt::Edges trimmedEdges = Qt::Edges()) const;

    //* button frame
    void renderButtonFrame(QPainter *,
                           const QRect &,
                           const QColor &color,
                           const StylePalette &palette,
                           const bool focus,
                           const bool sunken,
                           const bool mouseOver,
                           const bool enabled,
                           const AnimationMode mode = AnimationNone,
                           const qreal opacity = OpacityInvalid) const;

    //* toolbutton frame
    void renderToolButtonFrame(QPainter *, const QRect &, const QColor &color, bool sunken) const;

    //* selection frame
    void renderSelection(QPainter *, const QRect &, const QColor &, Corners) const;

    //* separator
    void renderSeparator(QPainter *, const QRect &, const QColor &, bool vertical = false) const;

    //* line edit
    void renderLineEdit(QPainter *,
                        const QRect &,
                        const StylePalette &,
                        const QColor &background,
                        const QColor &outline,
                        const bool hasFocus,
                        const bool enabled,
                        const AnimationMode mode,
                        const qreal opacity) const;

    //* group box
    void renderGroupBox(QPainter *, const QRect &, const QColor &color, const bool mouseOver) const;

    //* checkbox
    void renderCheckBox(QPainter *,
                        const QRect &,
                        const StylePalette &,
                        const bool isInMenu,
                        bool sunken,
                        const bool mouseOver,
                        CheckBoxState state,
                        qreal animation = OpacityInvalid,
                        const qreal progress = OpacityInvalid) const;

    //* radio button
    void renderRadioButton(QPainter *,
                           const QRect &,
                           const StylePalette &,
                           const bool mouseOver,
                           bool sunken,
                           RadioButtonState state,
                           const bool isInMenu,
                           qreal animation = OpacityInvalid) const;

    //* slider groove
    void renderSliderGroove(QPainter *, const QRect &, const QColor &) const;

    //* slider handle
    //* \p behind is a copy of the pixels in \p rect without the groove, which would be visible through translucent handles otherwise
    void renderSliderHandle(QPainter *, const QRect &rect, const QColor &, const StylePalette &, const bool focus, bool sunken, const QImage &behind) const;

    //* dial groove
    void renderDialGroove(QPainter *, const QRect &, const QColor &, qreal first, qreal last) const;

    //* dial groove
    void renderDialContents(QPainter *, const QRect &, const QColor &, qreal first, qreal second) const;

    //* progress bar groove
    void renderProgressBarGroove(QPainter *, const QRect &, const QColor &) const;

    //* progress bar contents
    void renderProgressBarContents(QPainter *painter, const QRect &rect, const QColor &color) const
    {
        return renderProgressBarGroove(painter, rect, color);
    }

    //* progress bar contents (animated)
    void renderProgressBarBusyContents(QPainter *painter,
                                       const QRect &rect,
                                       const QColor &first,
                                       const QColor &second,
                                       bool horizontal,
                                       bool reverse,
                                       qreal progress) const;

    //* scrollbar groove
    void renderScrollBarGroove(QPainter *painter, const QRect &rect, const QColor &color) const
    {
        return renderScrollBarHandle(painter, rect, color);
    }

    //* scrollbar handle
    void renderScrollBarHandle(QPainter *, const QRectF &, const QColor &) const;

    //* separator between scrollbar and contents
    void renderScrollBarBorder(QPainter *, const QRect &, const QColor &) const;

    //* tabbar tab
    void renderTabBarTab(QPainter *, const QRect &, const QColor &color, Corners) const;

    //* generic arrow
    void renderArrow(QPainter *, const QRect &, const QColor &, ArrowOrientation) const;

    //@}

    //* frame radius
    qreal frameRadius(const int penWidth = PenWidth::NoPen, const qreal bias = 0) const
    {
        return qMax((_radius >= 0 ? _radius : StyleConfigData::cornerRadius()) - (0.5 * penWidth) + bias, 0.0);
    }

    //* uses another frame radius for as long as it exists, unless the radius is negative
    class RadiusOverride
    {
    public:
        RadiusOverride(const Helper &helper, const qreal radius)
            : _helper(helper)
        {
            _helper._radius = radius;
        }

        ~RadiusOverride()
        {
            _helper._radius = -1;
        }

        Q_DISABLE_COPY_MOVE(RadiusOverride)

    private:
        const Helper &_helper;
    };

    //* part of a widget that is used by renderFrame. The background is one pixel larger
    QRect frameRect(const QRect &, const bool isWindow = false) const;

    //* radius of the contents of a frame, which are one pixel smaller than its background
    qreal frameContentsRadius() const;

    //* additional margin that keeps rectangular contents inside of the rounded corners of a frame
    int frameCornerMargin() const;

    //* return a QRectF with the appropriate size for a rectangle with a pen stroke
    QRectF strokedRect(const QRectF &rect, const qreal penWidth = PenWidth::Frame) const;

    //* return rounded path in a given rect, with only selected corners rounded, and for a given radius
    QPainterPath roundedPath(const QRectF &, Corners, qreal) const;

protected:
    //* line edit, one renderer per focus animation style
    void renderLineEditFade(QPainter *,
                            const QRect &,
                            const StylePalette &,
                            const QColor &background,
                            const QColor &outline,
                            const bool hasFocus,
                            const bool enabled,
                            const AnimationMode mode,
                            const qreal opacity) const;

    void renderLineEditWipe(QPainter *,
                            const QRect &,
                            const StylePalette &,
                            const QColor &background,
                            const QColor &outline,
                            const bool hasFocus,
                            const bool enabled,
                            const AnimationMode mode,
                            const qreal opacity) const;

    void renderLineEditWipeLayer(QPainter *,
                                 const QRect &rect,
                                 const QRectF &frameRect,
                                 const QColor &background,
                                 const QColor &outline,
                                 const qreal radius,
                                 const qreal backgroundRadius,
                                 const qreal progress,
                                 const qreal layerOpacity,
                                 const int outlineGrow) const;

    //* outline of a focused line edit, the \p background is going to be painted in \p frameRect
    void renderLineEditOutline(QPainter *,
                               const QRectF &,
                               const qreal radius,
                               const QColor &color,
                               const QColor &background,
                               const QRectF &frameRect,
                               const qreal frameRadius) const;

    //* pixmap from the cache, or the image that is returned by \p render
    template<class Render>
    QPixmap cachedPixmap(const QList<int> &key, const Render &render) const;

    //* blurred box
    void renderBox(QPainter *,
                   const QRectF &,
                   const qreal radius,
                   const QColor &color,
                   const int blurRadius,
                   const QColor &background,
                   const QRectF &covered,
                   const qreal coveredRadius,
                   const Corners corners) const;

private:
    //* see RadiusOverride
    mutable qreal _radius = -1;

    //* pixmaps are only rendered once. The size is in KiB
    mutable QCache<QList<int>, QPixmap> _pixmaps{4096};

    //* shapes of the highlight at the top of widgets
    mutable QCache<QList<int>, QPainterPath> _highlightPaths{256};
};

}

#endif
