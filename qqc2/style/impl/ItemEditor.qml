/* SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls

/**
 * Editor for the text of an item in a table or a tree. It is on top of the contents of the item
 */
FocusScope {
    id: root

    required property int column
    required property int row
    required property Item contents

    readonly property var __index: TableView.view.index(row, column)
    readonly property int __role: TableView.view.model.data(__index, Qt.EditRole) !== undefined ? Qt.EditRole : Qt.DisplayRole

    width: parent.width
    height: parent.height

    Controls.TextField {
        id: textField

        x: root.contents.x - leftPadding
        width: root.width - x
        height: root.height
        text: root.TableView.view.model.data(root.__index, root.__role)
        focus: true
    }

    TableView.onCommit: TableView.view.model.setData(__index, textField.text, __role)

    Component.onCompleted: textField.selectAll()
}
