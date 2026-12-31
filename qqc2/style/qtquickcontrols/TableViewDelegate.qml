/* SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

/**
 * Same as a cell of a QTableView, see QCommonStylePrivate::viewItemLayout and Style::itemViewItemSizeFromContents
 */
T.TableViewDelegate {
    id: control

    required property int column
    required property int row
    required property var model

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            implicitContentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding + (contentItem?.hasIcon ? 2 : 0))

    highlighted: control.selected

    padding: Kirigami.Settings.tabletMode ? Kirigami.Units.largeSpacing : Impl.Metrics.ItemView_ItemMarginWidth
    spacing: 2 * Impl.Metrics.ItemView_ItemMarginWidth

    icon.width: Impl.StyleOptions.smallIconSize
    icon.height: Impl.StyleOptions.smallIconSize

    T.ToolTip.visible: (Kirigami.Settings.tabletMode ? down : hovered) && (contentItem?.truncated ?? false)
    T.ToolTip.text: contentItem?.text ?? ""
    T.ToolTip.delay: Kirigami.Units.toolTipDelay

    contentItem: Impl.IconLabelContent {
        control: control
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
