/*
 *  SPDX-FileCopyrightText: 2019 Björn Feber <bfeber@protonmail.com>
 *  SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
 *
 *  SPDX-License-Identifier: LGPL-2.0-or-later
 */

import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

/**
 * Same as the headers in the side bar of Dolphin, see KFilePlacesViewDelegate::drawSectionHeader
 */
QQC2.ItemDelegate {
    id: listSection

    @Deprecated { reason: "Use base type's AbstractButton::text property directly" }
    property alias label: listSection.text

    default property alias _contents: rowLayout.data

    hoverEnabled: false

    activeFocusOnTab: false

    icon {
        width: Kirigami.Units.iconSizes.smallMedium
        height: Kirigami.Units.iconSizes.smallMedium
    }

    // we do not need a background
    background: Item {}

    topPadding: 2 * Impl.Metrics.SidePanel_ItemMarginWidth
    bottomPadding: Impl.Metrics.SidePanel_ItemMarginWidth
    leftPadding: __geometry.leftMargin + 6
    rightPadding: __geometry.rightMargin + 6

    Accessible.role: Accessible.Heading

    contentItem: RowLayout {
        id: rowLayout
        spacing: Kirigami.Units.smallSpacing

        Kirigami.Icon {
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: listSection.icon.width
            implicitHeight: listSection.icon.height
            color: listSection.icon.color
            source: listSection.icon.name.length > 0 ? listSection.icon.name : listSection.icon.source
            visible: valid
        }
        QQC2.Label {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter

            text: listSection.text
            font: listSection.font
            color: Qt.tint(Kirigami.Theme.backgroundColor, Qt.alpha(Kirigami.Theme.textColor, 0.6))
            elide: Text.ElideRight

            Accessible.ignored: true
        }
    }
}
