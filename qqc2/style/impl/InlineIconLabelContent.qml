/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick

import "." as Impl

IconLabelContent {
    id: root

    spacing: Impl.Metrics.CheckBox_ItemSpacing

    Impl.FocusLine {
        x: root.labelRect.x
        y: root.labelRect.y + root.labelRect.height - 1
        width: root.labelRect.width
        // the line is at the bottom
        height: 3
        // widgets are not able to paint outside of their own area
        visible: root.hasLabel && root.y + y + height <= root.control.height
        focused: root.control.activeFocus
    }
}
