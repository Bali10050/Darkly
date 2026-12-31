/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef POPUPALIGNMENT_H
#define POPUPALIGNMENT_H

#include <QQuickItem>

namespace Darkly
{

/**
 * Moves a popup to the closest physical pixel.
 *
 * Popups are always windows in QtWidgets, and windows start at a whole pixel. If they are inside of another window, their contents would
 * look different at every position otherwise, at least if there is a fractional scale factor
 */
class PopupAlignment : public QQuickTransform
{
    Q_OBJECT

public:
    explicit PopupAlignment(QQuickItem *popup);
    ~PopupAlignment() override;

    void applyTo(QMatrix4x4 *matrix) const override;

    //* has to be called if the device pixel ratio has changed. Everything else is noticed
    void updateOffset();

    //* map a point in an item to the popup or window that contains it. Both of them start at a whole pixel
    static QPointF map(const QQuickItem *item, const QPointF &point = QPointF());

private:
    QQuickItem *const m_popup;
    QPointF m_offset;
};

}

#endif
