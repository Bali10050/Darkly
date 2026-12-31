/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import org.kde.darkly.impl as Impl

// Selected text of a text field
Impl.SelectionPanel {
    id: root

    required property TextInput target
    property Impl.TextAligner textAligner: null

    readonly property rect __start: __rectangle(target.selectionStart)
    readonly property rect __end: __rectangle(target.selectionEnd)
    readonly property real __left: Math.max(target.leftPadding, Math.min(__start.x, __end.x)) - __offset.x
    readonly property real __right: Math.min(target.width - target.rightPadding, Math.max(__start.x, __end.x)) - __offset.x
    readonly property real __top: __start.y - __offset.y

    // of the text, it is only there to get a sharp text
    readonly property point __offset: textAligner?.offset ?? Qt.point(0, 0)
    readonly property point __translation: textAligner?.translation ?? Qt.point(0, 0)

    function __rectangle(position: int): rect {
        // This also depends on the position of the cursor because the text can be scrolled. Only the one of the cursor includes the padding
        const cursor = target.cursorRectangle;
        const origin = target.positionToRectangle(target.cursorPosition);
        const rectangle = target.positionToRectangle(position);
        return Qt.rect(rectangle.x + cursor.x - origin.x, rectangle.y + cursor.y - origin.y, rectangle.width, rectangle.height);
    }

    // above of the background, below of the text
    z: -0.5
    visible: target.selectionStart !== target.selectionEnd && __right > __left

    x: Math.floor(__left) - __translation.x
    y: Math.floor(__top) - __translation.y
    width: Math.ceil(__right) - Math.floor(__left)
    height: Math.ceil(__top + __start.height) - Math.floor(__top)

    color: target.selectionColor
}
