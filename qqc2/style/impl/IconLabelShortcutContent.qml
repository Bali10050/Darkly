/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * Contents of a menu item. All items of a menu have the same columns, no matter which of them they need:
 * the indicator, the icon, the text and the shortcut, and the arrow of submenus. This is what QMenu does as well
 */
Item {
    id: root

    property T.MenuItem control: root.parent
    property string text: control.text
    property bool mirrored: control.mirrored

    // these do not have any columns, see DelegateGeometry
    property bool isInComboBox: false

    // columns that are used by at least one of the items
    property bool reserveSpaceForIndicator: false
    property bool reserveSpaceForIcon: false

    // the width of the longest shortcut
    property int reservedShortcutWidth: shortcutWidth
    readonly property bool __hasShortcut: shortcut.text !== "" && Qt.styleHints.showShortcutsInContextMenus
    readonly property int shortcutWidth: __hasShortcut ? Impl.StyleOptions.textWidth(shortcut.text, control.font) : 0

    readonly property bool hasIcon: icon.source.toString() !== "" && Impl.StyleOptions.iconsInMenus
    readonly property bool __showIconColumn: reserveSpaceForIcon && Impl.StyleOptions.iconsInMenus

    // the width of the column includes a margin around the icon
    readonly property int __iconWidth: control.icon.width || Impl.StyleOptions.smallIconSize
    readonly property int __iconHeight: control.icon.height || Impl.StyleOptions.smallIconSize
    readonly property int __iconColumnWidth: __iconWidth + 4

    readonly property int __iconX: {
        if (isInComboBox) {
            // the icon is in the middle of its column
            return Impl.Metrics.ItemView_ItemMarginWidth - (hasIcon ? 2 : 0);
        }
        return reserveSpaceForIndicator
            ? Impl.Metrics.MenuItem_MarginWidth + Impl.Metrics.CheckBox_Size + Impl.Metrics.MenuItem_ItemSpacing
            : 3 * Impl.Metrics.MenuItem_ItemSpacing;
    }
    readonly property int __labelX: {
        if (isInComboBox) {
            return hasIcon ? __iconWidth + 3 * Impl.Metrics.ItemView_ItemMarginWidth : __iconX;
        }
        return __showIconColumn ? __iconX + __iconColumnWidth - 1 + 2 * Impl.Metrics.MenuItem_ItemSpacing : __iconX;
    }
    readonly property int __rightMargin: isInComboBox
        ? Impl.Metrics.ItemView_ItemMarginWidth
        : Impl.Metrics.MenuItem_MarginWidth + Impl.Metrics.MenuButton_IndicatorWidth + Impl.Metrics.MenuItem_ItemSpacing

    readonly property color __textColor: control.background?.textColor ?? Kirigami.Theme.textColor

    // see Style::menuItemSizeFromContents and QMenuPrivate::updateActionRects
    implicitWidth: {
        if (isInComboBox) {
            return __labelX + Math.ceil(label.implicitWidth) + __rightMargin;
        }
        let width = 2 * Impl.Metrics.MenuItem_MarginWidth + Math.ceil(label.implicitWidth)
            + Impl.Metrics.MenuButton_IndicatorWidth + Impl.Metrics.MenuItem_ItemSpacing;
        if (__showIconColumn) {
            width += __iconColumnWidth + Impl.Metrics.MenuItem_ItemSpacing;
        }
        if (reserveSpaceForIndicator) {
            width += Impl.Metrics.CheckBox_Size + Impl.Metrics.MenuItem_ItemSpacing;
        }
        if (shortcutWidth > 0) {
            width += Impl.Metrics.MenuItem_AcceleratorSpace;
        }
        return width + reservedShortcutWidth;
    }
    implicitHeight: {
        const lineHeight = Impl.StyleOptions.lineHeight(control.font);
        if (isInComboBox) {
            return Math.max(lineHeight, label.implicitHeight, hasIcon ? __iconHeight : 0) + 4 * Impl.Metrics.ItemView_ItemMarginWidth;
        }
        return Math.max(lineHeight,
                        Impl.Metrics.MenuButton_IndicatorWidth,
                        Impl.Metrics.CheckBox_Size,
                        __showIconColumn ? __iconColumnWidth : 0)
            + 2 * (Impl.Metrics.MenuItem_MarginHeight + Impl.StyleOptions.menuItemHeight);
    }

    baselineOffset: label.y + label.baselineOffset

    Impl.ControlIcon {
        id: icon
        x: {
            const position = root.__iconX + Math.floor((root.__iconColumnWidth - width) / 2);
            return root.mirrored ? root.width - width - position : position;
        }
        y: Math.floor((root.height - height) / 2)
        width: root.__iconWidth
        height: root.__iconHeight
        visible: root.hasIcon
        source: root.control.icon.name !== "" ? root.control.icon.name : root.control.icon.source.toString()
        color: root.control.icon.color
        mode: root.control.background?.iconMode ?? 0
    }

    Impl.ControlLabel {
        id: label
        x: root.mirrored ? root.width - width - root.__labelX : root.__labelX
        y: Math.floor((root.height - height) / 2)
        // it can cover a part of the empty columns next to it, but only if there is enough space for everything
        width: {
            const available = root.width < root.implicitWidth ? root.width - root.__labelX - root.__rightMargin : root.width - root.__labelX;
            return Math.max(0, Math.min(Math.ceil(implicitWidth), available));
        }
        height: implicitHeight
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: root.mirrored ? Text.AlignRight : Text.AlignLeft
        wrap: root.isInComboBox
        text: root.text
        font: root.control.font
        color: root.__textColor
    }

    Impl.FocusLine {
        x: label.x
        y: label.y + label.height - 1
        width: label.width
        height: 3
        visible: !Impl.StyleOptions.strongMenuFocus && !root.isInComboBox
        focused: root.control.highlighted || root.control.down
    }

    Impl.ControlLabel {
        id: shortcut
        x: root.mirrored ? root.__rightMargin : root.width - width - root.__rightMargin
        y: label.y
        width: Math.ceil(implicitWidth)
        height: label.height
        verticalAlignment: Text.AlignVCenter
        horizontalAlignment: root.mirrored ? Text.AlignLeft : Text.AlignRight
        text: Impl.StyleOptions.shortcutText(root.control.action?.shortcut)
        visible: root.__hasShortcut
        font: root.control.font
        color: Qt.alpha(root.__textColor, 100 / 255)
    }
}
