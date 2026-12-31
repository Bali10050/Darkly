// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: RowLayout {
// requires: showNoteEditor

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The original does not have a background, so that it has the color of the page and not the one of a bar
 */
Originals.BottomToolBar {
    id: root

    // it is next to the layout, because it must not be a part of it
    readonly property Impl.BarPanel __background: Impl.BarPanel {
        parent: root.parent
        x: root.x
        y: root.y
        // in front of the background of the page
        z: -0.5
        width: root.width
        height: root.height
        visible: root.visible

        type: Impl.BarPanel.ToolBar
        atBottom: true

        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
    }
}
