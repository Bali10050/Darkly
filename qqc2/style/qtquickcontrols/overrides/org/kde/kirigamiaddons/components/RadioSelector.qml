// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Templates.RadioSelector {
// requires: Primitives.ShadowedRectangle {
// requires: id: marker

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.originals as Originals

/**
 * The marker has the accent color, like everything else that is selected
 */
Originals.RadioSelector {
    id: control

    readonly property Kirigami.ShadowedRectangle __marker: children.find(child => child instanceof Kirigami.ShadowedRectangle) ?? null

    Binding {
        target: control.__marker
        property: "color"
        value: Kirigami.Theme.highlightColor
    }
    Binding {
        target: control.__marker?.border ?? null
        property: "width"
        value: 0
    }
    Binding {
        target: control.__marker?.shadow ?? null
        property: "size"
        value: 0
    }
}
