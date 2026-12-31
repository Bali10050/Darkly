/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick
import org.kde.darkly.impl as Impl

QtObject {
    // Label of a control, with the kind of mnemonic that has been chosen in the settings of the style
    function of(data: QtObject): string {
        switch (Impl.StyleOptions.mnemonicsMode) {
        case Impl.StyleOptions.MnemonicsNever:
            return data.plainTextLabel;
        case Impl.StyleOptions.MnemonicsAlways:
            return Impl.StyleOptions.underlinedMnemonic(data.mnemonicLabel);
        default:
            return data.richTextLabel;
        }
    }
}
