// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

import QtQuick
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * Icon of a control
 */
Impl.IconItem {
    id: root

    // has no effect, but it is a part of icon groups
    property bool cache: true

    // icons from the network, from image providers and with a custom color
    Loader {
        anchors.fill: parent
        active: !root.supported
        sourceComponent: Kirigami.Icon {
            source: root.source
            color: root.color
            // see QIcon::Mode
            active: root.mode === 2
            selected: root.mode === 3
        }
    }
}
