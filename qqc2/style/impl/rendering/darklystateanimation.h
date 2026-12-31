/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef DARKLYSTATEANIMATION_H
#define DARKLYSTATEANIMATION_H

#include "darkly.h"

#include <QElapsedTimer>
#include <QVariantAnimation>

namespace Darkly
{

/**
 * Animation that has a new value for every frame, no matter which refresh rate the display has.
 *
 * Qt Quick advances all animations once per frame, but only if there is a thread for rendering. There is only a timer with 60 Hz otherwise,
 * same as in QtWidgets, and the time since its last step has to be added
 */
class FrameAnimation : public QVariantAnimation
{
    Q_OBJECT

public:
    explicit FrameAnimation(QObject *parent);

    bool isRunning() const
    {
        return state() == QAbstractAnimation::Running;
    }

    virtual void reset()
    {
        stop();
    }

    //* true if there can be more frames than steps of the animation
    void setInterpolated(bool interpolated)
    {
        m_interpolated = interpolated;
    }

    //* elapsed part of the animation between 0 and 1, it does not depend on the easing curve
    qreal elapsed() const;

    //* value of the easing curve
    qreal easedValue() const
    {
        return easingCurve().valueForProgress(elapsed());
    }

protected:
    void updateCurrentTime(int time) override;

private:
    bool m_interpolated = false;
    QElapsedTimer m_lastStep;
};

/**
 * Animates the change of a state, for example if there is a mouse cursor above of a control.
 *
 * It behaves exactly like WidgetStateData in kstyle/animations of Darkly, which means that the easing curves, the durations and
 * what happens if the state changes again before the animation has finished are the same
 */
class StateAnimation : public FrameAnimation
{
    Q_OBJECT

public:
    explicit StateAnimation(QObject *parent);

    //* true if the state has changed. The first one that is set here will not be animated
    bool updateState(bool value, AnimationParameters parameters = AnimationDefault);

    //* forget the state, so that the next one will not be animated either
    void reset() override;

    //* current value of the easing curve, or OpacityInvalid if there is no animation
    qreal opacity() const
    {
        return isRunning() ? easedValue() : OpacityInvalid;
    }

    //* elapsed part of the animation, or OpacityInvalid if there is none
    qreal progress() const
    {
        return isRunning() ? elapsed() : OpacityInvalid;
    }

protected:
    // the one of Qt is about something else
    using FrameAnimation::updateState;

private:
    bool m_initialized = false;
    bool m_state = false;
};

}

#endif
