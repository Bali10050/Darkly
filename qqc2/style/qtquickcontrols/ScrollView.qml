/* SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
 * SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
 */

import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Templates as T
import org.kde.kirigami as Kirigami
import org.kde.darkly.impl as Impl

T.ScrollView {
    id: control

    // The frame of a text area would only be around of its contents, while the one of QTextEdit includes the scrollbars
    readonly property T.TextArea __textArea: contentChildren.length === 1 ? contentChildren[0] as T.TextArea : null
    readonly property Impl.FramePanel __textAreaFrame: __textArea?.background as Impl.FramePanel

    // the background of an application is not a frame
    readonly property bool __hasFrame: (background as Impl.FramePanel)?.visible ?? false
    readonly property int __frameLeft: __hasFrame ? background.leftPadding ?? 0 : 0
    readonly property int __frameRight: __hasFrame ? background.rightPadding ?? 0 : 0
    readonly property int __frameTop: __hasFrame ? background.topPadding ?? 0 : 0
    readonly property int __frameBottom: __hasFrame ? background.bottomPadding ?? 0 : 0
    readonly property real __verticalScrollBarWidth: {
        const scrollBar = Controls.ScrollBar.vertical;
        return scrollBar?.visible && scrollBar.interactive ? scrollBar.width : 0;
    }
    // The handle of the scrollbar has a margin on both sides. If the contents have one as well, both of them together would be larger than the
    // one at the other side of the contents. This is why the scrollbar is on top of an empty margin
    readonly property real __scrollBarOverlap: {
        const flickable = contentItem as Flickable;
        if (!flickable || __verticalScrollBarWidth === 0 || __hasFrame) {
            return 0;
        }
        let margin = mirrored ? flickable.leftMargin : flickable.rightMargin;
        // the contents of a page are inside of its padding, but only if they do not have a Flickable of their own
        const page = parent as T.Page;
        if (page?.scrollablePageChildren?.[0]?.parent.parent?.parent === flickable.contentItem) {
            margin += mirrored ? page.leftPadding : page.rightPadding;
        }
        return Math.max(0, Math.min(margin, Math.floor((__verticalScrollBarWidth - Impl.Metrics.ScrollBar_SliderWidth / 2) / 2)));
    }
    readonly property real __horizontalScrollBarHeight: {
        const scrollBar = Controls.ScrollBar.horizontal;
        return scrollBar?.visible && scrollBar.interactive ? scrollBar.height : 0;
    }

    implicitWidth: Math.max(implicitBackgroundWidth + leftInset + rightInset,
                            __textAreaFrame?.implicitWidth ?? 0,
                            contentWidth + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             __textAreaFrame?.implicitHeight ?? 0,
                             contentHeight + topPadding + bottomPadding)

    Kirigami.Theme.colorSet: Kirigami.Theme.View
    Kirigami.Theme.inherit: !background || !background.visible

    data: [
        Kirigami.WheelHandler {
            target: control.contentItem
        },
        // for side bars that only have the background of the window
        Loader {
            z: -1
            anchors.fill: parent
            active: Impl.StyleOptions.translucentPanels && !control.__hasFrame
            sourceComponent: Impl.BackgroundPanel {
                sideBarOnly: true
            }
        }
    ]

    // the scrollbars are next to the contents
    leftPadding: __frameLeft + (mirrored ? __verticalScrollBarWidth - __scrollBarOverlap : 0)
    rightPadding: __frameRight + (mirrored ? 0 : __verticalScrollBarWidth - __scrollBarOverlap)
    topPadding: __frameTop
    bottomPadding: __frameBottom + __horizontalScrollBarHeight

    background: Impl.FramePanel {
        visible: (control.Kirigami.StyleHints.showFramedBackground ?? false) || control.__textAreaFrame !== null
        enabled: (control.__textArea ?? control.contentItem)?.enabled ?? true
    }

    Controls.ScrollBar.vertical: Controls.ScrollBar {
        parent: control
        x: control.mirrored ? control.__frameLeft : control.width - width - control.__frameRight
        y: control.topPadding
        height: control.availableHeight
        active: control.Controls.ScrollBar.horizontal.active
    }

    Controls.ScrollBar.horizontal: Controls.ScrollBar {
        parent: control
        x: control.leftPadding
        y: control.height - height - control.__frameBottom
        width: control.availableWidth
        active: control.Controls.ScrollBar.vertical.active
    }
}
