// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: property alias loopIndicator: loopIndicator
// requires: handle: Item { visible: false }
// requires: id: progressBarBG
// requires: width: slider.position * parent.width
// requires: id: progressBarToolTip
// requires: required property double startTime

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The original is a large rectangle, and all positions in it are relative to its width. Now it looks like Slider.qml, and the center of the
 * handle is at these positions. This is why there has to be space for one half of it on both sides
 */
Originals.HProgressBar {
    id: root

    readonly property T.Slider __slider: children.find(child => child instanceof T.Slider) ?? null
    readonly property int __handleSpace: Impl.Metrics.Slider_ControlThickness / 2

    readonly property Impl.SliderHandle __handle: Impl.SliderHandle {
        control: root.__slider
        visualPosition: root.__slider.visualPosition
    }
    readonly property Impl.SliderBackground __panel: Impl.SliderBackground {
        parent: root.__slider
        anchors.fill: parent
        control: root.__slider
        // in front of the background, which has the parts that are already loaded
        z: -0.5
    }

    // The chapters are tickmarks, below of the groove
    function __updateChapters() {
        for (const mark of __slider.children) {
            if (mark instanceof Rectangle && mark.startTime !== undefined) {
                mark.z = -0.75;
                mark.width = 1;
                mark.height = Impl.Metrics.Slider_TickLength;
                mark.y = Qt.binding(() => (__slider.height + Impl.Metrics.Slider_GrooveThickness) / 2 + Impl.Metrics.Slider_TickMarginWidth);
                mark.color = Qt.binding(() => mark.startTime <= __slider.value
                    ? __slider.Kirigami.Theme.highlightColor : Qt.alpha(__slider.Kirigami.Theme.textColor, 0.3));
            }
        }
    }

    Connections {
        target: root.__slider
        function onChildrenChanged() {
            // they do not have their properties yet
            Qt.callLater(root.__updateChapters);
        }
    }

    Component.onCompleted: {
        const bar = __slider.background as Rectangle;
        bar.color = "transparent";
        bar.children.find(child => child instanceof Rectangle && child.z === 0).visible = false;

        __slider.handle = __handle;
        __slider.leftPadding = -__handleSpace;
        __slider.rightPadding = -__handleSpace;
        __slider.Layout.leftMargin = __handleSpace;
        __slider.Layout.rightMargin = __handleSpace;

        // It is a line until the end of the loop has been set. The original is only visible on something bright
        loopIndicator.color = Qt.binding(() => loopIndicator.endPosition < 0
            ? __slider.Kirigami.Theme.textColor : Qt.alpha(__slider.Kirigami.Theme.highlightColor, 0.3));
        loopIndicator.radius = Qt.binding(() => loopIndicator.endPosition < 0 ? 0 : Impl.Metrics.Slider_GrooveThickness);
    }
}
