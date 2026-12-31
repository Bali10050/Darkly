/* SPDX-FileCopyrightText: 2018 Marco Martin <mart@kde.org>
 * SPDX-FileCopyrightText: 2021 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

// The text field sets the position and the height
Item {
    id: root

    required property Item target
    property Impl.TextAligner textAligner: null

    // without the offset that is only there to get a sharp text
    readonly property real __exactX: x - (textAligner?.offset.x ?? 0)
    readonly property real __exactY: y - (textAligner?.offset.y ?? 0)

    function __show(): void {
        cursor.visible = true;
        if (blinkTimer.running) {
            blinkTimer.restart();
        }
    }

    implicitWidth: 1

    Impl.TextCursor {
        id: cursor

        readonly property int exactX: Math.floor(root.__exactX)
        readonly property int exactY: Math.floor(root.__exactY)

        x: exactX - root.x - (root.textAligner?.translation.x ?? 0)
        y: exactY - root.y - (root.textAligner?.translation.y ?? 0)
        width: 3
        height: Math.ceil(root.height) + 2

        rectangle: Qt.rect(root.__exactX - exactX, root.__exactY - exactY, 1, root.height)
        selection: {
            const start = root.target.selectionStart;
            const end = root.target.selectionEnd;
            if (start === end) {
                return Qt.rect(0, 0, 0, 0);
            }
            // it ends at the cursor, but it can be on both sides of it
            const isEnd = root.target.cursorPosition === end;
            const current = root.target.positionToRectangle(isEnd ? end : start);
            const other = root.target.positionToRectangle(isEnd ? start : end);
            const isLeft = other.y === current.y ? other.x < current.x : isEnd;
            const distance = 10;
            return Qt.rect(root.__exactX - exactX - (isLeft ? distance : 0), 0, distance, height);
        }

        font: root.target.font
        textColor: root.target.color
        backgroundColor: root.target.Kirigami.Theme.backgroundColor
        selectionColor: root.target.selectionColor
        // applications that have their own background usually have a different color for the text as well
        inverted: root.target.background instanceof Impl.LineEditFrame
                  || root.target.background instanceof Impl.FramePanel
                  || Qt.colorEqual(root.target.color, root.target.Kirigami.Theme.textColor)
    }

    Timer {
        id: blinkTimer
        interval: Qt.styleHints.cursorFlashTime / 2
        repeat: true
        running: root.visible && Qt.styleHints.cursorFlashTime >= 2
        onTriggered: cursor.visible = !cursor.visible
        onRunningChanged: cursor.visible = true
    }

    Connections {
        target: root.target
        function onCursorPositionChanged() {
            root.__show();
        }
        function onTextChanged() {
            root.__show();
        }
    }
}
