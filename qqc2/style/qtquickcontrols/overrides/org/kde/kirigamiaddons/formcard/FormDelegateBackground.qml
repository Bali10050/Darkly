// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: T.FormDelegateBackground {
// requires: control.hovered

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * A row of a card looks like a flat button. All of its corners are rounded, and there is a margin around of it, so that it always fits into
 * the corners of the card
 */
Originals.FormDelegateBackground {
    id: root

    color: "transparent"
    opacity: 1

    Impl.ToolButtonPanel {
        anchors {
            fill: parent
            margins: Impl.Metrics.SidePanel_ItemMarginWidth
        }
        hovered: root.control.hovered && !Kirigami.Settings.tabletMode
        sunken: root.control.pressed ?? false
        focused: root.control.visualFocus
        flat: true
    }
}
