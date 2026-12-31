// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: T.ItemDelegate {
// requires: background: Rectangle {
// requires: property var listView
// requires: root.horizontalPadding + Kirigami.Units.smallSpacing

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * Same as RadioDelegate.qml
 */
Originals.RadioDelegate {
    id: control

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
        view: control.listView?.view ?? null
    }
    readonly property bool __isSelected: highlighted || down
    // these have a large icon
    readonly property bool __hasSubtitle: contentItem?.subtitle !== undefined

    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    padding: __geometry.padding
    // the indicator has another margin in addition to this one
    horizontalPadding: __geometry.sideMargin + padding - Kirigami.Units.smallSpacing
    topPadding: __geometry.topMargin + verticalPadding
    bottomPadding: __geometry.bottomMargin + verticalPadding
    spacing: __geometry.spacing

    leftInset: __geometry.leftMargin
    rightInset: __geometry.rightMargin
    topInset: __geometry.topMargin
    bottomInset: __geometry.bottomMargin

    icon.width: __hasSubtitle ? Kirigami.Units.iconSizes.large : __geometry.iconSize
    icon.height: __hasSubtitle ? Kirigami.Units.iconSizes.large : __geometry.iconSize

    // everything in the item is painted on top of the selection
    Kirigami.Theme.colorSet: __isSelected ? Kirigami.Theme.Selection : parent?.Kirigami.Theme.colorSet ?? Kirigami.Theme.View
    Kirigami.Theme.inherit: !__isSelected

    background: Impl.DelegateBackground {
        control: control
        sidePanel: !control.__geometry.isInFrame && !control.__hasSubtitle
        selected: control.__isSelected
        hovered: control.hovered || control.dropAreaHovered
    }
}
