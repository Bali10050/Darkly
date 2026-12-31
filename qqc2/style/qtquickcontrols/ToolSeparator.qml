/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ToolSeparator {
    id: control

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding)

    hoverEnabled: false
    focusPolicy: Qt.NoFocus

    readonly property bool __isInToolBar: {
        for (let item = parent; item; item = item.parent) {
            if (item instanceof T.ToolBar) {
                return true;
            }
        }
        return false;
    }

    // the height of a button with an icon of the usual size, see ToolBar
    readonly property int __length: Impl.StyleOptions.toolBarIconSize + 2 * Impl.Metrics.ToolButton_MarginWidth

    contentItem: Impl.SeparatorItem {
        implicitWidth: control.vertical ? Impl.Metrics.ToolBar_SeparatorWidth : control.__length
        implicitHeight: control.vertical ? control.__length : Impl.Metrics.ToolBar_SeparatorWidth
        vertical: control.vertical
        // The space between the buttons is always there. The setting is only for toolbars, applications use it for other lines as well
        visible: Impl.StyleOptions.toolBarItemSeparators || !control.__isInToolBar
    }
}
