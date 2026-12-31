// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * Everything that is visible of a slider, together with its handle
 */
Item {
    id: root

    required property T.Slider control

    implicitWidth: panel.implicitWidth
    implicitHeight: panel.implicitHeight

    Impl.SliderPanel {
        id: panel
        anchors {
            fill: parent
            leftMargin: root.control.leftPadding - root.control.leftInset
            rightMargin: root.control.rightPadding - root.control.rightInset
            topMargin: root.control.topPadding - root.control.topInset
            bottomMargin: root.control.bottomPadding - root.control.bottomInset
        }
        horizontal: root.control.horizontal
        hovered: root.control.hovered
        sunken: root.control.pressed
        focused: root.control.activeFocus
        mirrored: root.control.mirrored
        position: root.control.position
        tickInterval: {
            const range = Math.abs(root.control.to - root.control.from);
            const step = root.control.Kirigami.StyleHints.tickMarkStepSize ?? -1;
            if (range <= 0 || root.control.stepSize <= 0 || step < 0) {
                return 0;
            }
            return (step > 0 ? step : root.control.stepSize) / range;
        }
    }
}
