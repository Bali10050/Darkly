/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.MenuSeparator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)
    // see MenuItem
    height: visible || !(parent?.visible ?? false) ? undefined : 0

    hoverEnabled: false
    focusPolicy: Qt.NoFocus

    horizontalPadding: 2 * Impl.Metrics.MenuItem_MarginWidth
    verticalPadding: Impl.Metrics.MenuItem_MarginHeight + Impl.StyleOptions.menuItemHeight

    contentItem: Impl.SeparatorItem {
        popup: true
    }
}
