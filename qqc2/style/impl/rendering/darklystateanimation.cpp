/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "darklystateanimation.h"

#include "darklystyleconfigdata.h"

#include <cmath>

namespace Darkly
{

FrameAnimation::FrameAnimation(QObject *parent)
    : QVariantAnimation(parent)
{
    setStartValue(0.0);
    setEndValue(1.0);
}

qreal FrameAnimation::elapsed() const
{
    const qreal duration(this->duration());
    if (duration <= 0) {
        return 1;
    }

    qreal time(currentLoopTime());
    if (m_interpolated && m_lastStep.isValid()) {
        const qreal difference(m_lastStep.nsecsElapsed() / 1e6);
        time += direction() == QAbstractAnimation::Forward ? difference : -difference;
        if (loopCount() < 0) {
            time = std::fmod(time, duration);
        }
    }
    return qBound(0.0, time / duration, 1.0);
}

void FrameAnimation::updateCurrentTime(const int time)
{
    m_lastStep.start();
    QVariantAnimation::updateCurrentTime(time);
}

StateAnimation::StateAnimation(QObject *parent)
    : FrameAnimation(parent)
{
}

bool StateAnimation::updateState(const bool value, const AnimationParameters parameters)
{
    if (!m_initialized || !StyleConfigData::animationsEnabled()) {
        m_state = value;
        m_initialized = true;
        stop();
        return false;
    }

    if (m_state == value) {
        return false;
    }

    m_state = value;
    setDirection((parameters & AnimationForwardOnly) || m_state ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
    if (parameters & AnimationInQuint) {
        setEasingCurve(QEasingCurve::InQuint);
    } else if (parameters & AnimationOutBack) {
        setEasingCurve(m_state ? QEasingCurve::OutBack : QEasingCurve::InQuint);
    } else {
        setEasingCurve((parameters & AnimationForwardOnly) || m_state ? QEasingCurve::OutQuint : QEasingCurve::InQuint);
    }

    const int duration = StyleConfigData::animationsDuration() * ((parameters & AnimationLongDuration) ? 3 : 1);
    if (this->duration() != duration) {
        setDuration(duration);
    }

    if (isRunning() && ((parameters & AnimationRestart) || (m_state && (parameters & AnimationForwardOnly)))) {
        stop();
    }
    if (!isRunning()) {
        start();
    }
    return true;
}

void StateAnimation::reset()
{
    m_initialized = false;
    stop();
}

}

#include "moc_darklystateanimation.cpp"
