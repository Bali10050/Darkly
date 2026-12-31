/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
    SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>

    SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Window
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.Menu {
    id: control

    readonly property bool __hasIndicators: __visibleItems.some(menuItem => menuItem.checkable ?? false)
    readonly property bool __hasIcons: __visibleItems.some(menuItem => __itemHasIcon(menuItem))
    readonly property int __shortcutWidth: __visibleItems.reduce((width, menuItem) => Math.max(width, menuItem.__shortcutWidth ?? 0), 0)

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: __isScrollable ? __window.maximumHeight : __fullHeight

    // only the compositor can blur what is behind of the menu
    popupType: Impl.StyleOptions.translucentMenus && __window.available ? T.Popup.Window : T.Popup.Item
    font: Impl.StyleOptions.menuFont

    padding: Impl.StyleOptions.menuMargin
    leftPadding: padding + (mirrored ? __scrollBarWidth : 0)
    rightPadding: padding + (mirrored ? 0 : __scrollBarWidth)
    margins: 0
    // sub menus start where the items end, same as the ones of QtWidgets
    overlap: padding
    z: Kirigami.OverlayZStacking.z

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: false

    readonly property Impl.PopupWindow __window: Impl.PopupWindow {
        popup: control
        onAboutToShow: {
            control.__isOpen = true;
            if (control.count === 0) {
                // the menus of Kirigami get their items as soon as they are visible, but Qt only tells them after the window is shown
                control.visibleChanged();
            }
        }
    }

    readonly property real __fullHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                                                  contentHeight + topPadding + bottomPadding)

    // True if a window of this height is too large for the screen. This must not depend on the current height, because the compositor could
    // still change it, and the window would get another size as soon as there is a scrollbar
    readonly property bool __isScrollable: popupType === T.Popup.Window && __fullHeight > __window.maximumHeight

    // there is only one if there is not enough space
    readonly property real __scrollBarWidth: {
        const scrollBar = contentItem?.Controls.ScrollBar.vertical;
        if (!scrollBar?.interactive) {
            return 0;
        }
        if (popupType === T.Popup.Window) {
            return __isScrollable ? scrollBar.implicitWidth : 0;
        }
        return scrollBar.visible ? scrollBar.width : 0;
    }

    // Items of a closed menu are invisible. Its size has to be known nevertheless, because the menu can be a window, and a compositor decides
    // where there is enough space for it before it is shown. This is why the hidden items are remembered. Another reason is that the items of
    // a menu become visible one after another if it is opened, and its size must not change each time
    property bool __isOpen: false
    property var __hiddenItems: []
    readonly property var __visibleItems: {
        const items = [];
        for (let i = 0; i < count; ++i) {
            const item = itemAt(i);
            if (item && (__isOpen ? item.visible : !__hiddenItems.includes(item))) {
                items.push(item);
            }
        }
        return items;
    }

    onAboutToShow: {
        __isOpen = true;
        if (popupType !== T.Popup.Window) {
            __window.correctPosition();
        }
    }
    onAboutToHide: {
        const items = [];
        for (let i = 0; i < count; ++i) {
            const item = itemAt(i);
            if (item && !item.visible) {
                items.push(item);
            }
        }
        __hiddenItems = items;
        __isOpen = false;
        __isReplaced = Impl.StyleOptions.isRightButtonPressed();
    }

    function __itemHasIcon(item) {
        const hasName = (item?.icon?.name ?? "") !== ""
        const hasSource = (item?.icon?.source?.toString() ?? "") !== ""
        return hasName || hasSource
    }

    // The default contentItem is a ListView, which has its own contentItem property,
    // so delegates will be created as children of control.contentItem.contentItem

    delegate: Controls.MenuItem {}

    contentItem: ListView {
        // items do not inherit the colors of popups
        Kirigami.Theme.colorSet: control.Kirigami.Theme.colorSet
        Kirigami.Theme.inherit: false

        // The size of the contents is only known after the items have been created by the view
        implicitHeight: control.__visibleItems.reduce((height, menuItem) => height + menuItem.implicitHeight, 0)
        implicitWidth: control.__visibleItems.reduce((maxWidth, menuItem) => Math.max(maxWidth, menuItem.implicitWidth), 0)
        model: control.contentModel

        highlightMoveDuration: 0
        highlightResizeDuration: 0

        // For some reason, `keyNavigationEnabled: true` isn't needed and
        // using it causes separators and disabled items to be highlighted
        keyNavigationWraps: true

        // Makes it so you can't drag/flick the list view around unless the menu is taller than the window
        interactive: contentHeight > height + 1
        clip: interactive // Only needed when the ListView can be dragged/flicked
        currentIndex: control.currentIndex || 0

        // next to the items
        Controls.ScrollBar.vertical: Controls.ScrollBar {
            parent: control.contentItem?.parent ?? null
            x: control.mirrored ? control.padding : control.width - width - control.padding
            y: control.topPadding
            height: control.availableHeight
            opacity: control.popupType !== T.Popup.Window || control.__isScrollable ? 1 : 0
            __isInPopup: true
        }
    }

    // The compositor has its own animation for windows. They also have to be closed at once, because the window of the next menu would become
    // a child of this one, and disappear together with it
    enter: popupType === T.Popup.Window ? null : __enter
    exit: popupType === T.Popup.Window || __isReplaced ? null : __exit

    // The right mouse button opens it at another place, but Qt ignores that as long as it is still visible
    property bool __isReplaced: false

    readonly property Transition __enter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0
            to: 1
            easing.type: Easing.OutCubic
            duration: Impl.StyleOptions.animationsEnabled ? Kirigami.Units.shortDuration : 0
        }
    }

    readonly property Transition __exit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1
            to: 0
            easing.type: Easing.InCubic
            duration: Impl.StyleOptions.animationsEnabled ? Kirigami.Units.shortDuration : 0
        }
    }

    background: Impl.PopupBackground {
        type: Impl.PopupPanel.Menu
        popup: true
    }

    // Menus do not make the window darker, even if the application needs a modal one
    T.Overlay.modal: Item {}
    T.Overlay.modeless: Item {}
}
