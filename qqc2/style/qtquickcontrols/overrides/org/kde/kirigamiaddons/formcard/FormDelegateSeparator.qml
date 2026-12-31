// SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
// SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
// requires: Kirigami.Separator {
// requires: property Item above
// requires: property Item below
// requires: opacity: 0.5

import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.darkly.originals as Originals

/**
 * A line between two rows of a card. The original is also there if all rows above or below of it are hidden
 */
Originals.FormDelegateSeparator {
    id: root

    // the ones that are created by the card have a name, and they are always between two rows
    readonly property bool __isBetweenRows: objectName !== "" || (__hasRow(-1) && __hasRow(1))

    // Looks for the next visible row into this direction. If there is another separator before it, only the upper one of both is visible
    function __hasRow(direction: int): bool {
        // the rows of a Repeater often have a column of their own, together with their separator
        for (let item = root; __isColumn(item.parent); item = item.parent) {
            const siblings = item.parent.visibleChildren;
            let index = 0;
            while (index < siblings.length && siblings[index] !== item) {
                ++index;
            }
            for (index += direction; index >= 0 && index < siblings.length; index += direction) {
                const sibling = siblings[index];
                if (sibling instanceof Kirigami.Separator) {
                    if (direction < 0) {
                        return false;
                    }
                } else if (sibling.height > 0) {
                    return true;
                }
            }
        }
        return false;
    }

    function __isColumn(item: Item): bool {
        return item instanceof ColumnLayout || item instanceof Column || item instanceof Loader;
    }

    opacity: __isBetweenRows ? 0.5 : 0
}
