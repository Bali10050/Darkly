/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.DelayButton {
    id: control

    readonly property bool __hasLabel: text !== "" && display !== T.AbstractButton.IconOnly
    // see Button
    readonly property bool __hasPadding: __hasLabel || contentItem instanceof Impl.IconLabelLayout
    // the contents move together with the button
    readonly property int __pressedOffset: down || checked ? 1 : 0

    implicitWidth: {
        let width = Math.max(implicitContentWidth, implicitIndicatorWidth) + leftPadding + rightPadding;
        if (__hasLabel) {
            width = Math.max(width, Impl.Metrics.Button_MinWidth + 2 * Impl.Metrics.Frame_FrameWidth);
        }
        return Math.max(width + Impl.StyleOptions.buttonWidth,
                        implicitBackgroundWidth + leftInset + rightInset);
    }
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             Math.max(implicitContentHeight, implicitIndicatorHeight) + topPadding + bottomPadding + Impl.StyleOptions.buttonHeight)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    padding: __hasPadding ? Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth : 0
    topPadding: verticalPadding + __pressedOffset
    bottomPadding: verticalPadding - __pressedOffset

    spacing: Impl.Metrics.Button_ItemSpacing

    transition: Transition {
        NumberAnimation {
            duration: control.delay * (control.pressed ? 1.0 - control.progress : 0.3 * control.progress)
        }
    }

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    Kirigami.MnemonicData.enabled: control.enabled && control.visible
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.ActionElement
    Kirigami.MnemonicData.label: control.display !== T.Button.IconOnly ? control.text : ""
    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(control.text))
        sequence: control.Kirigami.MnemonicData.sequence
        onActivated: control.clicked()
    }

    contentItem: Impl.IconLabelContent {
        control: control
        text: Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        overhang: Qt.size(control.horizontalPadding - Impl.Metrics.Frame_FrameWidth, control.verticalPadding - Impl.Metrics.Frame_FrameWidth)
        color: control.progress > 0.5 ? Kirigami.Theme.highlightedTextColor : control.background?.textColor ?? Kirigami.Theme.textColor
    }

    // There is no equivalent in the widget style. It fills up with the colors of a checked button
    background: Impl.ButtonPanel {
        id: panel
        // Same height as a button with a text, for contents of an application. They are often smaller, or have less padding
        implicitHeight: control.contentItem instanceof Impl.IconLabelLayout ? 0
            : Impl.StyleOptions.fontHeight(control.font) + 2 * (Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth) + Impl.StyleOptions.buttonHeight
        hovered: control.hovered
        sunken: control.down
        focused: control.activeFocus

        Item {
            x: control.mirrored ? parent.width - width : 0
            width: Math.round(parent.width * control.progress)
            height: parent.height
            visible: width > 0
            clip: true

            Impl.ButtonPanel {
                x: control.mirrored ? parent.width - width : 0
                width: panel.width
                height: panel.height
                hovered: control.hovered
                on: true
            }
        }
    }
}
