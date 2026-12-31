/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.Slider {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitHandleWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitHandleHeight + topPadding + bottomPadding)

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    hoverEnabled: Qt.styleHints.useHoverEffects

    padding: Kirigami.Settings.tabletMode ? Kirigami.Units.mediumSpacing : 0

    // It is painted by the background, because the groove must not be visible through a translucent one
    handle: Impl.SliderHandle {
        control: control
        visualPosition: control.visualPosition
    }

    background: Impl.SliderBackground {
        control: control
    }
}
