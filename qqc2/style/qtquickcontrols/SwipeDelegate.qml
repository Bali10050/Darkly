/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import org.kde.darkly.impl as Impl

T.SwipeDelegate {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + __geometry.extraHeight,
                             implicitIndicatorHeight + topPadding + bottomPadding)

    readonly property Impl.DelegateGeometry __geometry: Impl.DelegateGeometry {
        control: control
    }

    padding: __geometry.padding
    verticalPadding: __geometry.isHigh ? 2 * padding : padding
    leftPadding: __geometry.leftMargin + horizontalPadding
    rightPadding: __geometry.rightMargin + horizontalPadding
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
        text: control.text
        alignment: control.display === T.AbstractButton.TextUnderIcon ? Qt.AlignCenter : Qt.AlignLeft | Qt.AlignVCenter
        viewItem: control.__geometry.isInFrame
        wrapText: control.__geometry.isInComboBox
        defaultIconSize: control.__geometry.iconSize
    }

    background: Impl.DelegateBackground {
        control: control
        sidePanel: !control.__geometry.isInFrame
    }

    clip: true
    swipe.transition: Transition {
        SmoothedAnimation {
            velocity: 3
            easing.type: Easing.InOutCubic
        }
    }
}
