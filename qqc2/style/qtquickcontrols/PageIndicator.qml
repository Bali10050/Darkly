/* SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
 * SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import org.kde.darkly.impl as Impl

T.PageIndicator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    padding: Kirigami.Units.smallSpacing
    spacing: Kirigami.Units.smallSpacing

    // there is no such widget, these are the colors of all grooves
    delegate: Impl.StandardRectangle {
        required property int index
        readonly property bool isCurrent: index === control.currentIndex

        implicitWidth: Kirigami.Units.largeSpacing
        implicitHeight: implicitWidth

        radius: height / 2
        color: isCurrent && enabled ? Kirigami.Theme.highlightColor : Kirigami.Theme.textColor
        opacity: isCurrent ? 1 : control.pressed ? 0.5 : 0.3
    }

    contentItem: Row {
        spacing: control.spacing

        Repeater {
            model: control.count
            delegate: control.delegate
        }
    }
}
