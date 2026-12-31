/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef QUICKWIDGETINTERFACE_H
#define QUICKWIDGETINTERFACE_H

#include <QtPlugin>

class QQuickWindow;

namespace Darkly
{

/**
 * What the style needs to know about the QQuickWidget of a window. It is in a plugin, because most applications do not use any widgets.
 *
 * The pages of System Settings have the attribute WA_AlwaysStackOnTop. This means that Qt first paints the background of the window, and the
 * contents of the QQuickWidget on top of it. If both of them are translucent, their opacity is added (see
 * QBackingStoreDefaultCompositor), so that there are dark lines around of letters and icons. Moreover, nothing can be more translucent than
 * the background of the window
 */
class QuickWidgetInterface
{
public:
    virtual ~QuickWidgetInterface() = default;

    /**
     * Let the QQuickWidget replace the background of the window, same as without the attribute.
     *
     * \return true if this was necessary. The contents have to paint the background then
     */
    virtual bool removeBackground(QQuickWindow *window) = 0;

    /**
     * Use the refresh rate of the display for all animations, see FrameDriver.
     *
     * \return false if this is not possible
     */
    virtual bool synchronizeAnimations(QQuickWindow *window) = 0;
};

}

#define DarklyQuickWidgetInterface_iid "org.kde.darkly.QuickWidgetInterface"
Q_DECLARE_INTERFACE(Darkly::QuickWidgetInterface, DarklyQuickWidgetInterface_iid)

#endif
