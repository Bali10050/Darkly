/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef PAINTEDITEM_H
#define PAINTEDITEM_H

#include "stylemanager.h"

#include <QBasicTimer>
#include <QImage>
#include <QMargins>
#include <QPointer>
#include <QQuickItem>

#include <array>
#include <atomic>
#include <memory>
#include <optional>

namespace Darkly
{

class FrameAnimation;
class StateAnimation;
class WindowSurface;

/**
 * Tells an item that its node is at a different position than the one it has been painted for.
 *
 * Nodes live in the render thread, and they can exist for longer than their item
 */
class PositionNotifier : public QObject
{
    Q_OBJECT

public:
    //* true until the item has reacted to the last signal
    std::atomic<bool> pending = false;

Q_SIGNALS:
    void moved();
};

/**
 * Base class of everything that is painted by Darkly's code.
 *
 * QtWidgets paints widgets directly into the window. Every pixel is painted exactly once, for the position of the widget on the
 * screen. To get the same result, this item
 * - paints an image with one pixel for each physical pixel, at any device pixel ratio
 * - takes into account that integer coordinates can be in the middle of a pixel if the ratio is fractional
 * - makes sure that the image is not placed between pixels, because it would be blurred otherwise
 *
 * The image is only painted again if something has changed. While there is an animation, this happens once per frame
 */
class PaintedItem : public QQuickItem
{
    Q_OBJECT
    QML_ANONYMOUS

    //*@name state of the control, same as QStyle::State
    //@{
    Q_PROPERTY(bool hovered MEMBER m_hovered NOTIFY stateChanged)
    Q_PROPERTY(bool sunken MEMBER m_sunken NOTIFY stateChanged)
    Q_PROPERTY(bool focused MEMBER m_focused NOTIFY stateChanged)
    Q_PROPERTY(bool on MEMBER m_on NOTIFY stateChanged)
    Q_PROPERTY(bool flat MEMBER m_flat NOTIFY stateChanged)
    Q_PROPERTY(bool mirrored MEMBER m_mirrored NOTIFY stateChanged)
    //@}

    //* part of a menu or of the list of a combobox. They are always active, even if their window is not
    Q_PROPERTY(bool popup MEMBER m_popup NOTIFY stateChanged)

    //* Input in front of something that has the color of a view as well, like a page or a card. It would not be visible there, so that it has
    //* the color of a window instead. This is not necessary in QtWidgets
    Q_PROPERTY(bool onView MEMBER m_onView NOTIFY stateChanged)

public:
    explicit PaintedItem(QQuickItem *parent = nullptr);
    ~PaintedItem() override;

Q_SIGNALS:
    void stateChanged();

protected:
    /**
     * Paint the item. The coordinates are the ones of the item, and everything outside of it is cut off
     * \param rect the area of the item. It is smaller than that if the image is going to be stretched
     */
    virtual void paint(QPainter *painter, const QRect &rect) = 0;

    //* update the animations, before anything is painted
    virtual void updateAnimations()
    {
    }

    //* false if there is nothing to paint
    virtual bool hasContents() const
    {
        return true;
    }

    /**
     * Margins with everything that is not the same in all rows or columns. The area between them can be stretched, so that large
     * items need neither time nor memory. An invalid size of the area disables this
     */
    virtual std::optional<QMargins> stretchMargins() const
    {
        return std::nullopt;
    }

    //* An area that hides everything below of it, although its color can be translucent
    struct Cutout {
        QColor color;
        std::array<qreal, 4> radii = {}; ///< of the corners, clockwise from the top left one
        int margin = 0; ///< between the edges of the item and the area
        bool inverted = false; ///< true if the area is everything outside of the rounded corners
    };

    /**
     * Nothing must shine through a translucent item that is on top of the contents of a window, same as with the floating status bar of
     * Dolphin. This replaces it by the color that was there before
     */
    virtual std::optional<Cutout> cutout() const
    {
        return std::nullopt;
    }

    //* The item can also be painted for something else, like its parent
    virtual QSizeF contentsSize() const
    {
        return size();
    }

    //* Margins around of the item that are painted as well, for shadows
    virtual QMargins paintMargins() const
    {
        return QMargins();
    }

    //* true for controls that do not have a background of their own
    virtual bool inheritsColors() const
    {
        return m_flat;
    }

    const Helper &helper() const
    {
        return StyleManager::self()->helper();
    }

    //* colors of the control, for its current state or the given one
    StylePalette palette() const
    {
        return palette(colorGroup());
    }
    StylePalette palette(QPalette::ColorGroup group) const;
    virtual QPalette::ColorGroup colorGroup() const;

    const StyleManager::Theme *theme() const
    {
        return m_theme;
    }

    //* The one of the theme, even if the item is disabled. Kirigami only copies the inherited one if it has been enabled before
    StyleManager::Theme::ColorSet colorSet() const;

    //* there is a better method for items in a QQuickWidget than QWindow::isActive
    bool isWindowActive() const;

    //*@name animations that repaint the item
    //@{
    StateAnimation *createAnimation();
    void addAnimation(FrameAnimation *animation);
    //@}

    //* horizontally mirror a rectangle in right-to-left layouts
    QRect visualRect(const QRect &bounds, const QRect &rect) const;

    void componentComplete() override;
    void updatePolish() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void timerEvent(QTimerEvent *event) override;
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;

    bool m_hovered = false;
    bool m_sunken = false;
    bool m_focused = false;
    bool m_popup = false;
    bool m_onView = false;
    bool m_on = false;
    bool m_flat = false;
    bool m_mirrored = false;

private:
    void setTheme(StyleManager::Theme *theme);
    void updateWindow(QQuickWindow *window);
    void requestPaint();
    void setCutout(const QColor &color, const QRect &rect, const std::array<qreal, 4> &radii = {}, bool inverted = false);

    //* paint the item for each frame while there is an animation
    void updateFrames();

    //* the position only makes a difference if the item would start at another part of a pixel
    void checkGeometry();

    //* the color of the window can change after the item has been painted
    void checkCutout();

    //* The contents of a control are moved by their parent if it is pressed, this should be visible in the same frame
    void setTrackedParent(QQuickItem *parent);

    /**
     * Position of the item in its image, in physical pixels. The image starts at a whole pixel, but the item might not. It is never
     * negative, because Qt rounds numbers in the middle between two integers away from zero
     */
    QPointF pixelOffset() const;

    //* size of the item. It is an integer as well, and there are no gaps between items next to each other
    QSize alignedSize() const;
    qreal scaleFactor() const;

    //* Horizontal and vertical scale factor of the scene. They can be a bit different from the one above
    QSizeF renderScale() const;

    QPointer<StyleManager::Theme> m_theme;
    QPointer<WindowSurface> m_window;
    QPointer<QQuickItem> m_trackedParent;
    QMetaObject::Connection m_widthConnection;
    QMetaObject::Connection m_heightConnection;
    QMetaObject::Connection m_frameConnection;
    QList<FrameAnimation *> m_animations;
    bool m_threaded = true; ///< true if there is a thread for rendering

    //* what has been painted
    QImage m_image;
    QMargins m_padding; ///< of the image, if it is stretched
    QSize m_pixelSize; ///< of the item and its margins
    QSize m_paintedSize;
    QPointF m_paintedOffset;
    qreal m_paintedScale = 1;
    bool m_imageChanged = false;
    QColor m_cutoutColor;
    QRect m_cutoutRect; ///< in physical pixels
    std::array<qreal, 4> m_cutoutRadii = {};
    bool m_cutoutInverted = false;
    bool m_cutoutChanged = false;
    bool m_painting = false;

    std::shared_ptr<PositionNotifier> m_notifier;
    QBasicTimer m_positionTimer;
    QPointF m_lastPosition;
};

}

#endif
