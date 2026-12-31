/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.TabButton {
    id: control

    readonly property T.TabBar __tabBar: T.TabBar.tabBar
    readonly property bool __hasLabel: text !== "" && display !== T.AbstractButton.IconOnly
    readonly property bool __hasIcon: display !== T.AbstractButton.TextOnly && (icon.name !== "" || icon.source.toString() !== "")
    // see Button
    readonly property bool __hasPadding: __hasLabel || contentItem instanceof Impl.IconLabelLayout
    readonly property bool __iconBesideLabel: __hasIcon && __hasLabel && display === T.AbstractButton.TextBesideIcon

    // see QTabBar::tabSizeHint and Style::tabBarTabSizeFromContents
    readonly property int __contentHeight: display === T.AbstractButton.TextUnderIcon
        ? implicitContentHeight : Math.max(Impl.StyleOptions.fontHeight(font), __hasIcon ? icon.height || Impl.StyleOptions.smallIconSize : 0)
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding + (__iconBesideLabel ? 2 : 1) * Impl.Metrics.TabBar_TabItemSpacing,
                            __hasLabel ? Impl.Metrics.TabBar_TabMinWidth : 0)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             __contentHeight + topPadding + bottomPadding,
                             Impl.Metrics.TabBar_TabMinHeight + Impl.StyleOptions.tabsHeight + (__hasLabel ? Impl.StyleOptions.tabLabelMargin : 0))
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    padding: __hasPadding ? Impl.Metrics.TabBar_TabMarginHeight : 0
    horizontalPadding: __hasPadding ? Impl.Metrics.TabBar_TabMarginWidth : 0

    spacing: 4

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    // the background of the selected tab is highlighted
    Kirigami.Theme.inherit: true

    Kirigami.MnemonicData.enabled: control.enabled && control.visible
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.SecondaryControl
    Kirigami.MnemonicData.label: control.display !== T.Button.IconOnly ? control.text : ""
    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(control.text))
        sequence: control.Kirigami.MnemonicData.sequence
        onActivated: control.toggle()
    }

    contentItem: Impl.IconLabelContent {
        control: control
        text: Impl.MnemonicText.of(control.Kirigami.MnemonicData)
        // the label is in the center of what is left next to the icon
        iconInset: Impl.StyleOptions.cornerRadius
    }

    background: Impl.TabPanel {
        readonly property int index: control.T.TabBar.index
        readonly property int currentIndex: control.__tabBar?.currentIndex ?? -1

        hovered: control.hovered
        sunken: control.down
        on: control.checked
        focused: control.visualFocus
        mirrored: control.mirrored
        atBottom: control.T.TabBar.position === T.TabBar.Footer
        first: index <= 0
        last: index === (control.__tabBar?.count ?? 1) - 1
        previousSelected: currentIndex >= 0 && currentIndex === index - 1
        nextSelected: currentIndex >= 0 && currentIndex === index + 1
    }
}
