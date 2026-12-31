/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Window
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ToolTip {
    id: control

    // plain text is only wrapped if there is not enough space, same as in QToolTip
    readonly property int __maximumWidth: {
        const windowWidth = parent?.Window.width ?? 0;
        const maximum = Impl.StyleOptions.toolTipWidth(text, font);
        return windowWidth > 0 ? Math.max(1, Math.min(maximum, windowWidth - leftPadding - rightPadding)) : maximum;
    }

    // see QTipLabel::updateSize
    contentWidth: contentItem === label ? Math.min(Math.ceil(naturalText.implicitWidth) + 1, __maximumWidth) : implicitContentWidth

    Kirigami.Theme.colorSet: Kirigami.Theme.Tooltip
    Kirigami.Theme.inherit: false

    x: parent ? Math.round((parent.width - implicitWidth) / 2) : 0
    y: -implicitHeight - Kirigami.Units.smallSpacing
    // Always show the tooltip on top of everything else
    z: 999

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)

    // only the compositor can blur what is behind of it
    popupType: Impl.StyleOptions.translucentToolTips && __window.available ? T.Popup.Window : T.Popup.Item
    font: Impl.StyleOptions.toolTipFont

    // distance to the sides of the window, there is enough space for most of the shadow
    margins: 6

    // see the constructor of QTipLabel, the text has an additional indent
    padding: Impl.Metrics.ToolTip_FrameWidth + 1
    leftPadding: padding + (mirrored ? 0 : 1)
    rightPadding: padding + (mirrored ? 1 : 0)

    closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent

    delay: Kirigami.Units.toolTipDelay

    readonly property Impl.PopupWindow __window: Impl.PopupWindow {
        popup: control
    }

    // the compositor has its own animation for windows
    enter: popupType === T.Popup.Window ? null : __enter
    exit: popupType === T.Popup.Window ? null : __exit

    readonly property Transition __enter: Transition {
        OpacityAnimator {
            from: 0
            to: 1
            easing.type: Easing.OutCubic
            duration: Kirigami.Units.shortDuration
        }
    }

    readonly property Transition __exit: Transition {
        OpacityAnimator {
            from: 1
            to: 0
            easing.type: Easing.InCubic
            duration: Kirigami.Units.shortDuration
        }
    }

    contentItem: Controls.Label {
        id: label

        // items do not inherit the colors of popups
        Kirigami.Theme.colorSet: control.Kirigami.Theme.colorSet
        Kirigami.Theme.inherit: false

        text: control.text
        font: control.font
        horizontalAlignment: Text.AlignLeft
        wrapMode: Text.WordWrap

        // The text always starts at the same part of a pixel, which has an effect on the distances between the letters. The vertical
        // position is the one of all labels, this is added to their transformation
        leftPadding: textAligner.offset.x
        rightPadding: -textAligner.offset.x
        transform: Translate {
            x: textAligner.translation.x
        }

        Impl.TextAligner {
            id: textAligner
        }

        Text {
            id: naturalText
            visible: false
            text: control.text
            font: control.font
            renderType: label.renderType
        }
    }

    background: Impl.PopupBackground {
        type: Impl.PopupPanel.ToolTip
        popup: true
    }

    T.Overlay.modal: Impl.OverlayModalBackground {}
    T.Overlay.modeless: Impl.OverlayDimBackground {}
}
