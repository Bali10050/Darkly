#ifndef darkly_helper_h
#define darkly_helper_h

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

#include "config-darkly.h"
#include "darkly.h"
#include "darklyanimationdata.h"
#include "darklyopacity.h"
#include "darklystyleconfigdata.h"

#include "darklyshadowhelper.h"

#include <KColorScheme>
#include <KSharedConfig>
#include <KStatefulBrush>
#include <QCache>
#include <QIcon>
#include <QPainterPath>
#include <QPixmap>
#include <QToolBar>
#include <QVector>
#include <QWidget>

namespace Darkly
{
class PaletteChangedEventFilter;

//* darkly style helper class.
/** contains utility functions used at multiple places in both darkly style and darkly window decoration */
class Helper : public QObject
{
    Q_OBJECT

public:
    //* constructor
    explicit Helper(KSharedConfig::Ptr, QObject *parent = nullptr);

    //* destructor
    virtual ~Helper()
    {
    }

    //* load configuration
    virtual void loadConfig();

    //* pointer to shared config
    KSharedConfig::Ptr config() const;

    //*@name color utilities
    //@{

    //* add alpha channel multiplier to color
    QColor alphaColor(QColor color, qreal alpha) const;

    //* mouse over color
    QColor hoverColor(const QPalette &palette) const
    {
        return _viewHoverBrush.brush(palette).color();
    }

    //* focus color
    QColor focusColor(const QPalette &palette) const
    {
        return _viewFocusBrush.brush(palette).color();
    }

    //* negative text color (used for close button)
    QColor negativeText(const QPalette &palette) const
    {
        return _viewNegativeTextBrush.brush(palette).color();
    }

    //* alternate window background
    QColor windowAlternateBackground(const QPalette &palette) const
    {
        return _windowAlternateBackgroundBrush.brush(palette).color();
    }

    //* shadow
    QColor shadowColor(const QPalette &palette) const
    {
        return alphaColor(palette.color(QPalette::Shadow), 0.15);
    }

    //* titlebar color
    const QColor &titleBarColor(bool active) const
    {
        return active ? _activeTitleBarColor : _inactiveTitleBarColor;
    }

    //* titlebar text color
    const QColor &titleBarTextColor(bool active) const
    {
        return active ? _activeTitleBarTextColor : _inactiveTitleBarTextColor;
    }

    //* frame outline color, using animations
    QColor frameOutlineColor(const QPalette &,
                             bool mouseOver = false,
                             bool hasFocus = false,
                             qreal opacity = AnimationData::OpacityInvalid,
                             AnimationMode = AnimationNone) const;

    //* hover outline color, using animations
    QColor hoverOutlineColor(const QPalette &) const;

    //* focus outline color, using animations
    QColor buttonFocusOutlineColor(const QPalette &) const;

    //* hover outline color, using animations
    QColor buttonHoverOutlineColor(const QPalette &) const;

    //* side panel outline color, using animations
    QColor sidePanelOutlineColor(const QPalette &) const;

    //* frame background color
    QColor frameBackgroundColor(const QPalette &palette) const
    {
        return frameBackgroundColor(palette, palette.currentColorGroup());
    }

    //* frame background color
    QColor frameBackgroundColor(const QPalette &, QPalette::ColorGroup) const;

    //* arrow outline color
    QColor arrowColor(const QPalette &, QPalette::ColorGroup, QPalette::ColorRole) const;

    //* arrow outline color
    QColor arrowColor(const QPalette &palette, QPalette::ColorRole role) const
    {
        return arrowColor(palette, palette.currentColorGroup(), role);
    }

    //* arrow outline color, using animations
    QColor arrowColor(const QPalette &, bool mouseOver, bool hasFocus, qreal opacity = AnimationData::OpacityInvalid, AnimationMode = AnimationNone) const;

    //* button outline color, using animations
    QColor
    buttonOutlineColor(const QPalette &, bool mouseOver, bool hasFocus, qreal opacity = AnimationData::OpacityInvalid, AnimationMode = AnimationNone) const;

    //* button panel color, using animations
    QColor buttonBackgroundColor(const QPalette &,
                                 bool mouseOver,
                                 bool hasFocus,
                                 bool sunken,
                                 qreal opacity = AnimationData::OpacityInvalid,
                                 AnimationMode = AnimationNone) const;

    //* tool button color
    QColor toolButtonColor(const QPalette &,
                           bool mouseOver,
                           bool hasFocus,
                           bool sunken,
                           qreal opacity = AnimationData::OpacityInvalid,
                           AnimationMode = AnimationNone) const;

    //* slider outline color, using animations
    QColor
    sliderOutlineColor(const QPalette &, bool mouseOver, bool hasFocus, qreal opacity = AnimationData::OpacityInvalid, AnimationMode = AnimationNone) const;

    //* scrollbar handle color, using animations
    QColor
    scrollBarHandleColor(const QPalette &, bool mouseOver, bool hasFocus, qreal opacity = AnimationData::OpacityInvalid, AnimationMode = AnimationNone) const;

    //* checkbox indicator, using animations
    QColor
    checkBoxIndicatorColor(const QPalette &, bool mouseOver, bool active, qreal opacity = AnimationData::OpacityInvalid, AnimationMode = AnimationNone) const;

    //* separator color
    QColor separatorColor(const QPalette &) const;

    //* window text color with the given alpha
    QColor textTintColor(const QPalette &, int alpha) const;

    //* top highlight color, text tint on dark themes and white on light themes
    QColor shineColor(const QPalette &) const;

    //* merge active and inactive palettes based on ratio, for smooth enable state change transition
    QPalette disabledPalette(const QPalette &, qreal ratio) const;

    //* make the backgrounds of disabled and inactive widgets as translucent as the ones of active widgets
    void keepTranslucent(QPalette &) const;

    //@}

    //*@name rendering utilities
    //@{

    //* debug frame
    void renderDebugFrame(QPainter *, const QRect &) const;

    //* focus line
    void renderFocusLine(QPainter *, const QRect &, const QColor &) const;

    //* generic frame
    void renderFrame(QPainter *, const QRect &, const QColor &color, const bool enabled = true, const bool isWindow = false) const;

    //* side panel frame
    void renderSidePanelFrame(QPainter *, const QRect &, const QColor &outline, Side) const;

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
    void restorePixels(QPainter *,
                       const QRect &deviceRect,
                       QImage pixels,
                       const QRectF &covered,
                       const qreal radius,
                       const QColor &background) const;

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
    void topHighlight(QPainter *, const QRectF &, const qreal radius, const QPalette &) const;
    void topHighlight(QPainter *, const QRectF &, Corners, const qreal radius, const QPalette &) const;
    void renderOutlineLine(QPainter *, const QRectF &, const QPalette &, Qt::Edges anchoredEdges = Qt::Edges(), Qt::Edges trimmedEdges = Qt::Edges()) const;

    //* button frame
    void renderButtonFrame(QPainter *,
                           const QRect &,
                           const QColor &color,
                           const QPalette &palette,
                           const bool focus,
                           const bool sunken,
                           const bool mouseOver,
                           const bool enabled,
                           const AnimationMode mode = AnimationNone,
                           const qreal opacity = AnimationData::OpacityInvalid) const;

    //* toolbutton frame
    void renderToolButtonFrame(QPainter *, const QRect &, const QColor &color, bool sunken) const;

    //* toolbutton frame
    void renderToolBoxFrame(QPainter *, const QRect &, int tabWidth, const QColor &color) const;

    //* tab widget frame
    void renderTabWidgetFrame(QPainter *, const QRect &, const QColor &color, Corners corners) const;

    //* selection frame
    void renderSelection(QPainter *, const QRect &, const QColor &, Corners) const;

    //* separator
    void renderSeparator(QPainter *, const QRect &, const QColor &, bool vertical = false) const;

    //* line edit
    void renderLineEdit(QPainter *,
                        const QRect &,
                        const QPalette &,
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
                        const QPalette &,
                        const bool isInMenu,
                        bool sunken,
                        const bool mouseOver,
                        CheckBoxState state,
                        qreal animation = AnimationData::OpacityInvalid,
                        const qreal progress = AnimationData::OpacityInvalid) const;

    //* radio button
    void renderRadioButton(QPainter *,
                           const QRect &,
                           const QPalette &,
                           const bool mouseOver,
                           bool sunken,
                           RadioButtonState state,
                           const bool isInMenu,
                           qreal animation = AnimationData::OpacityInvalid) const;

    //* slider groove
    void renderSliderGroove(QPainter *, const QRect &, const QColor &) const;

    //* slider handle
    //* \p behind is a copy of the pixels in \p rect without the groove, which would be visible through translucent handles otherwise
    void renderSliderHandle(QPainter *, const QRect &rect, const QColor &, const QPalette &, const bool focus, bool sunken, const QImage &behind) const;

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
                                       int progress) const;

    //* scrollbar groove
    void renderScrollBarGroove(QPainter *painter, const QRect &rect, const QColor &color) const
    {
        return renderScrollBarHandle(painter, rect, color);
    }

    //* scrollbar handle
    void renderScrollBarHandle(QPainter *, const QRectF &, const QColor &) const;

    //* toolbar handle
    void renderToolBarHandle(QPainter *painter, const QRect &rect, const QColor &color) const
    {
        return renderProgressBarGroove(painter, rect, color);
    }

    //* separator between scrollbar and contents
    void renderScrollBarBorder(QPainter *, const QRect &, const QColor &) const;

    //* tabbar tab
    void renderTabBarTab(QPainter *, const QRect &, const QColor &color, Corners) const;

    //* generic arrow
    void renderArrow(QPainter *, const QRect &, const QColor &, ArrowOrientation) const;

    //* generic button (for mdi decorations, tabs and dock widgets)
    void renderDecorationButton(QPainter *, const QRect &, const QColor &, ButtonType, bool inverted) const;

    //* erase the alpha
    void renderTransparentArea(QPainter *, const QRect &) const;

    //@}

    //*@name compositing utilities
    //@{

    //* true if style was compiled for and is running on X11
    static bool isX11();

    //* true if running on platform Wayland
    static bool isWayland();

    //* returns true if compositing is active
    bool compositingActive() const;

    //* returns true if a given widget supports alpha channel
    bool hasAlphaChannel(const QWidget *) const;

    //* returns true if the window should have an alpha channel
    bool shouldWindowHaveAlpha(const QPalette &, bool isDolphin) const;

    //* returns true if a given palette has dark colors
    bool isDarkTheme(const QPalette &palette) const
    {
        return qGray(palette.color(QPalette::Window).rgb()) > 110 ? false : true;
    }

    //* returns true if the tools area should be drawn
    bool shouldDrawToolsArea(const QWidget *) const;

    //@}

    //* return device pixel ratio for a given pixmap
    virtual qreal devicePixelRatio(const QPixmap &) const;

    //* frame radius
    qreal frameRadius(const int penWidth = PenWidth::NoPen, const qreal bias = 0) const
    {
        return qMax(StyleConfigData::cornerRadius() - (0.5 * penWidth) + bias, 0.0);
    }

    //* part of a widget that is used by renderFrame. The background is one pixel larger
    QRect frameRect(const QRect &, const bool isWindow = false) const;

    //* radius of the contents of a frame, which are one pixel smaller than its background
    qreal frameContentsRadius() const;

    //* additional margin that keeps rectangular contents inside of the rounded corners of a frame
    int frameCornerMargin() const;

    //* only paint next to the given edges of a child widget. Uses the actual pixels of the widget at fractional scale factors
    void setClipAround(QPainter *, const QRect &, const Qt::Edges) const;

    //* frame radius with new pen width
    constexpr qreal frameRadiusForNewPenWidth(const qreal oldRadius, const int penWidth) const
    {
        return qMax(oldRadius - (0.5 * penWidth), 0.0);
    }

    //* return a QRectF with the appropriate size for a rectangle with a pen stroke
    QRectF strokedRect(const QRectF &rect, const qreal penWidth = PenWidth::Frame) const;

    //* return a QRectF with the appropriate size for a rectangle with a shadow around it
    QRectF shadowedRect(const QRectF &rect, const qreal shadowSize = PenWidth::Shadow) const
    {
        return rect.adjusted(shadowSize, shadowSize, -shadowSize, -shadowSize);
    }

    QPixmap coloredIcon(const QIcon &icon,
                        const QPalette &palette,
                        const QSize &size,
                        qreal devicePixelRatio,
                        QIcon::Mode mode = QIcon::Normal,
                        QIcon::State state = QIcon::Off);

    // MenuBar, ToolBar, TabBar background color opacity; widget is the bar being painted
    QColor transparentBarBgColor(QColor, QPainter *, const QRect &, BarType, const QWidget *widget = nullptr) const;

protected:
    //* return rounded path in a given rect, with only selected corners rounded, and for a given radius
    QPainterPath roundedPath(const QRectF &, Corners, qreal) const;

    //* line edit, one renderer per focus animation style
    void renderLineEditFade(QPainter *,
                            const QRect &,
                            const QPalette &,
                            const QColor &background,
                            const QColor &outline,
                            const bool hasFocus,
                            const bool enabled,
                            const AnimationMode mode,
                            const qreal opacity) const;

    void renderLineEditWipe(QPainter *,
                            const QRect &,
                            const QPalette &,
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
    QPixmap cachedPixmap(const QVector<int> &key, const Render &render) const;

    //* box with rounded corners that can be blurred, without the part that is \p covered by a \p background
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
    //* configuration
    KSharedConfig::Ptr _config;

    //*@name brushes
    //@{
    KStatefulBrush _viewFocusBrush;
    KStatefulBrush _viewHoverBrush;
    KStatefulBrush _viewNegativeTextBrush;
    KStatefulBrush _windowAlternateBackgroundBrush;
    //@}

    //* event filter
    PaletteChangedEventFilter *_eventFilter;

    //*@name windeco colors
    //@{
    QColor _activeTitleBarColor;
    QColor _activeTitleBarTextColor;
    QColor _inactiveTitleBarColor;
    QColor _inactiveTitleBarTextColor;
    //@}

    //* pixmaps are only rendered once. The size is in KiB
    mutable QCache<QVector<int>, QPixmap> _pixmaps{4096};

    //* shapes of the highlight at the top of widgets
    mutable QCache<QVector<int>, QPainterPath> _highlightPaths{256};

    mutable bool _cachedAutoValid = false;
    friend class ToolsAreaManager;
    friend class PaletteChangedEventFilter;
};

class PaletteChangedEventFilter : public QObject
{
    Q_OBJECT

public:
    explicit PaletteChangedEventFilter(Helper *);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    Helper *_helper;
};

}

#endif
