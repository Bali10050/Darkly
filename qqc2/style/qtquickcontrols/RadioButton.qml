/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.RadioButton {
    id: control

    // there is always some space next to the label
    readonly property int __labelMargin: contentItem?.hasLabel ?? false ? Impl.Metrics.CheckBox_ItemSpacing : 0

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + 2 * padding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    padding: 0
    // enough for the line below of the label
    verticalPadding: padding + Impl.Metrics.CheckBox_FocusMarginWidth
    leftPadding: horizontalPadding + (mirrored ? __labelMargin : 0)
    rightPadding: horizontalPadding + (mirrored ? 0 : __labelMargin)

    spacing: Impl.Metrics.CheckBox_ItemSpacing

    hoverEnabled: Qt.styleHints.useHoverEffects

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    indicator: Impl.RadioIndicator {
        control: control
    }

    Kirigami.MnemonicData.enabled: control.enabled && control.visible
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.ActionElement
    Kirigami.MnemonicData.label: control.text
    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(control.text))
        sequence: control.Kirigami.MnemonicData.sequence
        onActivated: control.animateClick()
    }

    contentItem: Impl.InlineIconLabelContent {
        control: control
        text: Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        // the text itself is not aligned to the right in right-to-left layouts, only its rectangle
        alignment: Qt.AlignLeft | Qt.AlignAbsolute | Qt.AlignVCenter
    }
}
