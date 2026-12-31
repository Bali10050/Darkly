/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami

import "." as Impl

IconLabelLayout {
    id: root
    // NOTE: Remember to use root.mirrored, not control.mirrored in this file
    // Controls can change the mirrored property of this component and those
    // changes will be ignored if you use control.mirrored directly.
    property T.AbstractButton control: root.parent
    // Whether there is space for the indicator, which belongs to the padding of the control in list items. This must not depend on its
    // position, since that one depends on the size of the control
    property bool includesIndicator: true
    // for applications that set the size to 0, which is the default value of an Action
    property int defaultIconSize: Impl.StyleOptions.smallIconSize

    icon {
        name: control.icon.name
        source: control.icon.source
        width: control.icon.width || defaultIconSize
        height: control.icon.height || defaultIconSize
        color: {
            const color = control.icon.color;
            // Selected rows are only tinted in the default style of KDE, so that applications use the same color for icons on top of them
            if (Qt.colorEqual(color, Kirigami.Theme.highlightColor) && Qt.colorEqual(color, Impl.BackgroundColor.of(control))) {
                return Kirigami.Theme.highlightedTextColor;
            }
            return color;
        }
        cache: control.icon.cache
    }
    text: control.text
    font: control.font
    // The background knows which color is readable on top of it, unless the application has replaced it
    color: control.background?.textColor ?? Kirigami.Theme.textColor
    iconMode: control.background?.iconMode ?? 0
    flat: control.flat ?? true

    property real padding: 0
    property real horizontalPadding: padding
    property real verticalPadding: padding
    leftPadding: {
        let lpad = horizontalPadding
        if (includesIndicator && control.indicator && control.indicator.visible && control.indicator.width > 0) {
            lpad += control.indicator.width + root.spacing
        }
        return lpad
    }
    rightPadding: horizontalPadding
    topPadding: verticalPadding
    bottomPadding: verticalPadding
    spacing: control.spacing

    mirrored: control.mirrored
    alignment: Qt.AlignCenter
    display: control.display

    iconComponent: Component {
        Impl.ControlIcon {}
    }

    labelComponent: Component {
        Impl.ControlLabel {}
    }
}
