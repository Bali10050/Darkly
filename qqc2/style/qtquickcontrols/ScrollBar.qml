/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ScrollBar {
    id: control

    // content may be loaded after this component, ensure it always stays above content
    // inline with qqc2-desktop-style behaviour
    z: 9999

    implicitWidth: implicitBackgroundWidth + leftInset + rightInset
    implicitHeight: implicitBackgroundHeight + topInset + bottomInset

    hoverEnabled: true
    stepSize: 0.02
    interactive: !Kirigami.Settings.hasTransientTouchInput
    policy: Kirigami.Settings.isMobile || !control.interactive ? T.ScrollBar.AsNeeded : T.ScrollBar.AlwaysOn

    // ScrollView shows the scrollbar on its own if it gets other contents, see https://bugreports.qt.io/browse/QTBUG-106118.
    // It is delayed because there is less space for the contents as soon as the scrollbar is visible, and the size changes again
    Binding on visible {
        delayed: true
        restoreMode: Binding.RestoreBindingOrValue
        value: control.size > 0 && control.size < 1 && control.policy !== T.ScrollBar.AlwaysOff && control.parent !== null
    }

    // The handle is highlighted if its view has the focus, but not because of any other control inside of a scroll area
    property bool __viewHasFocus: {
        // The contents of a ScrollView are created when they are read for the first time, and this would evaluate the binding again
        if (!parent?.activeFocus) {
            return false;
        }
        const flickable = (parent instanceof T.ScrollView ? parent.contentItem : parent) as Flickable;
        if (!flickable) {
            return false;
        }
        const item = parent.Window.activeFocusItem;
        return item === parent || item === flickable
            || flickable instanceof ListView || flickable instanceof GridView || flickable instanceof TableView
            || (item instanceof TextEdit && item.parent === flickable.contentItem);
    }

    // the list of a combobox
    property bool __isInPopup: false

    // the handle can be moved between the arrow buttons
    readonly property rect __grooveRect: background?.grooveRect ?? Qt.rect(0, 0, width, height)
    readonly property real __grooveLength: Math.max(1, horizontal ? __grooveRect.width : __grooveRect.height)
    leftPadding: __grooveRect.x
    topPadding: __grooveRect.y
    rightPadding: width - __grooveRect.x - __grooveRect.width
    bottomPadding: height - __grooveRect.y - __grooveRect.height
    minimumSize: Math.min(1, Impl.Metrics.ScrollBar_MinSliderHeight / __grooveLength)

    // the handle is painted by the background
    contentItem: Item {}

    background: Impl.ScrollBarPanel {
        id: panel

        implicitWidth: control.interactive ? Impl.Metrics.ScrollBar_Extend : Impl.Metrics.ScrollBar_SliderWidth
        implicitHeight: implicitWidth

        horizontal: control.horizontal
        mirrored: control.mirrored
        position: control.position
        size: control.size
        hovered: control.interactive && (control.hovered || control.pressed)
        sunken: control.pressed
        focused: control.__viewHasFocus
        popup: control.__isInPopup
        mousePosition: Qt.point(mouseArea.mouseX, mouseArea.mouseY)
    }

    MouseArea {
        id: mouseArea

        anchors.fill: parent
        // it has to be above of the control to override what it does with mouse events, see https://bugs.kde.org/488092
        z: 1
        enabled: control.interactive
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton

        function moveTo(mouse) {
            control.position = control.background?.positionAt?.(mouse.x, mouse.y) ?? control.position;
        }

        onPositionChanged: mouse => {
            if (pressedButtons & Qt.MiddleButton) {
                moveTo(mouse);
            } else {
                mouse.accepted = false;
            }
        }

        onPressed: mouse => {
            const activeControl = control.background?.activeControl ?? Impl.ScrollBarPanel.None;
            if (mouse.button === Qt.MiddleButton) {
                moveTo(mouse);
            } else if (activeControl === Impl.ScrollBarPanel.SubLine || activeControl === Impl.ScrollBarPanel.AddLine) {
                repeatTimer.forward = activeControl === Impl.ScrollBarPanel.AddLine;
                repeatTimer.start();
            } else {
                // the handle, or the area next to it
                mouse.accepted = false;
            }
        }
        onReleased: repeatTimer.stop()
        onCanceled: repeatTimer.stop()

        Timer {
            id: repeatTimer
            property bool forward: false
            interval: 100
            repeat: true
            triggeredOnStart: true
            onTriggered: {
                if (forward) {
                    control.increase();
                } else {
                    control.decrease();
                }
            }
        }
    }
}
