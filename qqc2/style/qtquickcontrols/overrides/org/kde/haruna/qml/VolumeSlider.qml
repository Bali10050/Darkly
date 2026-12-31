// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: property alias label: volumeLabel
// requires: handle: Item { visible: false }
// requires: background: Rectangle {
// requires: anchors.centerIn: root

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The original is a large rectangle, with the number in front of it. Now it looks like Slider.qml, and the number is beside of it
 */
Originals.VolumeSlider {
    id: root

    // it is shorter in small windows
    readonly property bool __isSmall: Layout.preferredWidth > 0 && Layout.preferredWidth < implicitWidth
    readonly property real __labelSpace: __isSmall ? 0 : Math.ceil(metrics.advanceWidth) + Kirigami.Units.smallSpacing

    Layout.minimumWidth: __isSmall ? -1 : implicitWidth + __labelSpace

    // no tickmarks, the original does not have them either
    Kirigami.StyleHints.tickMarkStepSize: -1

    leftPadding: mirrored ? __labelSpace : 0
    rightPadding: mirrored ? 0 : __labelSpace

    handle: Impl.SliderHandle {
        control: root
        visualPosition: root.visualPosition
    }
    background: Impl.SliderBackground {
        control: root
    }

    TextMetrics {
        id: metrics
        font: root.label.font
        text: "100"
    }

    Component.onCompleted: {
        label.anchors.centerIn = undefined;
        label.x = Qt.binding(() => mirrored ? __labelSpace - Kirigami.Units.smallSpacing - label.width : width - __labelSpace + Kirigami.Units.smallSpacing);
        label.y = Qt.binding(() => Math.round((height - label.height) / 2));
        label.visible = Qt.binding(() => !__isSmall);
        label.text = Qt.binding(() => Math.round(value));
        // it is not on top of something bright anymore
        label.color = Qt.binding(() => Kirigami.Theme.textColor);
        label.layer.enabled = false;
    }
}
