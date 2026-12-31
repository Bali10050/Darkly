// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Delegates.RoundedItemDelegate {
// requires: leftInset: (Qt.application.layoutDirection
// requires: rightInset: (Qt.application.layoutDirection

import QtQuick
import org.kde.darkly.originals as Originals

/**
 * The arrow is at one side of the item, the other one has the same margin as all items
 */
Originals.RoundedTreeDelegate {
    id: control

    readonly property bool __isMirrored: Qt.application.layoutDirection === Qt.RightToLeft

    Binding {
        when: !control.__isMirrored
        control.rightInset: control.__geometry.rightMargin
        control.rightPadding: control.__geometry.rightMargin + control.padding
    }
    Binding {
        when: control.__isMirrored
        control.leftInset: control.__geometry.leftMargin
        control.leftPadding: control.__geometry.leftMargin + control.padding
    }
}
