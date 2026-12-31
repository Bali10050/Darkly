/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYPOPUPSHADOW_H
#define DARKLYPOPUPSHADOW_H

#include <QImage>
#include <QMargins>
#include <QPoint>

namespace Darkly
{

/**
 * The shadow of menus and tooltips, see ShadowHelper::shadowTiles in kstyle/darklyshadowhelper.cpp of Darkly
 */
struct PopupShadow {
    //* there is a hole where the popup is
    QImage image;

    //* the pixel that is stretched to the size of the popup, everything around it is a corner or an edge
    QPoint center;

    //* how far the shadow reaches out of the popup, in pixels of the image
    QMargins margins;

    bool isNull() const
    {
        return image.isNull();
    }

    /**
     * Shadow with the current configuration
     * \param scale device pixel ratio of the image. Compositors on Wayland expect 1
     */
    static PopupShadow create(qreal scale);

    //* image of the shadow for a popup that is too small to stretch it. The corners overlap, same as in KWin
    QImage composed(const QSize &size) const;
};

}

#endif
