/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import org.kde.darkly.impl as Impl

T.ItemDelegate {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + __geometry.extraHeight,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    hoverEnabled: true

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
    }

    padding: __geometry.padding
    verticalPadding: __geometry.isHigh ? 2 * padding : padding
    leftPadding: __geometry.leftMargin + horizontalPadding + (indicator && !mirrored ? implicitIndicatorWidth + spacing : 0)
    rightPadding: __geometry.rightMargin + horizontalPadding + (indicator && mirrored ? implicitIndicatorWidth + spacing : 0)
    topPadding: __geometry.topMargin + verticalPadding + __geometry.iconOffset
    bottomPadding: __geometry.bottomMargin + verticalPadding - __geometry.iconOffset
    spacing: __geometry.spacing

    // the background fills everything if an application removes the padding
    leftInset: Math.max(0, Math.min(__geometry.leftMargin, leftPadding - Impl.Metrics.SidePanel_ItemMarginWidth))
    rightInset: Math.max(0, Math.min(__geometry.rightMargin, rightPadding - Impl.Metrics.SidePanel_ItemMarginWidth))
    topInset: Math.min(__geometry.topMargin, topPadding)
    bottomInset: Math.min(__geometry.bottomMargin, bottomPadding)

    icon.width: __geometry.iconSize
    icon.height: __geometry.iconSize

    T.ToolTip.visible: (Kirigami.Settings.tabletMode ? down : hovered) && (contentItem.truncated ?? false)
    T.ToolTip.text: text
    T.ToolTip.delay: Kirigami.Units.toolTipDelay

    contentItem: Impl.IconLabelContent {
        control: control
        alignment: control.display === T.AbstractButton.TextUnderIcon ? Qt.AlignCenter : Qt.AlignLeft | Qt.AlignVCenter
        viewItem: control.__geometry.isInFrame
        wrapText: control.__geometry.isInComboBox
        defaultIconSize: control.__geometry.iconSize
    }

    background: Impl.DelegateBackground {
        control: control
        sidePanel: !control.__geometry.isInFrame
    }
}
