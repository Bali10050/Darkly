// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

import QtQuick

import "." as Impl

/**
 * Background of a popup, with a shadow. Compositors only provide one for windows
 */
Impl.PopupPanel {
    id: root

    Impl.PopupShadowItem {
        id: shadow
        z: -1
        visible: !root.inWindow
        anchors {
            fill: parent
            leftMargin: -shadow.leftMargin
            topMargin: -shadow.topMargin
            rightMargin: -shadow.rightMargin
            bottomMargin: -shadow.bottomMargin
        }
    }
}
