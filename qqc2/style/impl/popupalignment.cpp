/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "popupalignment.h"

#include <QMatrix4x4>
#include <QQuickWindow>

#include <cmath>

namespace Darkly
{

//* all popups that are aligned, there are only a few of them
static QList<const QQuickItem *> s_popups;

PopupAlignment::PopupAlignment(QQuickItem *popup)
    : m_popup(popup)
{
    s_popups.append(popup);
    connect(popup, &QQuickItem::xChanged, this, &PopupAlignment::updateOffset);
    connect(popup, &QQuickItem::yChanged, this, &PopupAlignment::updateOffset);
    connect(popup, &QQuickItem::parentChanged, this, &PopupAlignment::updateOffset);
    connect(popup, &QQuickItem::windowChanged, this, &PopupAlignment::updateOffset);

    updateOffset();
    appendToItem(popup);
}

PopupAlignment::~PopupAlignment()
{
    s_popups.removeOne(m_popup);
}

void PopupAlignment::applyTo(QMatrix4x4 *matrix) const
{
    matrix->translate(m_offset.x(), m_offset.y());
}

void PopupAlignment::updateOffset()
{
    QPointF offset;
    if (m_popup->window() && m_popup->parentItem()) {
        const qreal scale = m_popup->window()->effectiveDevicePixelRatio();
        const QPointF position = m_popup->parentItem()->mapToScene(m_popup->position());
        const auto distance = [scale](const qreal value) {
            // The edges of clipped contents can be in the middle between two pixels. They have to be rounded up, same as in QtWidgets. There
            // is some tolerance because the scene can be stretched, see PaintedItem::renderScale
            constexpr qreal epsilon = 1.0 / 64;
            const bool isFractional = scale != std::floor(scale);
            const qreal device = value * scale;
            return (std::floor(device + 0.5 + epsilon) + (isFractional ? epsilon : 0) - device) / scale;
        };
        offset = QPointF(distance(position.x()), distance(position.y()));
    }

    if (m_offset != offset) {
        m_offset = offset;
        update();
    }
}

QPointF PopupAlignment::map(const QQuickItem *item, const QPointF &point)
{
    if (!s_popups.isEmpty()) {
        for (const QQuickItem *parent = item; parent; parent = parent->parentItem()) {
            if (s_popups.contains(parent)) {
                return item->mapToItem(parent, point);
            }
        }
    }
    return item->mapToScene(point);
}

}

#include "moc_popupalignment.cpp"
