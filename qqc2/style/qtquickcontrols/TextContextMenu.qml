/* SPDX-FileCopyrightText: 2020 Devin Lin <espidev@gmail.com>
 * SPDX-FileCopyrightText: 2021 Carl Schwan <carlschwan@kde.org>
 * SPDX-FileCopyrightText: 2023 ivan tkachenko <me@ratijas.tk>
 * SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 * SPDX-License-Identifier: LGPL-2.0-or-later
 */

pragma Singleton

import QtQuick
import QtQuick.Controls as Controls

/**
 * The context menu of all text fields. It has the same items as the one of QLineEdit, and also uses its translations
 */
Controls.Menu {
    id: root

    // a TextInput or a TextEdit
    property Item target: null

    readonly property bool __isEditable: target !== null && !target.readOnly
    readonly property bool __isPassword: (target?.echoMode ?? TextInput.Normal) !== TextInput.Normal
    readonly property bool __hasSelection: (target?.selectedText ?? "") !== ""

    // the text field needs the focus for the actions, so they have to wait until the menu is closed
    property var __action: null
    property bool __isPersistent: false

    function openFor(item: Item, x: real, y: real): void {
        // it could still be open for another one, and Qt does not open it again as long as it is visible
        if (visible) {
            close();
            __finish();
        }

        if (item.activeFocusOnPress && !item.activeFocus) {
            item.forceActiveFocus(Qt.MouseFocusReason);
        }

        target = item;
        // the selection would be cleared as soon as the menu has the focus
        __isPersistent = item.persistentSelection;
        item.persistentSelection = true;
        item.__hasContextMenu = true;
        popup(item, x, y);
    }

    function __finish(): void {
        const item = target;
        const action = __action;
        target = null;
        __action = null;
        if (item !== null) {
            item.forceActiveFocus(Qt.PopupFocusReason);
            item.persistentSelection = __isPersistent;
            item.__hasContextMenu = false;
            action?.(item);
        }
    }

    onClosed: {
        __finish();
        // it could be destroyed before the menu is opened again
        parent = null;
    }

    component TextAction: Controls.MenuItem {
        id: menuItem

        property bool isAvailable: true
        property var shortcut
        property var run

        visible: root.__isEditable
        action: Controls.Action {
            enabled: menuItem.isAvailable
            shortcut: menuItem.shortcut
            onTriggered: {
                root.__action = menuItem.run;
                // it stays open if this was the shortcut
                root.dismiss();
            }
        }
    }

    TextAction {
        text: qsTranslate("QLineEdit", "&Undo")
        icon.name: "edit-undo"
        shortcut: StandardKey.Undo
        // see QWidgetLineControl::isUndoAvailable, a password must not come back
        isAvailable: (root.target?.canUndo ?? false) && !root.__isPassword
        run: item => item.undo()
    }

    TextAction {
        text: qsTranslate("QLineEdit", "&Redo")
        icon.name: "edit-redo"
        shortcut: StandardKey.Redo
        isAvailable: (root.target?.canRedo ?? false) && !root.__isPassword
        run: item => item.redo()
    }

    Controls.MenuSeparator {
        visible: root.__isEditable
    }

    TextAction {
        text: qsTranslate("QLineEdit", "Cu&t")
        icon.name: "edit-cut"
        shortcut: StandardKey.Cut
        isAvailable: root.__hasSelection && !root.__isPassword
        run: item => item.cut()
    }

    TextAction {
        text: qsTranslate("QLineEdit", "&Copy")
        icon.name: "edit-copy"
        shortcut: StandardKey.Copy
        visible: true
        isAvailable: root.__hasSelection && !root.__isPassword
        run: item => item.copy()
    }

    TextAction {
        text: qsTranslate("QLineEdit", "&Paste")
        icon.name: "edit-paste"
        shortcut: StandardKey.Paste
        isAvailable: root.target?.canPaste ?? false
        run: item => item.paste()
    }

    TextAction {
        text: qsTranslate("QLineEdit", "Delete")
        icon.name: "edit-delete"
        isAvailable: root.__hasSelection
        run: item => item.remove(item.selectionStart, item.selectionEnd)
    }

    Controls.MenuSeparator {}

    TextAction {
        text: qsTranslate("QLineEdit", "Select All")
        icon.name: "edit-select-all"
        shortcut: StandardKey.SelectAll
        visible: true
        isAvailable: (root.target?.length ?? 0) > 0 && root.target.selectionEnd - root.target.selectionStart < root.target.length
        run: item => item.selectAll()
    }
}
