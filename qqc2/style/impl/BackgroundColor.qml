/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma Singleton

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

QtObject {
    // Color of the selected row or of the rectangle that is behind a control, transparent if there is none
    function of(control: Item): color {
        for (let item = control; item; item = item.parent) {
            const background = (item as T.Control)?.background ?? null;
            if (background instanceof Impl.ItemViewPanel) {
                if (background.selected) {
                    return item.Kirigami.Theme.highlightColor;
                }
                continue;
            }
            const rectangle = (background ?? item) as Rectangle;
            if (rectangle && rectangle.color.a > 0.5) {
                return rectangle.color;
            }
        }
        return "transparent";
    }
}
