// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Delegates.RoundedTreeDelegate {
// requires: required property string color
// requires: background: Rectangle {

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * Notes and folders can have a color of their own
 */
Originals.TreeItem {
    id: control

    background: Impl.DelegateBackground {
        control: control
        sidePanel: true
        selected: control.highlighted || control.checked || control.down
        hovered: control.hovered || control.dropAreaHovered

        Kirigami.Theme.highlightColor: control.color !== "" ? control.color : undefined
    }
}
