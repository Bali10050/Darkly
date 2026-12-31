/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ScrollIndicator {
    id: control

    // content may be loaded after this component, ensure it always stays above content
    // inline with qqc2-desktop-style behaviour
    z: 9999

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    visible: control.size < 1
    minimumSize: Math.min(1, Impl.Metrics.ScrollBar_MinSliderHeight / Math.max(1, horizontal ? availableWidth : availableHeight))

    contentItem: Impl.ScrollBarPanel {
        implicitWidth: Impl.Metrics.ScrollBar_SliderWidth
        implicitHeight: Impl.Metrics.ScrollBar_SliderWidth
        horizontal: control.horizontal
        position: control.position
        size: control.size
    }
}
