/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

Impl.ItemViewPanel {
    id: root
    property T.ItemDelegate control: root.parent

    // an item of a list without a frame, these have the same height with and without an icon
    property bool sidePanel: false
    implicitHeight: sidePanel ? control.icon.height + control.topPadding - control.topInset + control.bottomPadding - control.bottomInset : 0

    readonly property bool useAlternatingColors: {
        const table = control.TableView.view;
        // the items of a side bar never have alternating colors, not even if they are in a tree with a single column
        const isSideTree = table?.columns === 1 && table.parent?.__hasFrame === false;
        if (table?.alternatingRows && !isSideTree && row % 2) {
            return true
        } else if ((control.Kirigami.StyleHints?.useAlternateBackgroundColor || control.Kirigami.Theme.useAlternateBackgroundColor) && index % 2) {
            return true
        }
        return false
    }

    // Workaround for QTBUG-113304
    readonly property bool reallyFocus: control.visualFocus || (control.activeFocus && control.focusReason === Qt.OtherFocusReason)

    readonly property Item view: control.ListView.view ?? control.GridView.view ?? control.TableView.view ?? control.PathView.view

    popup: view?.__isInComboBox ?? false

    selected: control.highlighted || control.down
    hovered: control.hovered
    focused: reallyFocus
    alternate: useAlternatingColors
    mirrored: control.mirrored

    // the cells of a selected row are connected
    roundedLeft: !control.TableView.view || column === 0
    roundedRight: !control.TableView.view || column === control.TableView.view.columns - 1

    // There is only something else behind of the item while it is swiped. It must not have a background otherwise, this one would be visible as
    // a rectangle inside of rounded frames
    opaque: ((control as T.SwipeDelegate)?.swipe.position ?? 0) !== 0

    // the background of a row does not have any margins
    leftRowMargin: control.leftInset
    rightRowMargin: control.rightInset
    topRowMargin: control.topInset
    bottomRowMargin: control.bottomInset
}
