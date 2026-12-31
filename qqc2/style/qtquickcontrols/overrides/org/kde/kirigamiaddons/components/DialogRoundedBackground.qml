// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Kirigami.ShadowedRectangle {

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * Same as the background of Dialog.qml
 */
Originals.DialogRoundedBackground {
    color: "transparent"
    border.color: "transparent"
    shadow.size: 0

    Impl.PopupBackground {
        anchors.fill: parent
        type: Impl.PopupPanel.Dialog
    }
}
