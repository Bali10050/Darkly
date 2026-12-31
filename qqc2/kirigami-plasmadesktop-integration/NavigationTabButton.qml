/*
 *  SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.kirigami.templates as KT
import org.kde.darkly.impl as Impl

/**
 * With the text beside the icon, this is the same as an item of the side bar of Dolphin, see KFilePlacesViewDelegate. With the text below, it
 * is the same as a page in the list of its settings, see KPageListViewDelegate
 */
KT.NavigationTabButton {
    id: control

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
    }
    readonly property bool __hasIcon: display !== T.AbstractButton.TextOnly && (icon.name !== "" || icon.source.toString() !== "")
    // there is less space in a bar than in a side bar
    readonly property bool __isInBar: parent instanceof RowLayout
    readonly property int __itemSpacing: Impl.Metrics.PageList_ItemSpacing
    readonly property int __iconSize: __isInBar ? Kirigami.Units.iconSizes.smallMedium : __geometry.iconSize

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + __geometry.extraHeight)

    display: T.AbstractButton.TextUnderIcon

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    hoverEnabled: true

    padding: __geometry.padding
    leftPadding: leftInset + horizontalPadding
    rightPadding: rightInset + horizontalPadding
    topPadding: topInset + verticalPadding + (__hasIcon ? __geometry.iconOffset : 0)
    bottomPadding: bottomInset + verticalPadding - (__hasIcon ? __geometry.iconOffset : 0)
    spacing: __geometry.spacing

    leftInset: __isInBar && __geometry.hasNeighbor(mirrored ? 1 : -1) ? Math.floor(__itemSpacing / 2) : __geometry.leftMargin
    rightInset: __isInBar && __geometry.hasNeighbor(mirrored ? -1 : 1) ? Math.ceil(__itemSpacing / 2) : __geometry.rightMargin
    topInset: __isInBar ? __geometry.sideMargin : __geometry.topMargin
    bottomInset: __isInBar ? __geometry.sideMargin : __geometry.bottomMargin

    icon.width: __iconSize
    icon.height: __iconSize

    // for symbols that are used instead of an icon
    font.pointSize: !__hasIcon && display === T.AbstractButton.TextUnderIcon
        ? Kirigami.Theme.defaultFont.pointSize * 1.2 : Kirigami.Theme.defaultFont.pointSize

    contentItem: Impl.IconLabelContent {
        control: control
        text: Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        alignment: control.display === T.AbstractButton.TextBesideIcon ? Qt.AlignLeft | Qt.AlignVCenter : Qt.AlignCenter
        defaultIconSize: control.__iconSize
    }

    background: Impl.ItemViewPanel {
        // the same height with and without an icon
        implicitHeight: control.display === T.AbstractButton.TextBesideIcon ? control.__iconSize + 2 * control.padding : 0

        selected: control.checked || control.down
        hovered: control.hovered
        focused: control.visualFocus
        mirrored: control.mirrored
    }
}
