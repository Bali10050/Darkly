/* SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
 * SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
 * SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Window
import QtQuick.Templates as T
import QtQuick.Controls as Controls
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ComboBox {
    id: control

    readonly property bool __hasIcon: (Kirigami.StyleHints.iconName ?? "") !== "" || (Kirigami.StyleHints.iconSource ?? "").toString() !== ""
    readonly property int __iconWidth: __hasIcon ? icon.width + 4 : 0
    // the contents move together with the button
    readonly property int __pressedOffset: background?.on && !editable && !flat ? 1 : 0

    // There are no margins if there is not enough space for them. The implicit size does not depend on this
    property bool __hasMargins: true
    readonly property int __missingMargin: __hasMargins ? 0 : Impl.Metrics.ComboBox_FrameWidth

    function __updateMargins() {
        __hasMargins = height <= 0 || Math.round(height) >= Impl.StyleOptions.fontHeight(font) + 2 * Impl.Metrics.ComboBox_FrameWidth;
    }
    onHeightChanged: Qt.callLater(__updateMargins)
    onFontChanged: {
        Qt.callLater(__updateMargins);
        Qt.callLater(__updateWidestText);
    }

    // Same as in QComboBox, the width does not depend on the current item. Another policy of Qt would do this as well, but it looks at all
    // items again for each one that is added
    implicitContentWidthPolicy: T.ComboBox.WidestTextWhenCompleted
    property int __widestText: 0
    function __updateWidestText() {
        let width = 0;
        for (let i = 0; i < count; ++i) {
            // QtWidgets does not round it up
            width = Math.max(width, Impl.StyleOptions.boundingWidth(textAt(i), font));
        }
        __widestText = width;
    }
    onDelegateModelChanged: Qt.callLater(__updateWidestText)
    onTextRoleChanged: Qt.callLater(__updateWidestText)
    Component.onCompleted: __updateWidestText()

    Connections {
        target: control.delegateModel
        function onModelUpdated() {
            Qt.callLater(control.__updateWidestText);
        }
    }

    readonly property real __contentWidth: {
        if (!(contentItem instanceof TextInput)) {
            return contentItem?.implicitWidth ?? 0;
        }
        if (implicitContentWidthPolicy === T.ComboBox.ContentItemImplicitWidth) {
            return implicitContentWidth;
        }
        // see QComboBoxPrivate::recomputeSizeHint, the text does not have to be the one of an item
        return Math.max(count > 0 ? __widestText || implicitContentWidth : 7 * Impl.StyleOptions.textWidth("x", font),
                        Impl.StyleOptions.boundingWidth(displayText, font));
    }

    // see Style::comboBoxSizeFromContents, there is some space next to the arrow
    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            __contentWidth + leftPadding + rightPadding + __missingMargin
                            + Impl.Metrics.ComboBox_FrameWidth + Impl.Metrics.Button_ItemSpacing + (editable ? -2 : 0))
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             // see QComboBoxPrivate::recomputeSizeHint
                             Math.max((contentItem === textField ? Math.max(Impl.StyleOptions.lineHeight(font), 14) : implicitContentHeight) + 2,
                                      Impl.Metrics.MenuButton_IndicatorWidth,
                                      implicitIndicatorHeight) + topPadding + bottomPadding + 2 * __missingMargin)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    // see PaintedItem::onView
    readonly property bool __isOnView: editable && parent !== null && parent.Kirigami.Theme.colorSet === Kirigami.Theme.View

    Kirigami.Theme.colorSet: control.editable ? Kirigami.Theme.View : (control.flat ? Kirigami.Theme.Window : Kirigami.Theme.Button)
    Kirigami.Theme.inherit: control.flat && !control.editable

    hoverEnabled: Qt.styleHints.useHoverEffects
    wheelEnabled: count > 1

    padding: Impl.Metrics.ComboBox_FrameWidth - __missingMargin
    topPadding: verticalPadding + __pressedOffset
    bottomPadding: verticalPadding - __pressedOffset
    leftPadding: __pressedOffset + (mirrored ? __endPadding : __startPadding)
    rightPadding: (mirrored ? __startPadding : __endPadding) - __pressedOffset
    readonly property int __startPadding: horizontalPadding + (editable ? 2 : 1) + __iconWidth
    readonly property int __endPadding: Impl.Metrics.MenuButton_IndicatorWidth + (editable ? 2 : 1)

    contentItem: Controls.TextField {
        id: textField

        palette: control.palette
        padding: 0

        text: control.editable ? control.editText : control.displayText
        font: control.font

        enabled: control.editable
        autoScroll: control.editable
        readOnly: control.down || !control.editable
        inputMethodHints: control.inputMethodHints
        validator: control.validator
        selectByMouse: control.selectTextByMouse
        verticalAlignment: Qt.AlignVCenter

        color: control.background?.textColor ?? control.Kirigami.Theme.textColor
        background: null
        visible: control.editable
    }

    // The text field is only needed for editing, and for the size
    Impl.ControlLabel {
        x: control.leftPadding
        y: control.topPadding
        width: control.availableWidth
        height: control.availableHeight
        visible: !control.editable && control.contentItem !== null && control.contentItem === textField
        text: control.displayText
        font: control.font
        color: control.background?.textColor ?? Kirigami.Theme.textColor
        horizontalAlignment: control.mirrored ? Text.AlignRight : Text.AlignLeft
        verticalAlignment: Text.AlignVCenter
    }

    Impl.ControlIcon {
        id: icon
        width: Impl.StyleOptions.smallIconSize
        height: Impl.StyleOptions.smallIconSize
        x: {
            const position = control.horizontalPadding + 2;
            return control.__pressedOffset + (control.mirrored ? control.width - width - position : position);
        }
        y: Math.floor((control.height - height) / 2) + control.__pressedOffset
        visible: control.__hasIcon
        source: control.Kirigami.StyleHints.iconName || (control.Kirigami.StyleHints.iconSource ?? "").toString()
        flat: control.flat
        mode: control.background?.iconMode ?? 0
    }

    // the arrow is painted by the background
    indicator: Item {
        implicitWidth: Impl.Metrics.MenuButton_IndicatorWidth
        implicitHeight: Impl.Metrics.MenuButton_IndicatorWidth
        x: control.mirrored ? Impl.Metrics.Frame_FrameWidth : control.width - width - Impl.Metrics.Frame_FrameWidth
        y: Math.floor((control.height - height) / 2)

        HoverHandler {
            id: arrowHover
        }
    }

    background: Impl.ComboBoxPanel {
        onView: control.__isOnView
        font: control.font
        hovered: control.hovered
        arrowHovered: arrowHover.hovered
        on: control.down && !(control.popup?.exit?.running ?? false)
        sunken: control.pressed
        focused: control.activeFocus || (control.contentItem?.__hasContextMenu ?? false)
        flat: control.flat
        mirrored: control.mirrored
        editable: control.editable
        empty: control.count === 0
    }

    // the popup is about to open, and applications can have their own delegates
    onPressedChanged: {
        if (pressed && popup?.contentItem instanceof ListView) {
            popup.contentItem.forceLayout();
            popup.__geometry?.updateItems();
        }
    }

    delegate: Controls.ItemDelegate {
        required property var model
        required property int index

        width: ListView.view ? ListView.view.width : implicitWidth
        text: model[control.textRole]
        highlighted: control.highlightedIndex === index
        hoverEnabled: control.hoverEnabled
    }

    popup: T.Popup {
        id: popup

        // only the compositor can blur what is behind of it
        popupType: Impl.StyleOptions.listWindows && __geometry.__window.available ? T.Popup.Window : T.Popup.Item
        font: Impl.StyleOptions.popupFont(control.font, Impl.StyleOptions.translucentLists)

        readonly property Impl.ListPopupGeometry __geometry: Impl.ListPopupGeometry {
            control: control
            popup: popup
            textWidth: control.__widestText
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
            // items do not inherit the colors of popups
            Kirigami.Theme.colorSet: popup.Kirigami.Theme.colorSet
            Kirigami.Theme.inherit: false

            // for the size of the items
            readonly property bool __isInComboBox: true

            // The view does not create its items before the popup is visible. The size has to be known at this time already, because
            // it can be a window
            readonly property real __itemHeight: contentHeight > 0 && control.count > 0
                ? contentHeight / control.count
                : Impl.StyleOptions.lineHeight(control.font) + 4 * Impl.Metrics.ItemView_ItemMarginWidth
            // same as QComboBox::maxVisibleItems
            implicitHeight: Math.round(Math.min(control.count, 10) * __itemHeight)
            model: control.delegateModel // Why isn't this in the ComboBox documentation?
            currentIndex: control.highlightedIndex
            highlightMoveDuration: 0
            boundsBehavior: Flickable.StopAtBounds
            clip: contentHeight > height
            keyNavigationWraps: true

            // next to the items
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
