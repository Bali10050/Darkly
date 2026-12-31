/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * The width of the list of a combobox. It is at least as wide as the combobox, and wider if there are longer items. Texts are only wrapped
 * if they are too long for that. All items fill the list, and the current one is highlighted
 */
QtObject {
    id: root

    required property T.Control control
    required property T.Popup popup

    // of all items, the view only creates the ones that are visible
    property real textWidth: 0

    readonly property ListView view: popup.contentItem as ListView
    readonly property real x: (control.mirrored ? control.width - width : 0) + __offset
    readonly property real width: {
        const itemWidth = Math.max(__widestItem, textWidth + 2 * Impl.Metrics.ItemView_ItemMarginWidth);
        // longer lines are hard to read
        const maximum = Math.min(36 * Kirigami.Units.gridUnit, control.Window.width || Infinity);
        return Math.max(control.width, Math.min(Math.ceil(itemWidth) + popup.leftPadding + popup.rightPadding, maximum));
    }

    // there is no space for a list that is higher than this
    readonly property real maximumHeight: popup.popupType === T.Popup.Window
        ? __window.maximumHeight
        : control.Window.height - popup.topMargin - popup.bottomMargin

    readonly property Impl.PopupWindow __window: Impl.PopupWindow {
        popup: root.popup
        onAboutToShow: root.__prepare()
    }

    // Popups inside of the window stay there because of their margins, but the ones with a window of their own could be outside of the
    // screen. Only a compositor knows where they are, and moves them on its own
    property real __offset: 0
    function __updateOffset() {
        __offset = 0;
        if (popup.popupType === T.Popup.Window && !Qt.platform.pluginName.startsWith("wayland")) {
            const left = control.mapToGlobal(x, 0).x;
            const right = left + width - control.Screen.virtualX - control.Screen.width;
            __offset = Math.max(control.Screen.virtualX - left, Math.min(0, -right));
        }
    }

    onWidthChanged: {
        if (popup.visible) {
            __updateOffset();
        }
    }

    // it must not become smaller while the list is scrolled
    property real __widestItem: 0
    readonly property real __widestVisibleItem: view?.contentItem.children.reduce((width, item) => Math.max(width, item.implicitWidth), 0) ?? 0
    on__WidestVisibleItemChanged: __widestItem = Math.max(__widestItem, __widestVisibleItem)

    readonly property Connections __viewConnections: Connections {
        target: root.view
        function onCurrentItemChanged() {
            Qt.callLater(root.updateItems);
        }
    }

    readonly property Connections __itemConnections: Connections {
        target: root.view?.contentItem ?? null
        function onChildrenChanged() {
            // they are not completed yet
            Qt.callLater(root.updateItems);
        }
    }

    readonly property Connections __popupConnections: Connections {
        target: root.popup
        function onAboutToShow() {
            // it is too late for windows, they are visible already
            if (root.popup.popupType !== T.Popup.Window) {
                root.__prepare();
            }
        }
    }

    function __prepare() {
        view?.forceLayout();
        __widestItem = __widestVisibleItem;
        __updateOffset();
        updateItems();
    }

    // Applications can have items without a width, or with the one of the combobox. Some of them are not highlighted either
    function updateItems() {
        if (!view) {
            return;
        }
        for (const item of view.contentItem.children) {
            if (item === view.highlightItem) {
                continue;
            }
            if (item.width !== view.width) {
                item.width = Qt.binding(() => root.view?.width ?? 0);
            }
            const button = item as T.AbstractButton;
            // the height of a long text depends on the width
            button?.contentItem?.ensurePolished();
            if (button?.highlighted === false && item === view.currentItem) {
                button.highlighted = Qt.binding(() => button === root.view?.currentItem);
            }
        }
    }
}
