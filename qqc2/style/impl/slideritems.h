/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef SLIDERITEMS_H
#define SLIDERITEMS_H

#include "painteditem.h"

#include <QVariantAnimation>

namespace Darkly
{

/**
 * QSlider, with the handle.
 *
 * It is painted here, because the groove must not be visible through a translucent one. The handles of controls are only there to
 * be dragged, see handleRect and secondHandleRect for their position
 */
class SliderPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool horizontal MEMBER m_horizontal NOTIFY sliderChanged)

    //* between 0 and 1. It starts on the left or at the bottom, or on the right if it is mirrored
    Q_PROPERTY(qreal position READ position WRITE setPosition NOTIFY sliderChanged)

    //* second handle of range sliders, or a negative value
    Q_PROPERTY(qreal secondPosition MEMBER m_secondPosition NOTIFY sliderChanged)
    Q_PROPERTY(bool secondSunken MEMBER m_secondSunken NOTIFY sliderChanged)

    //* distance between tickmarks, or 0
    Q_PROPERTY(qreal tickInterval MEMBER m_tickInterval NOTIFY sliderChanged)

    Q_PROPERTY(QRect handleRect READ handleRect NOTIFY sliderChanged)
    Q_PROPERTY(QRect secondHandleRect READ secondHandleRect NOTIFY sliderChanged)

public:
    explicit SliderPanel(QQuickItem *parent = nullptr);

    qreal position() const
    {
        return m_position;
    }
    void setPosition(qreal position);

    QRect handleRect() const;
    QRect secondHandleRect() const;

Q_SIGNALS:
    void sliderChanged();

protected:
    void paint(QPainter *painter, const QRect &rect) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QRect contentsRect(QRect rect) const;
    QRect handleRect(const QRect &rect, qreal position) const;
    QRect grooveRect(const QRect &rect) const;
    int pixelPosition(qreal position, int length) const;
    void updateImplicitSize();

    //* true if the position is counted from the right, or from the bottom
    bool isUpsideDown() const
    {
        return m_horizontal ? m_mirrored : true;
    }

    bool m_horizontal = true;
    bool m_secondSunken = false;
    qreal m_position = 0;
    qreal m_secondPosition = -1;
    qreal m_tickInterval = 0;
};

//* QDial
class DialPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* same as in Dial, 0 is at the top and angles are clockwise
    Q_PROPERTY(qreal angle MEMBER m_angle NOTIFY stateChanged)
    Q_PROPERTY(qreal startAngle MEMBER m_startAngle NOTIFY stateChanged)
    Q_PROPERTY(qreal endAngle MEMBER m_endAngle NOTIFY stateChanged)

public:
    explicit DialPanel(QQuickItem *parent = nullptr);

protected:
    void paint(QPainter *painter, const QRect &rect) override;

private:
    qreal m_angle = 0;
    qreal m_startAngle = 0;
    qreal m_endAngle = 0;
};

//* QProgressBar
class ProgressBarPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool horizontal MEMBER m_horizontal NOTIFY stateChanged)
    Q_PROPERTY(bool indeterminate MEMBER m_indeterminate NOTIFY stateChanged)
    Q_PROPERTY(qreal position MEMBER m_position NOTIFY stateChanged)

public:
    explicit ProgressBarPanel(QQuickItem *parent = nullptr);

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    FrameAnimation *const m_busyAnimation;
    bool m_horizontal = true;
    bool m_indeterminate = false;
    qreal m_position = 0;
};

/**
 * The rotating part of a busy indicator. There is no such widget, so it looks like a dial without a handle.
 *
 * It is only painted once, everything else is up to the animation of the item
 */
class BusyPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    using PaintedItem::PaintedItem;

protected:
    void paint(QPainter *painter, const QRect &rect) override;
};

//* QScrollBar
class ScrollBarPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool horizontal MEMBER m_horizontal NOTIFY scrollBarChanged)

    //* same as the visual ones of the control
    Q_PROPERTY(qreal position MEMBER m_position NOTIFY scrollBarChanged)
    Q_PROPERTY(qreal size MEMBER m_size NOTIFY scrollBarChanged)

    //* position of the mouse cursor, if the scrollbar is hovered
    Q_PROPERTY(QPointF mousePosition MEMBER m_mousePosition NOTIFY scrollBarChanged)

    //* the part below the mouse cursor
    Q_PROPERTY(Darkly::ScrollBarPanel::SubControl activeControl READ activeControl NOTIFY scrollBarChanged)

    //* area between the buttons
    Q_PROPERTY(QRect grooveRect READ grooveRect NOTIFY scrollBarChanged)

public:
    enum SubControl {
        None,
        SubLine,
        AddLine,
        SubPage,
        AddPage,
        Handle,
    };
    Q_ENUM(SubControl)

    explicit ScrollBarPanel(QQuickItem *parent = nullptr);

    QRect grooveRect() const;
    SubControl activeControl() const;

    //* position of the control if the center of its handle is at the given coordinates
    Q_INVOKABLE qreal positionAt(qreal x, qreal y) const;

Q_SIGNALS:
    void scrollBarChanged();

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QRect itemRect() const
    {
        return QRect(0, 0, qRound(width()), qRound(height()));
    }

    QRect buttonsRect(const QRect &rect, bool last) const;
    QRect handleRect(const QRect &rect) const;
    QRect centeredRect(QRect rect) const;
    SubControl controlAt(const QPoint &point) const;

    //* true if the control is SubLine or AddLine, and the mouse cursor is on the button at that end of the scrollbar
    bool isButtonActive(SubControl control, bool last) const;

    //* there can be two buttons for the same direction, one at each end. Only the hovered one is highlighted
    QColor arrowColor(const StylePalette &palette, SubControl control, bool last) const;
    void renderArrows(QPainter *painter, const QRect &rect, bool last) const;

    StateAnimation *const m_grooveAnimation;
    StateAnimation *const m_hoverAnimation;
    StateAnimation *const m_focusAnimation;
    StateAnimation *const m_subLineAnimation;
    StateAnimation *const m_addLineAnimation;
    QPointF m_mousePosition;
    bool m_subLineAtEnd = false; ///< the button that is animated
    bool m_addLineAtEnd = false;
    bool m_horizontal = false;
    qreal m_position = 0;
    qreal m_size = 1;
};

}

#endif
