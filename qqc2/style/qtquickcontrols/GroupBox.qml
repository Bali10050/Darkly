/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.GroupBox {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding,
                            implicitLabelWidth + 2 * Impl.Metrics.Frame_FrameWidth)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)

    spacing: Impl.Metrics.GroupBox_TitleMarginWidth
    padding: Impl.Metrics.Frame_FrameWidth + Impl.Metrics.Layout_ChildMarginWidth
    // the title has the same margin on both sides
    topPadding: padding + (implicitLabelWidth > 0 ? (label === titleLabel ? titleLabel.height : implicitLabelHeight) + 2 * spacing : 0)

    label: Impl.ControlLabel {
        id: titleLabel

        x: Math.floor((control.width - width) / 2)
        y: Impl.Metrics.Frame_FrameWidth + control.spacing
        width: Math.min(Math.ceil(implicitWidth), control.width - 2 * Impl.Metrics.Frame_FrameWidth)
        height: Impl.StyleOptions.fontHeight(font)

        text: control.title
        font: control.font
        color: control.background?.textColor ?? Kirigami.Theme.textColor
        // QCommonStyle combines the alignments, and the one to the right takes precedence
        horizontalAlignment: control.mirrored ? Text.AlignRight : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Impl.GroupBoxPanel {}
}
