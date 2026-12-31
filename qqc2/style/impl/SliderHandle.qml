// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL

import QtQuick
import QtQuick.Templates as T

import "." as Impl

/**
 * Invisible handle of a slider, it is painted by the SliderPanel in the background
 */
Item {
    id: root

    required property T.Control control
    required property real visualPosition

    implicitWidth: Impl.Metrics.Slider_ControlThickness
    implicitHeight: Impl.Metrics.Slider_ControlThickness

    x: control.leftPadding + (control.horizontal ? visualPosition * (control.availableWidth - width) : (control.availableWidth - width) / 2)
    y: control.topPadding + (control.horizontal ? (control.availableHeight - height) / 2 : visualPosition * (control.availableHeight - height))
}
