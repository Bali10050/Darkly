/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYPALETTE_H
#define DARKLYPALETTE_H

#include <QPalette>

namespace Darkly
{

/**
 * The palette of a widget, together with the decoration colors that have no role in QPalette.
 *
 * It contains the colors of all color sets, just like the palette of an application that uses QtWidgets does
 */
class StylePalette : public QPalette
{
public:
    StylePalette() = default;
    explicit StylePalette(const QPalette &palette)
        : QPalette(palette)
    {
    }

    //* used instead of KStatefulBrush, because items can have a Kirigami.Theme with other colors
    QColor focus;
    QColor hover;
};

}

#endif
