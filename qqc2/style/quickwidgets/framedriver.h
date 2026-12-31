/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef FRAMEDRIVER_H
#define FRAMEDRIVER_H

#include <QAbstractAnimation>
#include <QElapsedTimer>
#include <QPointer>

class QQuickWidget;

namespace Darkly
{

/**
 * Lets everything inside of a QQuickWidget move with the refresh rate of the display.
 *
 * Qt advances animations every 16 ms if there are only widgets, no matter which display it is. They are also ahead of time after a delay, so
 * that most of the way has already been skipped when the first frame of a new page is visible. The render loop of QQuickWindow has a better
 * clock for all animations of the application, but it does not exist before there is such a window.
 *
 * Moreover, a QQuickWidget waits for some milliseconds after each change before it is rendered. This can be more than the time between two
 * frames of the display, or less, so that there are frames without any difference. While something is animated, this renders it exactly once
 * for each step, as soon as all animations have been advanced
 */
class FrameDriver : public QAbstractAnimation
{
    Q_OBJECT

public:
    explicit FrameDriver(QObject *parent);

    void addWidget(QQuickWidget *widget);

    int duration() const override
    {
        return -1;
    }

protected:
    void updateCurrentTime(int time) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void render();

    QList<QPointer<QQuickWidget>> m_widgets;
    QElapsedTimer m_lastStep;
    int m_idleSteps = 0; ///< since something has been rendered
    bool m_rendering = false;
};

}

#endif
