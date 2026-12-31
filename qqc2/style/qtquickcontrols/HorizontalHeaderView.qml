/****************************************************************************
**
** Copyright (C) 2020 The Qt Company Ltd.
** Contact: http://www.qt.io/licensing/
**
** This file is part of the Qt Quick Controls 2 module of the Qt Toolkit.
**
** $QT_BEGIN_LICENSE:LGPL3$
** Commercial License Usage
** Licensees holding valid commercial Qt licenses may use this file in
** accordance with the commercial license agreement provided with the
** Software or, alternatively, in accordance with the terms contained in
** a written agreement between you and The Qt Company. For licensing terms
** and conditions see http://www.qt.io/terms-conditions. For further
** information use the contact form at http://www.qt.io/contact-us.
**
** GNU Lesser General Public License Usage
** Alternatively, this file may be used under the terms of the GNU Lesser
** General Public License version 3 as published by the Free Software
** Foundation and appearing in the file LICENSE.LGPLv3 included in the
** packaging of this file. Please review the following information to
** ensure the GNU Lesser General Public License version 3 requirements
** will be met: https://www.gnu.org/licenses/lgpl.html.
**
** GNU General Public License Usage
** Alternatively, this file may be used under the terms of the GNU
** General Public License version 2.0 or later as published by the Free
** Software Foundation and appearing in the file LICENSE.GPL included in
** the packaging of this file. Please review the following information to
** ensure the GNU General Public License version 2.0 requirements will be
** met: http://www.gnu.org/licenses/gpl-2.0.html.
**
** $QT_END_LICENSE$
**
****************************************************************************/


import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.HorizontalHeaderView {
    id: control

    implicitWidth: syncView ? syncView.width : 0
    // The contentHeight will be zero at start-up, until the delegate items have been loaded. It has to have a height of at least 1,
    // otherwise TableView won't bother loading any delegates at all.
    implicitHeight: Math.max(1, contentHeight)

    Kirigami.Theme.colorSet: Kirigami.Theme.Button
    Kirigami.Theme.inherit: false

    delegate: Impl.HeaderSectionPanel {
        id: section

        readonly property int __arrowWidth: sortOrder !== 0 ? Impl.Metrics.Header_ArrowSize + Impl.Metrics.Header_ItemSpacing : 0

        implicitWidth: label.implicitWidth + 2 * Impl.Metrics.Header_MarginWidth + __arrowWidth
        implicitHeight: Math.max(control.height, Impl.StyleOptions.fontHeight(label.font) + 2 * Impl.Metrics.Header_MarginWidth)

        horizontal: true
        // there is nothing to separate at the edge of the view
        last: column === control.columns - 1 && x + width >= control.contentX + control.width
        hovered: sectionHover.hovered
        // not all models have this role. It is the same one as in KDE's desktop style
        sortOrder: {
            switch (model?.sort) {
            case Qt.AscendingOrder:
                return 1;
            case Qt.DescendingOrder:
                return -1;
            default:
                return 0;
            }
        }
        on: {
            const selectionModel = control.selectionModel
                ?? (control.syncView?.model === control.model ? control.syncView?.selectionModel : null);
            if (!selectionModel) {
                return false;
            }
            // This line is for property bindings
            void(selectionModel.selectedIndexes);
            return selectionModel.columnIntersectsSelection(column);
        }

        HoverHandler {
            id: sectionHover
        }

        Impl.ControlLabel {
            id: label
            x: Impl.Metrics.Header_MarginWidth
            width: section.width - 2 * Impl.Metrics.Header_MarginWidth - section.__arrowWidth
            height: section.height
            // the role is a property of the data if the model is an array
            text: (control.textRole ? model[control.textRole] ?? modelData?.[control.textRole] : modelData) ?? ""
            font: Kirigami.Theme.defaultFont
            color: section.textColor
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // the area next to the last section
    Impl.HeaderSectionPanel {
        parent: control
        anchors {
            fill: parent
            leftMargin: control.leftMargin + control.contentWidth
            rightMargin: control.rightMargin
        }
        z: -1
        horizontal: true
        last: true
    }
}
