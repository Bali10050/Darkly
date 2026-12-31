// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Private.Helper.styleName === 'org.kde.desktop'

import QtQuick
import org.kde.darkly.originals as Originals

/**
 * The original hides this page of the settings if the style has any other name than org.kde.desktop
 */
Originals.SpellcheckingConfigurationModule {
    visible: true
}
