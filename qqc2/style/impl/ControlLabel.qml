// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

import QtQuick
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * Text of a control
 */
Impl.LabelItem {
    id: root

    Text {
        // the alignment is already the one that is visible
        LayoutMirroring.enabled: false

        y: root.textY
        width: root.width
        height: implicitHeight
        visible: !root.painted

        text: root.painted ? "" : root.text
        font: root.font
        color: root.color
        linkColor: Kirigami.Theme.linkColor
        horizontalAlignment: root.horizontalAlignment
        elide: root.wrapped ? Text.ElideNone : Text.ElideRight
        wrapMode: root.wrapped ? Text.Wrap : Text.NoWrap
        renderType: Impl.StyleOptions.textRenderType

        // at fractional scale factors, the distances between the letters depend on the part of a pixel at which the text starts
        leftPadding: aligner.offset.x
        rightPadding: -aligner.offset.x
        transform: Translate {
            x: aligner.translation.x
            y: 1 / 512
        }

        Impl.TextAligner {
            id: aligner
        }
    }
}
