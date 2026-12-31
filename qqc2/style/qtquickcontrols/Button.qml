/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.Button {
    id: control

    readonly property bool __hasLabel: text !== "" && display !== T.AbstractButton.IconOnly
    readonly property bool __hasMenuArrow: Accessible.role === Accessible.ButtonMenu
    // There is no padding in the default style of KDE, applications that are made for it already add some to their own contents. They have no
    // text then, because that style would paint it below of them
    readonly property bool __hasPadding: __hasLabel || contentItem instanceof Impl.IconLabelLayout
    // the contents move together with the button
    readonly property int __pressedOffset: (down || checked) && !flat ? 1 : 0

    implicitWidth: {
        let width = Math.max(implicitContentWidth, implicitIndicatorWidth) + leftPadding + rightPadding;
        if (!__hasLabel && (contentItem?.hasIcon ?? false)) {
            // see Style::pushButtonSizeFromContents, the width of a missing text is -1
            width -= 1;
        }
        if (__hasMenuArrow && implicitContentWidth > 0) {
            // the arrow is closer to the edge of the button than everything else
            width += Impl.Metrics.Button_MarginWidth;
        }
        if (__hasLabel) {
            width = Math.max(width, Impl.Metrics.Button_MinWidth + 2 * Impl.Metrics.Frame_FrameWidth);
        }
        return Math.max(width + Impl.StyleOptions.buttonWidth,
                        implicitBackgroundWidth + leftInset + rightInset);
    }
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             Math.max(implicitContentHeight, implicitIndicatorHeight) + topPadding + bottomPadding + Impl.StyleOptions.buttonHeight)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    flat: false
    hoverEnabled: Qt.styleHints.useHoverEffects

    Kirigami.Theme.colorSet: control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button
    Kirigami.Theme.inherit: control.flat
    // Absolutely terrible HACK:
    // For some reason, ActionToolBar overrides the colorSet and inherit attached properties
    Component.onCompleted: {
        Kirigami.Theme.colorSet = Qt.binding(() => control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button);
        Kirigami.Theme.inherit = Qt.binding(() => control.flat);
    }

    padding: __hasPadding ? Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth : 0
    topPadding: verticalPadding + __pressedOffset
    bottomPadding: verticalPadding - __pressedOffset
    leftPadding: horizontalPadding + (mirrored ? __menuArrowPadding : 0)
    rightPadding: horizontalPadding + (mirrored ? 0 : __menuArrowPadding)
    readonly property int __menuArrowPadding: __hasMenuArrow
        ? Impl.Metrics.MenuButton_IndicatorWidth + Impl.Metrics.Button_ItemSpacing - Impl.Metrics.Button_MarginWidth : 0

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
        // see Style::pushButtonContentsRect
        overhang: Qt.size(control.__hasMenuArrow ? 0 : control.horizontalPadding - Impl.Metrics.Frame_FrameWidth,
                          control.verticalPadding - Impl.Metrics.Frame_FrameWidth)
        // icons can be disabled in the settings of the desktop, unless there is nothing else
        display: control.flat || !control.__hasLabel || Impl.StyleOptions.iconsOnButtons ? control.display : T.AbstractButton.TextOnly
    }

    background: Impl.ButtonPanel {
        // Same height as a button with a text, for contents of an application. They are often smaller, or have less padding
        implicitHeight: control.contentItem instanceof Impl.IconLabelLayout ? 0
            : Impl.StyleOptions.fontHeight(control.font) + 2 * (Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth) + Impl.StyleOptions.buttonHeight
        hovered: control.hovered
        sunken: control.down
        on: control.checked
        focused: control.activeFocus || control.highlighted
        flat: control.flat
        mirrored: control.mirrored
        defaultButton: control.Accessible.defaultButton
        menuArrow: control.__hasMenuArrow
    }
}
