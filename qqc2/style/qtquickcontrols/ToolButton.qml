/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.kirigami.templates as KT
import org.kde.darkly.impl as Impl

T.ToolButton {
    id: control

    // HACK: Compatibility with qqc2-desktop-style hack for showing arrows when buttons open menus
    property bool __showMenuArrow: false

    // The toolbar of a page is not a ToolBar in Kirigami
    readonly property bool __isInToolBar: {
        for (let item = parent; item; item = item.parent) {
            if (item instanceof T.ToolBar || item instanceof Kirigami.ToolBarLayout) {
                return true;
            }
        }
        // The colors can change while the parents are evaluated for the first time
        return Kirigami.Theme.inherit && Kirigami.Theme.colorSet === Kirigami.Theme.Header;
    }

    readonly property bool __hasLabel: text !== "" && display !== T.AbstractButton.IconOnly
    // see Button
    readonly property bool __hasPadding: __hasLabel || contentItem instanceof Impl.IconLabelLayout
    // the contents move together with the button
    readonly property int __pressedOffset: (down || checked) && !flat ? 1 : 0
    readonly property int __horizontalOffset: mirrored ? -__pressedOffset : __pressedOffset

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding,
                            implicitIndicatorWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    flat: true
    hoverEnabled: Qt.styleHints.useHoverEffects

    Kirigami.Theme.colorSet: control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button
    Kirigami.Theme.inherit: control.flat
    // Absolutely terrible HACK:
    // For some reason, ActionToolBar overrides the colorSet and inherit attached properties
    Component.onCompleted: {
        Kirigami.Theme.colorSet = Qt.binding(() => control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button);
        Kirigami.Theme.inherit = Qt.binding(() => control.flat);
    }

    padding: {
        if (!__hasPadding) {
            return 0;
        }
        return flat ? Impl.Metrics.ToolButton_MarginWidth : Impl.Metrics.Button_MarginWidth + Impl.Metrics.Frame_FrameWidth;
    }
    // QToolButton adds some space around of its text
    horizontalPadding: padding + (__hasLabel ? Impl.StyleOptions.textWidth(" ", font) : 0)
    topPadding: verticalPadding + __pressedOffset
    bottomPadding: verticalPadding - __pressedOffset
    leftPadding: horizontalPadding + __horizontalOffset
    rightPadding: horizontalPadding - __horizontalOffset

    spacing: Impl.Metrics.ToolButton_ItemSpacing

    // Icons in lists, messages and dialogs are as small as the ones of a QToolButton, see QToolButton::initStyleOption. But most tool buttons
    // are in something that is used like a tool bar, even if it is not one. The default style of KDE has large icons in all of them
    readonly property bool __hasSmallIcon: {
        if (!flat) {
            return true;
        }
        if (__isInToolBar) {
            return false;
        }
        for (let item = parent; item; item = item.parent) {
            if (item instanceof T.AbstractButton || item instanceof KT.InlineMessage || item.toString().startsWith("QQuickPopupItem")) {
                return true;
            }
        }
        return control instanceof Kirigami.ContextualHelpButton;
    }
    readonly property int __iconSize: __hasSmallIcon ? Impl.StyleOptions.smallIconSize : Impl.StyleOptions.toolBarIconSize
    icon.width: __iconSize
    icon.height: __iconSize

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
        overhang: Qt.size(control.horizontalPadding, control.verticalPadding)
        labelAlignment: Qt.AlignLeft
        defaultIconSize: control.__iconSize
    }

    background: Impl.ToolButtonPanel {
        // same height as a button with an icon, for contents of an application
        implicitHeight: control.contentItem instanceof Impl.IconLabelLayout ? 0
            : Math.max(Impl.StyleOptions.fontHeight(control.font), control.icon.height) + 2 * Impl.Metrics.ToolButton_MarginWidth
        // HACK: Compatibility with qqc2-desktop-style hack for showing arrows when buttons open menus
        // This one is in the background because that's what Kirigami expects
        property alias showMenuArrow: control.__showMenuArrow

        hovered: control.hovered
        sunken: control.down
        on: control.checked
        focused: control.visualFocus || control.highlighted
        flat: control.flat
        mirrored: control.mirrored
        // There is only an arrow if the menu is opened after a delay in QtWidgets. Nearly all menus open immediately, so that this is not
        // the same as Accessible.ButtonMenu
        menuArrow: control.__showMenuArrow
    }
}
