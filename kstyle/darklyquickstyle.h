/*
    SPDX-FileCopyrightText: 2026 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef darklyquickstyle_h
#define darklyquickstyle_h

/**
 * Selects the style for Qt Quick Controls together with the widget style, for the application that uses it. Nothing is saved anywhere, so that
 * there is nothing left as soon as another widget style is used.
 *
 * It is only used instead of org.kde.desktop. This is the style that paints with the widget style, and what KDE, as well as most of its
 * applications in any other environment, use by default. All other styles have been chosen on purpose, and stay the way they are. The
 * environment variable QT_QUICK_CONTROLS_STYLE always has priority.
 *
 * Some applications replace their widget style with Breeze on their own. They still use the style of Darkly for Qt Quick Controls as long as
 * Darkly is the widget style in the settings.
 *
 * System Settings also uses it for the calibration of HDR, which is a program of its own without support for QtWidgets.
 */
namespace Darkly::QuickStyle
{

//* has to be called when Darkly becomes the style of the application
void select();

//* has to be called when the application gets another style
void unselect();

}

#endif
