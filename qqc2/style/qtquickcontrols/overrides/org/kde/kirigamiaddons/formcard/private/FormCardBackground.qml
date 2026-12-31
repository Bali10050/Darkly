// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Kirigami.ShadowedRectangle {
// requires: property bool rounded

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * A card looks like the main area of Dolphin. The original has a border and a shadow, which look like two outlines
 */
Originals.FormCardBackground {
    id: root

    // cards without rounded corners reach to the edges of the window
    color: rounded ? "transparent" : Kirigami.Theme.backgroundColor
    border.color: "transparent"
    shadow.size: 0

    Impl.FramePanel {
        anchors.fill: parent
        visible: root.rounded
        filled: true
    }
}
