/*
    SPDX-FileCopyrightText: 2018 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2017 The Qt Company Ltd.

    SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later
*/

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.RoundButton {
    id: control

    // the contents move together with the button
    readonly property int __pressedOffset: (down || checked) && !flat ? 1 : 0

    // it is still round if there is only a single letter
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitHeight)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    Kirigami.Theme.colorSet: control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button
    Kirigami.Theme.inherit: control.flat

    padding: Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth
    topPadding: verticalPadding + __pressedOffset
    bottomPadding: verticalPadding - __pressedOffset

    spacing: Impl.Metrics.Button_ItemSpacing

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    Kirigami.MnemonicData.enabled: control.enabled && control.visible
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.ActionElement
    Kirigami.MnemonicData.label: control.display !== T.Button.IconOnly ? control.text : ""
    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(control.text))
        sequence: control.Kirigami.MnemonicData.sequence
        onActivated: control.animateClick()
    }

    contentItem: Impl.IconLabelContent {
        control: control
        text: Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        overhang: Qt.size(control.horizontalPadding - Impl.Metrics.Frame_FrameWidth, control.verticalPadding - Impl.Metrics.Frame_FrameWidth)
    }

    background: Impl.ButtonPanel {
        radius: control.radius
        floating: true
        hovered: control.hovered
        sunken: control.down
        on: control.checked
        focused: control.activeFocus || control.highlighted
        flat: control.flat
        mirrored: control.mirrored
    }
}
