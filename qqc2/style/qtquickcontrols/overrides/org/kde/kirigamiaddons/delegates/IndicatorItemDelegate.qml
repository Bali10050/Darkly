// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: T.ItemDelegate {
// requires: background: Rectangle {
// requires: required property bool unread
// requires: property ListView listView

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * An item with a marker if it has not been read yet
 */
Originals.IndicatorItemDelegate {
    id: control

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
        view: control.listView
    }
    readonly property bool __isSelected: highlighted || checked || down

    leftInset: __geometry.leftMargin
    rightInset: __geometry.rightMargin
    topInset: __geometry.topMargin
    bottomInset: __geometry.bottomMargin

    topPadding: topInset + verticalPadding
    bottomPadding: bottomInset + verticalPadding
    horizontalPadding: __geometry.sideMargin + padding
    leftPadding: horizontalPadding + __geometry.leftMargin - __geometry.sideMargin
    rightPadding: horizontalPadding + __geometry.rightMargin - __geometry.sideMargin
    spacing: __geometry.spacing

    // everything in the item is painted on top of the selection
    Kirigami.Theme.colorSet: __isSelected ? Kirigami.Theme.Selection : parent?.Kirigami.Theme.colorSet ?? Kirigami.Theme.View
    Kirigami.Theme.inherit: !__isSelected

    background: Impl.DelegateBackground {
        id: panel

        control: control
        selected: control.__isSelected
        hovered: control.hovered

        Rectangle {
            anchors {
                left: parent.left
                verticalCenter: parent.verticalCenter
                leftMargin: Impl.Metrics.ItemView_ItemMarginWidth
            }
            width: Impl.Metrics.SidePanel_ItemMarginWidth
            height: parent.height / 2
            radius: width / 2
            visible: control.unread
            color: control.__isSelected ? Kirigami.Theme.highlightedTextColor : Kirigami.Theme.highlightColor
        }
    }
}
