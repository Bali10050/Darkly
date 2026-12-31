/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.TextArea {
    id: control

    // The one of the scroll view is used if there is any, because it is around of the scrollbars as well
    readonly property bool __hasFrame: background !== null && !((parent?.parent?.parent as T.ScrollView)?.background?.visible ?? false)

    // The text is wrapped again if there is less space because of a scrollbar. Qt does not emit any signals if this happens while the size of
    // the contents is changing already
    property int __layoutCount: 0
    readonly property size __contentSize: {
        void(__layoutCount);
        return Qt.size(contentWidth, contentHeight);
    }
    function __updateContentSize(): void {
        ++__layoutCount;
    }
    onWidthChanged: {
        if (wrapMode !== TextEdit.NoWrap) {
            Qt.callLater(__updateContentSize);
        }
    }

    implicitWidth: Math.max(__contentSize.width + leftPadding + rightPadding,
                            __hasFrame ? implicitBackgroundWidth + leftInset + rightInset : 0,
                            placeholder.implicitWidth + leftPadding + rightPadding + 2 * textMargin)
    implicitHeight: Math.max(__contentSize.height + topPadding + bottomPadding,
                             __hasFrame ? implicitBackgroundHeight + topInset + bottomInset : 0,
                             placeholder.implicitHeight + topPadding + bottomPadding + 2 * textMargin)
    property bool visualFocus: control.activeFocus && (
        control.focusReason == Qt.TabFocusReason ||
        control.focusReason == Qt.BacktabFocusReason ||
        control.focusReason == Qt.ShortcutFocusReason
    )

    Impl.TextAligner {
        id: aligner
        multiLine: true
        padding: Qt.point(control.leftPadding + control.textMargin, control.topPadding + control.textMargin)
    }
    renderType: Impl.StyleOptions.textRenderType
    transform: Translate {
        x: aligner.translation.x
        y: aligner.translation.y
    }

    // Margin of the document, same as in QTextEdit. It scrolls together with the text, while nothing is visible above of the padding
    readonly property int __documentMargin: 4
    readonly property bool __isScrollable: background instanceof Impl.FramePanel && !__hasFrame
    textMargin: __isScrollable ? __documentMargin : 0
    padding: __isScrollable ? 0 : __documentMargin

    property real horizontalPadding: padding
    property real verticalPadding: padding

    leftPadding: horizontalPadding + (__hasFrame ? background.leftPadding ?? 0 : 0)
    rightPadding: horizontalPadding + (__hasFrame ? background.rightPadding ?? 0 : 0)
    topPadding: verticalPadding + (__hasFrame ? background.topPadding ?? 0 : 0)
    bottomPadding: verticalPadding + (__hasFrame ? background.bottomPadding ?? 0 : 0)

    // see PaintedItem::onView. This is only for texts that are a part of a form, not for editors
    readonly property bool __isOnView: __hasFrame && parent !== null && !(parent.parent instanceof Flickable)
                                       && parent.Kirigami.Theme.colorSet === Kirigami.Theme.View

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: background == null

    color: Kirigami.Theme.textColor
    selectionColor: Kirigami.Theme.highlightColor
    selectedTextColor: Kirigami.Theme.highlightedTextColor
    placeholderTextColor: Kirigami.Theme.disabledTextColor

    selectByMouse: true
    mouseSelectionMode: Kirigami.Settings.tabletMode ?
        TextEdit.SelectWords : TextEdit.SelectCharacters

    cursorDelegate: Impl.CursorDelegate {
        visible: control.activeFocus && !control.readOnly && !control.__hasContextMenu
        target: control
        textAligner: aligner
    }

    Controls.Label {
        id: placeholder
        anchors {
            fill: parent
            leftMargin: control.leftPadding + control.textMargin
            rightMargin: control.rightPadding + control.textMargin
            topMargin: control.topPadding + control.textMargin
            bottomMargin: control.bottomPadding + control.textMargin
        }

        text: control.placeholderText
        font: control.font
        color: control.placeholderTextColor
        horizontalAlignment: control.horizontalAlignment
        verticalAlignment: control.verticalAlignment
        visible: !control.length && !control.preeditText && (!control.activeFocus || control.horizontalAlignment !== Qt.AlignHCenter)
        elide: Text.ElideRight
        renderType: control.renderType
    }

    background: Impl.FramePanel {
        implicitWidth: Kirigami.Units.gridUnit * 11
        visible: control.__hasFrame
        onView: control.__isOnView
    }

    Impl.CursorHandle {
        id: selectionStartHandle
        target: control
    }

    Impl.CursorHandle {
        id: selectionEndHandle
        target: control
        isSelectionEnd: true
    }

    // it has the focus while it is open
    property bool __hasContextMenu: false
    onPressed: event => {
        if (event.button === Qt.RightButton && selectByMouse) {
            TextContextMenu.openFor(control, event.x, event.y);
        }
    }
    Keys.onMenuPressed: event => {
        if (event.modifiers === Qt.NoModifier && selectByMouse) {
            TextContextMenu.openFor(control, cursorRectangle.right, cursorRectangle.bottom);
        } else {
            event.accepted = false;
        }
    }

    MobileTextActionsToolBar {
        id: mobileTextActionsToolBar
        target: control
    }

    onActiveFocusChanged: {
        if (!activeFocus) {
            mobileTextActionsToolBar.visible = false
        } else if (Kirigami.Settings.tabletMode) {
            mobileTextActionsToolBar.visible = true
        }
    }

    onSelectedTextChanged: {
        if (Kirigami.Settings.tabletMode && selectedText.length > 0) {
            mobileTextActionsToolBar.item.open()
        }
    }

    onPressAndHold: {
        if (Kirigami.Settings.tabletMode && selectByMouse) {
            forceActiveFocus();
            cursorPosition = positionAt(event.x, event.y);
            selectWord();
            mobileTextActionsToolBar.item.open()
        }
    }
}
