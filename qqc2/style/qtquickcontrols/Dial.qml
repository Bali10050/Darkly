/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.Dial {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    // same as QDial
    startAngle: -150
    endAngle: 150

    inputMode: !Kirigami.Settings.tabletMode ? T.Dial.Vertical : T.Dial.Circular
    hoverEnabled: Qt.styleHints.useHoverEffects

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    // the handle is painted as well, see Slider
    background: Impl.DialPanel {
        implicitWidth: 100
        implicitHeight: 100
        hovered: control.hovered
        sunken: control.pressed
        focused: control.activeFocus
        angle: control.angle
        startAngle: control.startAngle
        endAngle: control.endAngle
    }

    handle: Item {}
}
