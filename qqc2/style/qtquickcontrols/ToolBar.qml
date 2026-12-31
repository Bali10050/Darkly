/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ToolBar {
    id: control

    readonly property bool __isHeader: control.position === T.ToolBar.Header
    readonly property bool __isFooter: control.position === T.ToolBar.Footer

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)

    font: Impl.StyleOptions.toolBarFont

    spacing: Kirigami.Units.smallSpacing
    // this includes the separator below of a header or above of a footer
    padding: Kirigami.Units.smallSpacing

    Kirigami.Theme.colorSet: __isHeader ? Kirigami.Theme.Header : Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    background: Impl.BarPanel {
        // enough height for buttons with an icon of the usual size, it does not depend on the font
        implicitHeight: Impl.StyleOptions.toolBarIconSize + 2 * Impl.Metrics.ToolButton_MarginWidth + 2 * Kirigami.Units.smallSpacing
        type: Impl.BarPanel.ToolBar
        separator: control.__isHeader || control.__isFooter
        atBottom: control.__isFooter
    }
}
