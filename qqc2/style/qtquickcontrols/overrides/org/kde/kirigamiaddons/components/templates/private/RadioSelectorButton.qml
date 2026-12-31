// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: T.ToolButton {
// requires: required property Templates.RadioSelector selector

import QtQuick
import org.kde.kirigami as Kirigami
import org.kde.darkly.originals as Originals

/**
 * The text has to be readable on top of the marker
 */
Originals.RadioSelectorButton {
    id: control

    Kirigami.Theme.colorSet: checked ? Kirigami.Theme.Selection : parent?.Kirigami.Theme.colorSet ?? Kirigami.Theme.View
    Kirigami.Theme.inherit: !checked
}
