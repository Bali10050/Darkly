/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.RangeSlider {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            Math.max(first.implicitHandleWidth,
                                     second.implicitHandleWidth) + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             Math.max(first.implicitHandleHeight,
                                      second.implicitHandleHeight) + topPadding + bottomPadding)

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    hoverEnabled: Qt.styleHints.useHoverEffects

    padding: Kirigami.Settings.tabletMode ? Kirigami.Units.mediumSpacing : 0

    // These are painted by the background, because the groove must not be visible through translucent ones
    first.handle: Impl.SliderHandle {
        control: control
        visualPosition: control.first.visualPosition
    }

    second.handle: Impl.SliderHandle {
        control: control
        visualPosition: control.second.visualPosition
    }

    background: Item {
        implicitWidth: panel.implicitWidth
        implicitHeight: panel.implicitHeight

        Impl.SliderPanel {
            id: panel
            anchors {
                fill: parent
                leftMargin: control.leftPadding - control.leftInset
                rightMargin: control.rightPadding - control.rightInset
                topMargin: control.topPadding - control.topInset
                bottomMargin: control.bottomPadding - control.bottomInset
            }
            horizontal: control.horizontal
            hovered: control.hovered
            sunken: control.first.pressed
            secondSunken: control.second.pressed
            focused: control.activeFocus
            mirrored: control.mirrored
            position: control.first.position
            secondPosition: control.second.position
        }
    }
}
