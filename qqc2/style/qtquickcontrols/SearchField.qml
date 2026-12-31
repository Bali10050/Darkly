/* SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

/**
 * Same as a QLineEdit with an icon at its start and a clear button at its end
 */
T.SearchField {
    id: control

    // see QLineEditPrivate::sideWidgetParameters
    readonly property int __iconSize: Impl.StyleOptions.smallIconSize
    readonly property int __buttonMargin: Math.floor(__iconSize / 4)
    readonly property int __buttonWidth: __iconSize + 6
    readonly property int __buttonHeight: __iconSize + 2
    readonly property int __buttonY: Math.trunc((height - __buttonHeight) / 2)

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    // see PaintedItem::onView
    readonly property bool __isOnView: parent !== null && parent.Kirigami.Theme.colorSet === Kirigami.Theme.View

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: !Boolean(background)

    // there is a small margin around of the text
    padding: Impl.Metrics.LineEdit_FrameWidth + 1
    leftPadding: horizontalPadding + 1 + ((mirrored ? clearIndicator : searchIndicator).indicator ? __buttonMargin + __buttonWidth : 0)
    rightPadding: horizontalPadding + 1 + ((mirrored ? searchIndicator : clearIndicator).indicator ? __buttonMargin + __buttonWidth : 0)

    searchIndicator.indicator: Item {
        x: control.mirrored ? control.width - width - control.__buttonMargin : control.__buttonMargin
        y: control.__buttonY
        width: control.__buttonWidth
        height: control.__buttonHeight

        Kirigami.Icon {
            anchors.centerIn: parent
            width: control.__iconSize
            height: control.__iconSize
            source: "search"
            enabled: control.enabled
        }
    }

    clearIndicator.indicator: Item {
        x: control.mirrored ? control.__buttonMargin : control.width - width - control.__buttonMargin
        y: control.__buttonY
        width: control.__buttonWidth
        height: control.__buttonHeight

        // see QLineEditIconButton::animateShow
        opacity: control.text.length > 0 ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: 160
            }
        }

        HoverHandler {
            cursorShape: control.text.length > 0 ? Qt.ArrowCursor : Qt.IBeamCursor
        }

        Impl.ControlIcon {
            anchors.centerIn: parent
            width: control.__iconSize
            height: control.__iconSize
            source: control.mirrored ? "edit-clear-locationbar-ltr" : "edit-clear-locationbar-rtl"
            // see QIcon::Mode
            mode: !control.enabled ? 1 : control.clearIndicator.pressed ? 2 : 0
        }
    }

    contentItem: Controls.TextField {
        padding: 0

        text: control.text
        placeholderText: control.placeholderText ?? ""
        font: control.font
        color: Kirigami.Theme.textColor
        selectionColor: Kirigami.Theme.highlightColor
        selectedTextColor: Kirigami.Theme.highlightedTextColor
        selectByMouse: control.selectTextByMouse ?? true
        hoverEnabled: false
        background: null

        Accessible.name: control.Accessible.name
        Accessible.description: control.Accessible.description
    }

    background: Impl.LineEditFrame {
        onView: control.__isOnView
        implicitWidth: Kirigami.Units.gridUnit * 11
        focused: control.activeFocus || (control.contentItem?.__hasContextMenu ?? false)
        hovered: control.hovered
        font: control.font
    }

    delegate: Controls.ItemDelegate {
        required property var model
        required property int index

        width: ListView.view ? ListView.view.width : implicitWidth
        text: model[control.textRole] ?? ""
        highlighted: control.highlightedIndex === index
        hoverEnabled: control.hoverEnabled
    }

    // the same as the one of a combobox
    popup: T.Popup {
        id: popup

        popupType: Impl.StyleOptions.listWindows && __geometry.__window.available ? T.Popup.Window : T.Popup.Item
        font: Impl.StyleOptions.popupFont(control.font, Impl.StyleOptions.translucentLists)

        readonly property Impl.ListPopupGeometry __geometry: Impl.ListPopupGeometry {
            control: control
            popup: popup
        }

        // the frames overlap
        x: __geometry.x
        y: control.height - 1
        width: __geometry.width
        height: Math.min(implicitHeight, __geometry.maximumHeight)
        implicitHeight: contentHeight + topPadding + bottomPadding

        margins: 0
        padding: Impl.Metrics.Frame_FrameWidth
        leftPadding: padding + (control.mirrored ? __scrollBarWidth : 0)
        rightPadding: padding + (control.mirrored ? 0 : __scrollBarWidth)

        readonly property real __scrollBarWidth: {
            const scrollBar = contentItem?.Controls.ScrollBar.vertical;
            return scrollBar?.visible && scrollBar.interactive ? scrollBar.width : 0;
        }

        Kirigami.Theme.colorSet: Kirigami.Theme.View
        Kirigami.Theme.inherit: false

        contentItem: ListView {
            Kirigami.Theme.colorSet: popup.Kirigami.Theme.colorSet
            Kirigami.Theme.inherit: false

            readonly property bool __isInComboBox: true

            implicitHeight: Math.min(contentHeight, contentHeight / Math.max(1, count) * 10)
            model: control.delegateModel
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            clip: contentHeight > height

            Controls.ScrollBar.vertical: Controls.ScrollBar {
                parent: popup.contentItem?.parent ?? null
                x: control.mirrored ? popup.padding : popup.width - width - popup.padding
                y: popup.topPadding
                height: popup.availableHeight
                __viewHasFocus: true
                __isInPopup: true
            }
        }

        background: Impl.PopupBackground {
            type: Impl.PopupPanel.ComboBox
            popup: true
        }
    }
}
