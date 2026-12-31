/* SPDX-FileCopyrightText: 2024 The Darkly contributors
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

/**
 * The size of a list item. It depends on its icon, its font, and on the place where it is:
 *
 * Lists with a frame have the same items as QListView, see QCommonStylePrivate::viewItemLayout and Style::itemViewItemSizeFromContents.
 * They are higher in comboboxes, see ComboBoxItemDelegate.
 * Everything else looks like the side bar of Dolphin, see KFilePlacesViewDelegate. If the text is below the icon, it looks like the list of
 * pages in its settings, see KPageListViewDelegate.
 */
QtObject {
    id: root

    required property T.AbstractButton control

    property ListView view: control.ListView.view
    readonly property bool isInComboBox: view?.__isInComboBox ?? false
    // a column of items that is not a view, for example in the previews of color schemes
    readonly property bool isInPlainFrame: !view && isColumn(control.parent)
        && (control.parent.parent instanceof T.Frame || control.parent.parent?.parent instanceof T.Frame)
    // a side bar can also have a tree instead of a list
    readonly property bool isInSideTree: {
        const tree = control.TableView.view as TreeView;
        return tree !== null && tree.columns === 1 && tree.parent?.__hasFrame === false;
    }
    readonly property bool isInFrame: isInComboBox || isInPlainFrame
        || (view?.parent?.__hasFrame ?? (control.TableView.view !== null && !isInSideTree))

    // whether the items are higher than the ones of a QListView
    readonly property bool isHigh: isInComboBox || isInPlainFrame

    readonly property bool isUnderIcon: control.display === T.AbstractButton.TextUnderIcon

    readonly property int padding: {
        if (Kirigami.Settings.tabletMode) {
            return Kirigami.Units.largeSpacing;
        }
        return isInFrame ? Impl.Metrics.ItemView_ItemMarginWidth : Impl.Metrics.SidePanel_ItemMarginWidth;
    }
    // the icon is in the middle of a list item, and a bit further down if the text is below
    readonly property int iconOffset: isUnderIcon ? 1 : 0
    readonly property int spacing: {
        if (isUnderIcon) {
            return Impl.Metrics.PageList_ItemSpacing;
        }
        return isInFrame ? 2 * Impl.Metrics.ItemView_ItemMarginWidth : Impl.Metrics.SidePanel_ItemMarginWidth;
    }
    readonly property int iconSize: {
        if (isUnderIcon) {
            return Math.max(Impl.StyleOptions.toolBarIconSize, Kirigami.Units.iconSizes.medium);
        }
        const smallSize = Impl.StyleOptions.smallIconSize;
        return isInFrame ? smallSize : Math.max(smallSize, Kirigami.Units.iconSizes.smallMedium);
    }

    // The icons of a QListView do not touch each other, and the padding in a side bar is only the one of the icon
    readonly property int extraHeight: {
        if (isUnderIcon) {
            return 0;
        }
        if (isInFrame) {
            return !isInComboBox && control.contentItem?.hasIcon ? 2 : 0;
        }
        return control.contentItem instanceof Impl.IconLabelLayout
            ? 2 * (Impl.Metrics.ItemView_ItemMarginWidth - Impl.Metrics.SidePanel_ItemMarginWidth) : 0;
    }

    // the indicator is in front of the icon, and above of it if the text is below
    readonly property real indicatorSpace: control.checkable && control.implicitIndicatorWidth > 0 && !isUnderIcon
        ? control.implicitIndicatorWidth + control.spacing : 0

    function indicatorX(width: real): real {
        const x = control.horizontalPadding + (control.mirrored ? rightMargin : leftMargin);
        return control.mirrored ? control.width - x - width : x;
    }

    function indicatorY(height: real): real {
        return control.topPadding + (isUnderIcon ? 0 : Math.floor((control.availableHeight - height) / 2));
    }

    function isColumn(item: Item): bool {
        return item instanceof ColumnLayout || item instanceof Column;
    }

    // Whether the next item of the column into this direction is one of the list as well, and not something else like a separator
    function hasNeighbor(direction: int): bool {
        const siblings = Array.from(control.parent.visibleChildren).filter(item => !(item instanceof Repeater));
        const index = siblings.indexOf(control);
        return index >= 0 && siblings[index + direction] instanceof T.AbstractButton;
    }

    // Space around of all items. In Dolphin, there is only some at the sides, because the toolbar above has the same color
    readonly property int sideMargin: isInFrame || control.GridView.view ? 0 : Impl.StyleOptions.sidePanelMargin

    // The scrollbar already has a margin of its own. As in Dolphin, there is no other one between it and the items
    readonly property bool isNextToScrollBar: {
        if (sideMargin === 0) {
            return false;
        }
        let scrollView = view?.parent ?? control.parent;
        while (scrollView && scrollView.__verticalScrollBarWidth === undefined) {
            // the items of a drawer are in a column inside of other ones, and the ones of a tree do not have a ListView
            scrollView = view ? null : scrollView.parent;
        }
        if (!scrollView || scrollView.__verticalScrollBarWidth === 0) {
            return false;
        }
        if (view) {
            return (control.mirrored ? view.leftMargin : view.rightMargin) === 0;
        }
        // the width of the item itself can depend on its margins
        return isInSideTree || (control.parent?.width ?? 0) >= Math.floor(scrollView.availableWidth);
    }
    readonly property int leftMargin: isNextToScrollBar && control.mirrored ? 0 : sideMargin
    readonly property int rightMargin: isNextToScrollBar && !control.mirrored ? 0 : sideMargin
    readonly property bool isInColumn: view ? view.orientation === Qt.Vertical : isColumn(control.parent)
    readonly property int topMargin: {
        if (sideMargin === 0 || !isInColumn) {
            return 0;
        }
        if (!view) {
            // A Repeater only moves its new items to the right place after they have been added. There is no signal for that, but the
            // geometry of the items is changed by it
            const isPlaced = control.y >= 0 && control.width >= 0;
            // the items of the drawers of Kirigami have a column of their own, in the column of all items
            const isFirst = isPlaced && !hasNeighbor(-1) && (control.parent.y === 0 || !isColumn(control.parent.parent));
            return isFirst ? Math.max(0, sideMargin - control.Layout.topMargin) : 0;
        }
        // There can be a header above, but it can also be empty. This must not read anything from the "section" group of the view: it would
        // be created by that, and the view would ask its model for the sections of all items, even if there are none. Not all models can
        // handle this
        const isFirst = view.headerItem === control || (typeof index !== "undefined" && index === 0 && control.y <= view.originY);
        return isFirst ? Math.max(0, sideMargin - view.topMargin - view.Layout.topMargin) : 0;
    }
    readonly property int bottomMargin: {
        if (sideMargin === 0 || !isInColumn) {
            return 0;
        }
        if (!view) {
            const isPlaced = control.y >= 0 && control.width >= 0;
            const isLast = isPlaced && !hasNeighbor(1) && !isColumn(control.parent.parent);
            return isLast ? Math.max(0, sideMargin - control.Layout.bottomMargin) : 0;
        }
        const isLast = view.footerItem === control || (typeof index !== "undefined" && index === view.count - 1 && !view.footerItem);
        return isLast ? Math.max(0, sideMargin - view.bottomMargin - view.Layout.bottomMargin) : 0;
    }
}
