// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: QQC2.RadioButton {
// requires: contentItem: ColumnLayout {
// requires: Kirigami.ShadowedRectangle {
// requires: property bool thin

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.originals as Originals

/**
 * A preview of the messages. The original fills the selected one with the accent color, so that not everything can be read, and it is not
 * high enough for its contents
 */
Originals.ThemeRadioButton {
    id: control

    readonly property Kirigami.ShadowedRectangle __preview: contentItem.children.find(child => child instanceof Kirigami.ShadowedRectangle) ?? null

    Binding {
        target: control.__preview
        property: "implicitHeight"
        value: Math.round(Kirigami.Units.gridUnit * (control.thin ? 6 : 7.5))
    }
    Binding {
        target: control.__preview
        property: "color"
        value: control.__preview?.Kirigami.Theme.backgroundColor
    }
    Binding {
        target: control.__preview?.border ?? null
        property: "color"
        value: control.checked || control.visualFocus ? Kirigami.Theme.highlightColor : Qt.alpha(Kirigami.Theme.highlightColor, 0.5)
    }
    Binding {
        target: control.__preview?.border ?? null
        property: "width"
        value: control.checked || control.hovered || control.visualFocus ? 2 : 0
    }
}
