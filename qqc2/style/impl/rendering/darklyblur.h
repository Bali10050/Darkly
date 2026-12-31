/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYBLUR_H
#define DARKLYBLUR_H

#include <QImage>

namespace Darkly
{

/**
 * Blur a black shape. The result is the same as rendering it with a QGraphicsBlurEffect, down to the last bit.
 *
 * The widget style uses that effect for the shadows of its widgets, but it needs QtWidgets and a QApplication.
 * Applications that only use Qt Quick have neither of them.
 *
 * \param source image with the format ARGB32_Premultiplied. Only its alpha channel is used
 * \param radius same as QGraphicsBlurEffect::blurRadius
 * \return an image of the same size
 */
QImage blurredShadow(const QImage &source, qreal radius);

}

#endif
