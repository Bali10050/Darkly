/* SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

/**
 * Same as an item of a QTreeView, see TableViewDelegate for the other columns
 */
T.TreeViewDelegate {
    id: control

    required property int column
    required property int row
    required property var model

    // the lines and arrows are next to the item
    readonly property real __branchWidth: isTreeNode ? leftMargin + (depth + 1) * indentation : 0

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + (contentItem?.hasIcon ? 2 : 0))

    highlighted: control.selected || control.current
        || ((control.treeView.selectionBehavior === TableView.SelectRows || control.treeView.selectionBehavior === TableView.SelectionDisabled)
            && control.row === control.treeView.currentRow)

    // see QStyle::PM_TreeViewIndentation
    indentation: 20
    leftMargin: 0
    rightMargin: 0

    padding: Kirigami.Settings.tabletMode ? Kirigami.Units.largeSpacing : Impl.Metrics.ItemView_ItemMarginWidth
    leftPadding: horizontalPadding + leftInset
    rightPadding: horizontalPadding + rightInset
    leftInset: mirrored ? rightMargin : __branchWidth
    rightInset: mirrored ? __branchWidth : rightMargin
    spacing: 2 * Impl.Metrics.ItemView_ItemMarginWidth

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    T.ToolTip.visible: (Kirigami.Settings.tabletMode ? down : hovered) && (contentItem?.truncated ?? false)
    T.ToolTip.text: contentItem?.text ?? ""
    T.ToolTip.delay: Kirigami.Units.toolTipDelay

    // This is only the area that reacts to clicks. It is not visible for items without children
    indicator: Item {
        x: control.mirrored ? control.width - control.__branchWidth : control.__branchWidth - width
        width: control.indentation
        height: control.height

        HoverHandler {
            id: branchHover
        }
    }

    Impl.TreeBranchPanel {
        x: control.mirrored ? control.width - width - control.leftMargin : control.leftMargin
        // on top of the background, below of the indicator
        z: -0.5
        width: control.__branchWidth - control.leftMargin
        height: control.height
        visible: control.isTreeNode

        modelIndex: control.isTreeNode ? control.treeView.index(control.row, control.column) : null
        rootIndex: control.treeView.rootIndex
        hasChildren: control.hasChildren
        expanded: control.expanded
        indentation: control.indentation
        hovered: branchHover.hovered
        mirrored: control.mirrored
    }

    contentItem: Impl.IconLabelContent {
        control: control
        // the indicator is not a part of the contents
        leftPadding: 0
        rightPadding: 0
        text: control.text || (control.model.display ?? "")
        decoration: control.model.decoration
        alignment: Qt.AlignLeft | Qt.AlignVCenter
        viewItem: true
        visible: !control.editing
    }

    background: Impl.DelegateBackground {
        control: control
    }

    TableView.editDelegate: Impl.ItemEditor {
        contents: control.contentItem
    }
}
