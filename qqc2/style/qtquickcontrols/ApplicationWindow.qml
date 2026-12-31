/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQml
import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.guiaddons as GuiAddons
import org.kde.darkly.impl as Impl

T.ApplicationWindow {
    id: window

    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    // the theme of a window does not know whether it is active
    color: Impl.StyleOptions.windowColor(windowColors.Kirigami.Theme.backgroundColor)
    // it is inherited by all controls
    font: Impl.StyleOptions.windowFont

    // bars can be translucent, and so can be the background color itself
    background: Impl.WindowBackground {}

    Item {
        id: windowColors
    }

    Item {
        id: headerColor

        Kirigami.Theme.colorSet: Kirigami.Theme.Header
        Kirigami.Theme.inherit: false

        Binding {
            target: GuiAddons.WindowInsetsController
            property: "statusBarBackgroundColor"
            value: Kirigami.Theme.backgroundColor
        }
    }

    Binding {
        target: GuiAddons.WindowInsetsController
        property: "navigationBarBackgroundColor"
        value: window.footer ? window.footer.Kirigami.Theme.backgroundColor : Kirigami.Theme.backgroundColor
    }
}
