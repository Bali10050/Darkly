// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Templates.FloatingButton {
// requires: background: Item {
// requires: controlRoot.icon.color

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * A button with a larger shadow, because it is in front of the contents of a page
 */
Originals.FloatingButton {
    id: control

    icon.color: background?.textColor ?? "transparent"

    background: Impl.ButtonPanel {
        floating: true
        hovered: control.hovered
        sunken: control.down
        focused: control.visualFocus

        Impl.PopupShadowItem {
            id: shadow

            z: -1
            anchors {
                fill: parent
                leftMargin: -shadow.leftMargin
                topMargin: -shadow.topMargin
                rightMargin: -shadow.rightMargin
                bottomMargin: -shadow.bottomMargin
            }
        }
    }
}
