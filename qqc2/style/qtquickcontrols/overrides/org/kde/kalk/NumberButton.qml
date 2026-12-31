// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Controls.AbstractButton {
// requires: property string display
// requires: property bool special
// requires: property bool down
// requires: property color baseColor
// requires: property color buttonTextColor

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The keys are normal buttons, and the one for the result has the accent color
 */
Originals.NumberButton {
    id: root

    readonly property T.AbstractButton __button: children.find(child => child instanceof T.AbstractButton) ?? null

    readonly property bool __isResult: text === "="

    readonly property Impl.ButtonPanel __background: Impl.ButtonPanel {
        Kirigami.Theme.colorSet: Kirigami.Theme.Button
        Kirigami.Theme.inherit: false
        Kirigami.Theme.focusColor: root.__isResult ? root.baseColor : undefined

        hovered: root.__button?.hovered ?? false
        sunken: (root.__button?.pressed ?? false) || root.down
        focused: root.__isResult || (root.__button?.visualFocus ?? false)
    }

    buttonTextColor: __background.textColor

    Component.onCompleted: {
        if (__button) {
            __button.background = __background;
        }
    }
}
