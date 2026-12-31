/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.DoubleSpinBox {
    id: control

    // There are no margins if there is not enough space for them. The implicit size does not depend on this
    property bool __hasMargins: true
    readonly property int __missingMargin: __hasMargins ? 0 : Impl.Metrics.SpinBox_FrameWidth

    function __updateMargins() {
        __hasMargins = height <= 0 || Math.round(height) >= Impl.StyleOptions.fontHeight(font) + 2 * Impl.Metrics.SpinBox_FrameWidth;
    }
    onHeightChanged: Qt.callLater(__updateMargins)
    onFontChanged: Qt.callLater(__updateMargins)

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            // see QAbstractSpinBox::sizeHint and Style::spinBoxSizeFromContents, there is some space next to the arrows
                            implicitContentWidth + leftPadding + rightPadding + __missingMargin + Impl.Metrics.SpinBox_FrameWidth - 4)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             // the text also has a vertical margin
                             implicitContentHeight + 2 + topPadding + bottomPadding + 2 * __missingMargin + Impl.Metrics.Frame_FrameWidth,
                             up.implicitIndicatorHeight + down.implicitIndicatorHeight)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    hoverEnabled: Qt.styleHints.useHoverEffects

    // see PaintedItem::onView
    readonly property bool __isOnView: parent !== null && parent.Kirigami.Theme.colorSet === Kirigami.Theme.View

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: !Boolean(background)

    editable: true
    inputMethodHints: Qt.ImhFormattedNumbersOnly
    wheelEnabled: true

    // the text of a QSpinBox has a small margin
    padding: Impl.Metrics.SpinBox_FrameWidth - __missingMargin
    horizontalPadding: padding + 2
    leftPadding: mirrored ? Impl.Metrics.SpinBox_ArrowButtonWidth + 2 : horizontalPadding
    rightPadding: mirrored ? horizontalPadding : Impl.Metrics.SpinBox_ArrowButtonWidth + 2

    validator: DoubleValidator {
        locale: control.locale.name
        bottom: Math.min(control.from, control.to)
        top: Math.max(control.from, control.to)
        decimals: control.decimals
        notation: DoubleValidator.StandardNotation
    }

    // The arrows are painted by the background. They are on top of each other, at the end of the control
    readonly property rect __upRect: background?.upRect
        ?? Qt.rect(mirrored ? 0 : width - Impl.Metrics.SpinBox_ArrowButtonWidth, 0, Impl.Metrics.SpinBox_ArrowButtonWidth, height / 2)
    readonly property rect __downRect: background?.downRect
        ?? Qt.rect(__upRect.x, height / 2, __upRect.width, height / 2)

    up.indicator: Item {
        x: control.__upRect.x
        y: control.__upRect.y
        width: control.__upRect.width
        height: control.__upRect.height
        implicitWidth: Impl.Metrics.SpinBox_ArrowButtonWidth
        implicitHeight: Impl.Metrics.SpinBox_ArrowButtonWidth / 2
    }

    down.indicator: Item {
        x: control.__downRect.x
        y: control.__downRect.y
        width: control.__downRect.width
        height: control.__downRect.height
        implicitWidth: Impl.Metrics.SpinBox_ArrowButtonWidth
        implicitHeight: Impl.Metrics.SpinBox_ArrowButtonWidth / 2
    }

    /* NOTE: There is a flaw in QQC2 SpinBox with how focus is handled.
     * Unless you make the TextInput unfocusable (not what you want),
     * you can't detect whether or not a spinbox has activeFocus or visualFocus.
     * This is because the TextInput takes the focus.
     * In order to detect if a SpinBox is focused, you must trust that the
     * contentItem will be the part that takes the focus.
     */
    contentItem: Controls.TextField {
        // the cursor needs two pixels
        implicitWidth: Math.max(Math.ceil(contentWidth), Math.round(valueWidth.advanceWidth) + 2)
        palette: control.palette
        padding: 0

        text: control.displayText
        font: control.font
        color: Kirigami.Theme.textColor
        selectionColor: Kirigami.Theme.highlightColor
        selectedTextColor: Kirigami.Theme.highlightedTextColor
        verticalAlignment: Qt.AlignVCenter
        readOnly: !control.editable
        validator: control.validator
        inputMethodHints: control.inputMethodHints
        selectByMouse: true // Should this be disabled for mobile?
        // the cursor is the one of the arrows otherwise
        hoverEnabled: false
        background: null

        // Since the contentItem receives focus (we make them editable by default),
        // the screen reader reads its Accessible properties instead of the SpinBox's
        Accessible.name: control.Accessible.name
        Accessible.description: control.Accessible.description
    }

    // the size does not depend on the current value
    TextMetrics {
        id: valueWidth
        font: control.font
        text: {
            const first = String(control.textFromValue(control.from, control.decimals, control.locale));
            const last = String(control.textFromValue(control.to, control.decimals, control.locale));
            // there is no reason to be wide enough for all numbers
            return (first.length > last.length ? first : last).slice(0, 18) + " ";
        }
    }

    background: Impl.SpinBoxPanel {
        onView: control.__isOnView
        font: control.font
        hovered: control.hovered
        focused: control.activeFocus || (control.contentItem?.__hasContextMenu ?? false)
        mirrored: control.mirrored
        upHovered: control.up.hovered
        downHovered: control.down.hovered
        upEnabled: control.up.indicator?.enabled ?? true
        downEnabled: control.down.indicator?.enabled ?? true
    }
}
