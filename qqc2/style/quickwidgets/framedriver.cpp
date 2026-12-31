/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "framedriver.h"

#include <QAbstractEventDispatcher>
#include <QQuickWidget>
#include <QQuickWindow>
#include <QScopedValueRollback>
#include <QTimerEvent>

#include <algorithm>

namespace Darkly
{

//* The timer that delays the next frame of a QQuickWidget, see QQuickWidget::triggerUpdate. It is only there if something has changed
static Qt::TimerId updateTimer(QObject *widget)
{
    const QAbstractEventDispatcher *dispatcher = QAbstractEventDispatcher::instance();
    const auto timers = dispatcher ? dispatcher->timersForObject(widget) : QList<QAbstractEventDispatcher::TimerInfoV2>();
    const auto timer = std::find_if(timers.cbegin(), timers.cend(), [](const QAbstractEventDispatcher::TimerInfoV2 &timer) {
        return timer.interval == std::chrono::milliseconds(5);
    });
    return timer != timers.cend() ? timer->timerId : Qt::TimerId::Invalid;
}

FrameDriver::FrameDriver(QObject *parent)
    : QAbstractAnimation(parent)
{
    // this creates the render loop, which stays there
    const QQuickWindow window;
}

void FrameDriver::addWidget(QQuickWidget *widget)
{
    m_widgets.removeIf([](const QPointer<QQuickWidget> &widget) {
        return !widget;
    });
    if (m_widgets.contains(widget)) {
        return;
    }
    m_widgets.append(widget);
    widget->installEventFilter(this);

    connect(widget->quickWindow(), &QQuickWindow::afterAnimating, this, [this]() {
        m_idleSteps = 0;
        if (state() != Running) {
            start();
        }
    });
}

void FrameDriver::updateCurrentTime(int)
{
    constexpr int maximum = 3;
    if (++m_idleSteps > maximum) {
        stop();
        return;
    }
    m_lastStep.start();
    // there can be other animations that have not been advanced yet
    QMetaObject::invokeMethod(this, &FrameDriver::render, Qt::QueuedConnection);
}

void FrameDriver::render()
{
    const QScopedValueRollback rendering(m_rendering, true);
    const auto widgets = m_widgets;
    for (const QPointer<QQuickWidget> &widget : widgets) {
        const Qt::TimerId timer = widget ? updateTimer(widget) : Qt::TimerId::Invalid;
        if (timer != Qt::TimerId::Invalid) {
            QTimerEvent event(timer);
            QCoreApplication::sendEvent(widget, &event);
        }
    }
}

bool FrameDriver::eventFilter(QObject *object, QEvent *event)
{
    // There is going to be a frame after the next step anyway, unless there are no steps anymore. The timer is still active until then
    constexpr int maximum = 100;
    if (event->type() == QEvent::Timer && !m_rendering && state() == Running && m_lastStep.isValid() && m_lastStep.elapsed() < maximum) {
        return static_cast<QTimerEvent *>(event)->id() == updateTimer(object);
    }
    return false;
}

}

#include "moc_framedriver.cpp"
