/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYGEOMETRY_H
#define DARKLYGEOMETRY_H

#include <QRect>
#include <QRectF>
#include <QRegion>
#include <QSize>

namespace Darkly
{

// These are the same as the ones in kstyle/darklystyle.h of Darkly. The rounding matters

inline QSize expandSize(const QSize &size, const int marginWidth, const int marginHeight)
{
    return size + 2 * QSize(marginWidth, marginHeight);
}

inline QRect insideMargin(const QRect &rect, const int marginWidth, const int marginHeight)
{
    return rect.adjusted(marginWidth, marginHeight, -marginWidth, -marginHeight);
}

inline QRect insideMargin(const QRect &rect, const int margin)
{
    return insideMargin(rect, margin, margin);
}

inline QRect centerRect(const QRect &rect, const int width, const int height)
{
    return QRect(rect.left() + (rect.width() - width) / 2, rect.top() + (rect.height() - height) / 2, width, height);
}

inline QRectF centerRectF(const QRectF &rect, const qreal width, const qreal height)
{
    return QRectF(rect.left() + (rect.width() - width) / 2, rect.top() + (rect.height() - height) / 2, width, height);
}

//* see roundedRegion in kstyle/darklyblurhelper.cpp
inline QRegion roundedRegion(const QRect &rect, const int radius)
{
    const QSize size(radius, radius);
    QRegion region(rect);
    const auto cutCorner = [&](const QPoint &corner, const QPoint &circle) {
        region -= QRegion(QRect(corner, size)) - QRegion(QRect(circle, 2 * size), QRegion::Ellipse);
    };

    const int right(rect.x() + rect.width());
    const int bottom(rect.y() + rect.height());
    cutCorner(rect.topLeft(), rect.topLeft());
    cutCorner(QPoint(right - radius, rect.y()), QPoint(right - 2 * radius, rect.y()));
    cutCorner(QPoint(right - radius, bottom - radius), QPoint(right - 2 * radius, bottom - 2 * radius));
    cutCorner(QPoint(rect.x(), bottom - radius), QPoint(rect.x(), bottom - 2 * radius));
    return region;
}

}

#endif
