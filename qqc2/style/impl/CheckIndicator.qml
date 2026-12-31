/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

Impl.CheckBoxIndicator {
    id: root

    property T.AbstractButton control: root.parent
    readonly property bool controlHasContent: control.contentItem !== null && control.contentItem.width > 0

    visible: control.checkable

    x: {
        if (!controlHasContent) {
            return control.leftPadding + Math.floor((control.availableWidth - width) / 2)
        }
        return mirrored ? control.width - width - control.rightPadding : control.leftPadding
    }
    y: control.topPadding + Math.floor((control.availableHeight - height) / 2)

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    checkState: control.checkState
    bounds: control
    hovered: control.hovered
    sunken: control.down
    mirrored: control.mirrored
}
