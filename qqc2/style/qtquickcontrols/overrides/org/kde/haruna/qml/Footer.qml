// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: property bool isFloating
// requires: position: ToolBar.Footer
// requires: color: Qt.alpha(Kirigami.Theme.backgroundColor, root.isFloating ? 0.8 : 1.0)

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The original always has an opaque color, so that it does not match the other bars of the window if the color scheme is translucent
 */
Originals.Footer {
    id: root

    readonly property T.ToolBar __bar: children.find(child => child instanceof T.ToolBar) ?? null

    // same as in ToolBar.qml
    readonly property Impl.BarPanel __panel: Impl.BarPanel {
        parent: root.__bar.background
        anchors.fill: parent
        visible: !root.isFloating
        type: Impl.BarPanel.ToolBar
        separator: true
        atBottom: true
    }

    Component.onCompleted: {
        const background = __bar.background as Rectangle;
        background.color = Qt.binding(() => {
            if (!isFloating) {
                return "transparent";
            }
            // the video would make a translucent one unreadable, it is cut out
            const color = background.Kirigami.Theme.backgroundColor;
            return color.a < 1 ? color : Qt.alpha(color, 0.8);
        });
    }
}
