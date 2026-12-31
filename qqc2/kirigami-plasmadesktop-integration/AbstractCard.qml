/*
 *  SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kirigami.templates as KT
import org.kde.darkly.impl as Impl

/**
 * A card looks like the main area of Dolphin
 */
KT.AbstractCard {
    id: root

    // Contents without any margin cover the corners. System Monitor paints the border on top of them in this case, but there is none here
    readonly property bool __isCovered: children.some(child => child instanceof Rectangle && child.visible && child.radius > 0
                                                      && child.color.a === 0 && child.width === width && child.height === height)

    Impl.FrameCornerMask {
        anchors.fill: parent
        z: 1
        visible: root.__isCovered
        color: root.parent?.Kirigami.Theme.backgroundColor ?? "transparent"
    }

    background: Impl.FramePanel {
        id: frame

        // Card expects a Rectangle
        readonly property real radius: Kirigami.Units.cornerRadius
        readonly property QtObject border: QtObject {
            readonly property int width: 0
        }

        readonly property real __highlightOpacity: {
            if (root.checked || (root.showClickFeedback && (root.down || root.highlighted))) {
                return 0.3;
            }
            return root.hoverEnabled && root.hovered ? 0.1 : 0;
        }

        filled: true

        Rectangle {
            anchors.fill: parent
            radius: frame.radius
            color: Kirigami.Theme.highlightColor
            opacity: frame.__highlightOpacity

            Behavior on opacity {
                NumberAnimation {
                    duration: Kirigami.Units.shortDuration
                }
            }
        }
    }
}
