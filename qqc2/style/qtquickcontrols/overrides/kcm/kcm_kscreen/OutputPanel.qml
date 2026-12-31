// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: text: i18nc("@action:button", "Calibrate HDR Brightness…")
// requires: onClicked: kcm.startHdrCalibrator(element.name)

import QtQuick
import org.kde.darkly.impl as Impl
import org.kde.darkly.originals as Originals

/**
 * The calibration of HDR is a window of System Settings, but also a program of its own without support for QtWidgets. It uses this style if it
 * is started by the button on this page
 */
Originals.OutputPanel {
    id: root

    Component.onCompleted: Impl.ProgramStyle.addButton(root, i18ndc("kcm_kscreen", "@action:button", "Calibrate HDR Brightness…"))
}
