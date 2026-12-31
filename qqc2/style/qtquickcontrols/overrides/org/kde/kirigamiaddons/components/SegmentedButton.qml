// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Templates.SegmentedButton {
// requires: delegate: QQC2.AbstractButton {
// requires: required property T.Action modelData

import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.originals as Originals

/**
 * Looks like the buttons of a toolbar
 */
Originals.SegmentedButton {
    spacing: Kirigami.Units.smallSpacing

    delegate: QQC2.ToolButton {
        required property int index
        required property T.Action modelData

        focus: index === 0
        action: modelData
        display: (modelData as Kirigami.Action)?.displayHint & Kirigami.DisplayHint.IconOnly
            ? T.AbstractButton.IconOnly : T.AbstractButton.TextBesideIcon
    }
}
