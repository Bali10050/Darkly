/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.darkly.impl as Impl

T.TabBar {
    id: control

    readonly property bool __isFooter: control.position === T.TabBar.Footer

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             contentHeight + topPadding + bottomPadding)

    font: Impl.StyleOptions.tabBarFont

    spacing: 0
    padding: 0

    contentItem: ListView {
        model: control.contentModel
        currentIndex: control.currentIndex

        // the tabs fill the available width, unless they have a size of their own
        leftMargin: Impl.StyleOptions.centeredTabs ? Math.max(0, Math.floor((width - contentWidth) / 2)) : 0

        spacing: control.spacing
        orientation: ListView.Horizontal
        boundsBehavior: Flickable.StopAtBounds
        flickableDirection: Flickable.AutoFlickIfNeeded
        snapMode: ListView.SnapToItem
        // there are no animations for tabs
        highlightMoveDuration: 0
        highlightResizeDuration: 0
    }

    background: Impl.BarPanel {
        type: Impl.BarPanel.TabBar
        atBottom: control.__isFooter
    }
}
