// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Kirigami.ScrollablePage {
// requires: background: Rectangle {

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The cards have the color of a view, and the page the one of a window. This is the same as in Dolphin
 */
Originals.FormCardPage {
    background: Impl.BackgroundPanel {
        Kirigami.Theme.colorSet: Kirigami.Theme.Window
        Kirigami.Theme.inherit: false
    }
}
