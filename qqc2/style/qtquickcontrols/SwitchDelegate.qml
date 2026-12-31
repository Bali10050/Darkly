/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.SwitchDelegate {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + __geometry.extraHeight,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
    }

    padding: __geometry.padding
    verticalPadding: __geometry.isHigh ? 2 * padding : padding
    // applications can replace the contents, which must not be on top of the indicator
    leftPadding: __geometry.leftMargin + horizontalPadding + (mirrored ? 0 : __geometry.indicatorSpace)
    rightPadding: __geometry.rightMargin + horizontalPadding + (mirrored ? __geometry.indicatorSpace : 0)
    topPadding: __geometry.topMargin + verticalPadding
    bottomPadding: __geometry.bottomMargin + verticalPadding
    spacing: __geometry.spacing

    leftInset: Math.max(0, Math.min(__geometry.leftMargin, leftPadding - Impl.Metrics.SidePanel_ItemMarginWidth))
    rightInset: Math.max(0, Math.min(__geometry.rightMargin, rightPadding - Impl.Metrics.SidePanel_ItemMarginWidth))
    topInset: Math.min(__geometry.topMargin, topPadding)
    bottomInset: Math.min(__geometry.bottomMargin, bottomPadding)

    icon.width: __geometry.iconSize
    icon.height: __geometry.iconSize

    contentItem: Impl.IconLabelContent {
        control: control
        alignment: control.display === T.AbstractButton.TextUnderIcon ? Qt.AlignCenter : Qt.AlignLeft | Qt.AlignVCenter
        viewItem: control.__geometry.isInFrame
        wrapText: control.__geometry.isInComboBox
        defaultIconSize: control.__geometry.iconSize
        includesIndicator: false
    }

    indicator: Impl.SwitchIndicator {
        control: control
        x: control.__geometry.indicatorX(width)
        y: control.__geometry.indicatorY(height)
    }

    background: Impl.DelegateBackground {
        control: control
        sidePanel: !control.__geometry.isInFrame
    }
}
