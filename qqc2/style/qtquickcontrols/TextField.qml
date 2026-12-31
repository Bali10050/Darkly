/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.TextField {
    id: control

    property bool visualFocus: control.activeFocus && (
        control.focusReason == Qt.TabFocusReason ||
        control.focusReason == Qt.BacktabFocusReason ||
        control.focusReason == Qt.ShortcutFocusReason
    )

    // There is no frame if there is not enough space for it
    property bool __hasFrame: true
    // QtWidgets uses integers for the position of the text
    property real __textOffset: 0
    // This is how much space is missing for the text. QtWidgets paints it at the same position anyway, but Qt Quick would scroll it
    property real __missingHeight: 0

    // see QLineEdit::sizeHint. There can only be more than one line if the text is wrapped
    readonly property bool __hasSingleLine: wrapMode === TextInput.NoWrap || contentHeight < 1.5 * Impl.StyleOptions.fontHeight(font)
    readonly property real __contentHeight: __hasSingleLine ? Math.max(Impl.StyleOptions.fontHeight(font), Impl.StyleOptions.smallIconSize - 2) : contentHeight

    function __updateLayout() {
        const difference = Math.round(height) - Impl.StyleOptions.fontHeight(font);
        __hasFrame = height <= 0 || difference >= 2 * Impl.Metrics.LineEdit_FrameWidth;
        __textOffset = height <= 0 ? 0 : Impl.StyleOptions.lineEditOffset(Math.round(height), displayText + preeditText, font) - (height - contentHeight) / 2;
        __missingHeight = height <= 0 || !__hasSingleLine ? 0 : Math.max(0, contentHeight + 2 * padding - height);
    }
    // not immediately, because the height usually depends on the padding
    onHeightChanged: Qt.callLater(__updateLayout)
    onContentHeightChanged: Qt.callLater(__updateLayout)
    onDisplayTextChanged: Qt.callLater(__updateLayout)
    onFontChanged: Qt.callLater(__updateLayout)

    Impl.TextAligner {
        id: aligner
    }
    renderType: Impl.StyleOptions.textRenderType
    transform: Translate {
        x: aligner.translation.x
        y: aligner.translation.y
    }

    // reading the property creates the background, which has to exist before its size is used
    implicitWidth: (background ? implicitBackgroundWidth + leftInset + rightInset : 0)
                   || Math.ceil(Math.max(contentWidth, placeholder.implicitWidth)) + leftPadding + rightPadding
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             __contentHeight + topPadding + bottomPadding
                             // it does not depend on the current height
                             + __missingHeight + (__hasFrame || !background ? 0 : 2 * Impl.Metrics.LineEdit_FrameWidth))

    // QLineEdit has a small margin around of its text
    padding: (__hasFrame || !background ? Impl.Metrics.LineEdit_FrameWidth : 0) + 1
    topPadding: padding + __textOffset + aligner.offset.y - __missingHeight / 2
    bottomPadding: padding - __textOffset - aligner.offset.y - __missingHeight / 2
    leftPadding: padding + (background ? 1 : 0) + aligner.offset.x
    rightPadding: padding + (background ? 1 : 0) - aligner.offset.x + __endMargin

    // This is where the text of a QLineEdit ends if it is aligned to the right, which is the default for some languages
    readonly property real __endMargin: effectiveHorizontalAlignment === TextInput.AlignRight && wrapMode === TextInput.NoWrap
        ? 2 + Math.round(contentWidth) - contentWidth : 0

    // see PaintedItem::onView
    readonly property bool __isOnView: parent !== null && parent.Kirigami.Theme.colorSet === Kirigami.Theme.View

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: !background || !background.visible

    color: Kirigami.Theme.textColor
    selectionColor: Kirigami.Theme.highlightColor
    selectedTextColor: Kirigami.Theme.highlightedTextColor
    placeholderTextColor: Kirigami.Theme.disabledTextColor
    // the horizontal alignment depends on the direction of the text, same as in QLineEdit
    verticalAlignment: TextInput.AlignVCenter

    selectByMouse: true
    mouseSelectionMode: Kirigami.Settings.tabletMode ?
        TextInput.SelectWords : TextInput.SelectCharacters

    Impl.SelectionBackground {
        target: control
        textAligner: aligner
    }

    cursorDelegate: Impl.CursorDelegate {
        visible: control.activeFocus && !control.readOnly && !control.__hasContextMenu
        target: control
        textAligner: aligner
    }

    Impl.ControlLabel {
        id: placeholder
        x: control.leftPadding - aligner.offset.x
        y: Math.trunc((Math.round(control.height) - height + 1) / 2)
        width: control.width - control.leftPadding - control.rightPadding
        height: Impl.StyleOptions.fontHeight(font)

        text: control.placeholderText
        font: control.font
        color: control.placeholderTextColor
        horizontalAlignment: control.effectiveHorizontalAlignment
        verticalAlignment: control.verticalAlignment
        visible: !control.length && !control.preeditText && (!control.activeFocus || control.horizontalAlignment !== Qt.AlignHCenter)
    }

    background: Impl.LineEditFrame {
        onView: control.__isOnView
        implicitWidth: Kirigami.Units.gridUnit * 11
        focused: control.activeFocus || control.__hasContextMenu
        hovered: control.hovered
        font: control.font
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
        if (event.button === Qt.RightButton) {
            TextContextMenu.openFor(control, event.x, event.y);
        }
    }
    Keys.onMenuPressed: event => {
        if (event.modifiers === Qt.NoModifier) {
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
        if (Kirigami.Settings.tabletMode) {
            forceActiveFocus();
            cursorPosition = positionAt(event.x, event.y);
            selectWord();
            mobileTextActionsToolBar.item.open()
        }
    }
}
