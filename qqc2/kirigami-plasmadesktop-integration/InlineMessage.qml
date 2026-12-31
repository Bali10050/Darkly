/*
 *  SPDX-FileCopyrightText: 2018 Eike Hein <hein@kde.org>
 *  SPDX-FileCopyrightText: 2018 Marco Martin <mart@kde.org>
 *  SPDX-FileCopyrightText: 2018 Kai Uwe Broulik <kde@privat.broulik.de>
 *  SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.kirigami.templates as KT

/**
 * There is no outline, same as with KMessageWidget in applications that use Darkly. See MessageWidgetBackground
 */
KT.InlineMessage {
    id: root

    leftPadding: messageBackground.anchors.leftMargin + Kirigami.Units.smallSpacing
    topPadding: messageBackground.anchors.topMargin + Kirigami.Units.smallSpacing
    rightPadding: messageBackground.anchors.rightMargin + Kirigami.Units.smallSpacing
    bottomPadding: messageBackground.anchors.bottomMargin + Kirigami.Units.smallSpacing

    // The template only centers the icon if the message is not higher than a line of text, but the buttons are. This is its position if it
    // is aligned to the top otherwise
    readonly property Kirigami.Icon __icon: contentItem.children.find(child => child instanceof Kirigami.Icon) ?? null
    readonly property Kirigami.SelectableLabel __label: contentItem.children.find(child => child instanceof Kirigami.SelectableLabel) ?? null
    // the text is next to the icon, or above of the buttons
    readonly property bool __hasButtonsBelow: contentItem.atBottom ?? false
    readonly property real __textHeight: __hasButtonsBelow ? __label?.implicitHeight ?? 0 : contentItem.height
    readonly property int __iconOffset: __icon ? Math.round((__textHeight - __icon.height) / 2) : 0
    Binding {
        target: root.__icon?.anchors ?? null
        property: "topMargin"
        value: Math.max(0, root.__iconOffset)
    }
    Binding {
        target: root.__label?.anchors ?? null
        property: "topMargin"
        value: root.__hasButtonsBelow ? Math.max(0, -root.__iconOffset) : 0
    }

    background: Item {
        Rectangle {
            id: messageBackground

            readonly property color typeColor: switch (root.type) {
                case Kirigami.MessageType.Positive: return Kirigami.Theme.positiveTextColor;
                case Kirigami.MessageType.Warning: return Kirigami.Theme.neutralTextColor;
                case Kirigami.MessageType.Error: return Kirigami.Theme.negativeTextColor;
                default: return Kirigami.Theme.activeTextColor;
            }

            anchors.fill: parent
            anchors {
                leftMargin: 1
                topMargin: 1
                rightMargin: 1
                bottomMargin: 2
            }

            // it is always opaque
            color: Qt.tint(Qt.alpha(Kirigami.Theme.backgroundColor, 1), Qt.alpha(typeColor, 0.2))
            radius: Kirigami.Units.cornerRadius
        }
    }
}
