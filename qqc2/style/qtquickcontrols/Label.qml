/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.Label {
    id: control

    color: Kirigami.Theme.textColor
    linkColor: Kirigami.Theme.linkColor

    renderType: Impl.StyleOptions.textRenderType

    // Each corner of a letter is rounded to a pixel on its own. With fractional scale factors, they often are exactly in the middle
    // between two of them. Move them a tiny bit, letters would be distorted otherwise
    transform: Translate {
        x: 1 / 512
        y: 1 / 512 + aligner.offset
    }

    Impl.LabelAligner {
        id: aligner
        text: control.text
        textFormat: control.textFormat
        font: control.font
        textBaseline: control.baselineOffset
    }
}
