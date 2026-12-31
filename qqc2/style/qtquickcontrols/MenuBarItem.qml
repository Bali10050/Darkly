// SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
// SPDX-FileCopyrightText: 2017 The Qt Company Ltd.
// SPDX-License-Identifier: LGPL-3.0-only OR GPL-2.0-or-later

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.MenuBarItem {
    id: controlRoot

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            Math.ceil(implicitContentWidth) + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight + topPadding + bottomPadding,
                             implicitIndicatorHeight + topPadding + bottomPadding)
    baselineOffset: contentItem ? contentItem.y + contentItem.baselineOffset : 0

    horizontalPadding: Impl.Metrics.MenuBarItem_MarginWidth
    verticalPadding: Impl.Metrics.MenuBarItem_MarginHeight

    hoverEnabled: true

    Kirigami.MnemonicData.enabled: enabled && visible
    Kirigami.MnemonicData.controlType: Kirigami.MnemonicData.MenuItem
    Kirigami.MnemonicData.label: text

    Shortcut {
        //in case of explicit & the button manages it by itself
        enabled: !(RegExp(/\&[^\&]/).test(controlRoot.text))
        sequence: controlRoot.Kirigami.MnemonicData.sequence
        onActivated: controlRoot.clicked();
    }

    // The menu is closed if its item is pressed again. Same as in QMenuBar, the item is not highlighted before the mouse is moved, and the
    // keyboard focus goes back to where it was before
    property bool __isDismissed: false

    function __dismiss() {
        const item = menuBar?.__focusItem ?? null;
        // the window does not have to be active again yet if the menu had one as well
        if (item && controlRoot.focus) {
            item.forceActiveFocus(Qt.MenuBarFocusReason);
        }
    }

    onPressed: {
        if (menu?.visible) {
            __isDismissed = true;
            Qt.callLater(__dismiss);
        } else if (menuBar?.__focusItem !== undefined) {
            menuBar.__focusItem = Window.activeFocusItem;
        }
    }
    onHighlightedChanged: __isDismissed = false

    HoverHandler {
        enabled: controlRoot.__isDismissed
        onPointChanged: {
            const position = point.position;
            if (Math.abs(position.x - controlRoot.pressX) >= 1 || Math.abs(position.y - controlRoot.pressY) >= 1) {
                controlRoot.__isDismissed = false;
            }
        }
    }

    Connections {
        target: controlRoot.menu
        function onAboutToShow() {
            controlRoot.__isDismissed = false;
        }
    }

    contentItem: Impl.ControlLabel {
        text: Impl.MnemonicText.of(controlRoot.Kirigami.MnemonicData)
        font: controlRoot.font
        color: controlRoot.background?.textColor ?? Kirigami.Theme.textColor
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    background: Impl.MenuBarItemPanel {
        hovered: !controlRoot.__isDismissed && (controlRoot.hovered || controlRoot.highlighted)
        // it stays pressed as long as the menu is open
        sunken: !controlRoot.__isDismissed && (controlRoot.down || (controlRoot.highlighted && (controlRoot.menu?.visible ?? false)))
        mirrored: controlRoot.mirrored
    }
}
