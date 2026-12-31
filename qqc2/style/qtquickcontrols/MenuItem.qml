/* SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
 * SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
 * SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.MenuItem {
    id: control

    // We can't do `control: control` inside a Component due to scoping issues, so set up an alias
    // to be used by the radio/check indicator components.
    property alias __controlRoot: control

    // these are the same for all items of a menu, so that the texts are aligned
    property bool __reserveSpaceForIndicator: menu?.__hasIndicators ?? checkable
    property bool __reserveSpaceForIcon: menu?.__hasIcons ?? (icon.name !== "" || icon.source.toString() !== "")

    readonly property int __shortcutWidth: contentItem?.shortcutWidth ?? 0

    // selected by the mouse or the keyboard
    readonly property bool __selected: enabled && (highlighted || down)

    // some applications use it for the items of a combobox, which do not look like the ones of a menu
    readonly property bool __isInComboBox: ListView.view?.__isInComboBox ?? false

    // only one item of a group can be checked, see QMenu::initStyleOption
    readonly property bool __isExclusive: autoExclusive
        || (action?.T.ActionGroup.group?.exclusive ?? T.ButtonGroup.group?.exclusive ?? false)
        || Impl.StyleOptions.isExclusive(action?.fromQAction ?? null)

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: menu !== null

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    // Note: Binding height here to make sure menu items that are not visible are
    // properly collapsed, otherwise they will still occupy space inside the menu.
    // This is not necessary if the whole menu is invisible.
    height: visible || !(parent?.visible ?? false) ? undefined : 0

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    Layout.fillWidth: true

    hoverEnabled: true

    // The contents are as large as the item, because there is a column for each of its parts
    padding: 0
    spacing: Impl.Metrics.MenuItem_ItemSpacing

    Kirigami.MnemonicData.enabled: control.enabled && control.visible && !control.__isInComboBox
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.MenuItem
    Kirigami.MnemonicData.label: control.text
    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(control.text))
        sequence: control.Kirigami.MnemonicData.sequence
        onActivated: {
            if (control.checkable) {
                control.toggle();
            } else {
                control.clicked();
            }
        }
    }

    indicator: Loader {
        x: control.mirrored ? control.width - width - Impl.Metrics.MenuItem_MarginWidth : Impl.Metrics.MenuItem_MarginWidth
        y: Math.floor((control.height - height) / 2)
        visible: control.checkable
        active: visible
        sourceComponent: control.__isExclusive ? radioIndicator : checkIndicator

        Component {
            id: checkIndicator
            Impl.CheckBoxIndicator {
                inMenu: true
                popup: true
                bounds: __controlRoot
                checkState: __controlRoot.checked ? Qt.Checked : Qt.Unchecked
                hovered: __controlRoot.__selected
                sunken: __controlRoot.down
                mirrored: __controlRoot.mirrored
            }
        }

        Component {
            id: radioIndicator
            Impl.RadioButtonIndicator {
                inMenu: true
                popup: true
                bounds: __controlRoot
                on: __controlRoot.checked
                hovered: __controlRoot.__selected
                sunken: __controlRoot.down
                mirrored: __controlRoot.mirrored
            }
        }
    }

    arrow: Impl.ArrowItem {
        popup: true
        x: control.mirrored ? Impl.Metrics.MenuItem_MarginWidth : control.width - width - Impl.Metrics.MenuItem_MarginWidth
        y: Math.floor((control.height - height) / 2)
        visible: control.subMenu
        type: Qt.RightArrow
        mirrored: control.mirrored
        hovered: control.__selected
        sunken: control.down
        on: control.__selected && Impl.StyleOptions.strongMenuFocus
    }

    contentItem: Impl.IconLabelShortcutContent {
        control: control
        text: control.__isInComboBox ? control.text : Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        reserveSpaceForIndicator: control.__reserveSpaceForIndicator
        reserveSpaceForIcon: control.__reserveSpaceForIcon
        reservedShortcutWidth: control.menu?.__shortcutWidth ?? shortcutWidth
        isInComboBox: control.__isInComboBox
    }

    background: Impl.MenuItemPanel {
        popup: true
        inComboBox: control.__isInComboBox
        on: control.__selected
        hovered: control.hovered
        sunken: control.down
        mirrored: control.mirrored
    }
}
