/*
    SPDX-FileCopyrightText: 2013 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2014 Sebastian Kügler <sebas@kde.org>
    SPDX-FileCopyrightText: 2014 David Edmundson <davidedmunsdon@kde.org>
    SPDX-FileCopyrightText: 2021 Jonah Brüchert <jbb@kaidan.im>
    SPDX-FileCopyrightText: 2021 Arjen Hiemstra <ahiemstra@heimr.nl>

    SPDX-License-Identifier: LGPL-2.0-or-later

*/

#include "units.h"

#include <KConfigGroup>
#include <KSharedConfig>

#if HAVE_QTDBUS
#include <QDBusConnection>
#endif

#include <cmath>

constexpr int defaultLongDuration = 200;

Units::Units(QObject *parent)
    : Kirigami::Platform::Units(parent)
    , m_animationSpeedWatcher(KConfigWatcher::create(KSharedConfig::openConfig()))
{
    connect(m_animationSpeedWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group, const QByteArrayList &names) {
        if (group.name() == QLatin1String("KDE") && names.contains(QByteArrayLiteral("AnimationDurationFactor"))) {
            updateAnimationSpeed();
        }
    });

    updateAnimationSpeed();

#if HAVE_QTDBUS
    // same signals as for the widget style
    auto dbus = QDBusConnection::sessionBus();
    for (const auto &path : {QStringLiteral("/DarklyStyle"), QStringLiteral("/DarklyDecoration")}) {
        dbus.connect(QString(), path, QStringLiteral("org.kde.Darkly.Style"), QStringLiteral("reparseConfiguration"), this, SLOT(updateCornerRadius()));
    }
#endif
    updateCornerRadius();

    setGridUnit(gridUnit() + std::fmod(gridUnit(), 2));
    setSmallSpacing(4);
    setLargeSpacing(8);
}

// Copy from plasma-framework/src/declarativeimports/core/units.cpp, since we don't want to depend on plasma-framework here
void Units::updateAnimationSpeed()
{
    KConfigGroup generalCfg = KConfigGroup(KSharedConfig::openConfig(), QStringLiteral("KDE"));
    const qreal animationSpeedModifier = qMax(0.0, generalCfg.readEntry("AnimationDurationFactor", 1.0));

    // Read the old longDuration value for compatibility
    KConfigGroup cfg = KConfigGroup(KSharedConfig::openConfig(QStringLiteral("plasmarc")), QStringLiteral("Units"));
    int longDuration = cfg.readEntry("longDuration", defaultLongDuration);

    longDuration = qRound(longDuration * animationSpeedModifier);

    // Animators with a duration of 0 do not fire reliably
    // see Bug 357532 and QTBUG-39766
    longDuration = qMax(1, longDuration);

    setVeryShortDuration(longDuration / 4);
    setShortDuration(longDuration / 2);
    setLongDuration(longDuration);
    setVeryLongDuration(longDuration * 2);
}

// Cards, dialogs and messages of Kirigami have the same corners as everything else. See also style/impl/rendering/darkly.kcfg
void Units::updateCornerRadius()
{
    const KSharedConfig::Ptr config = KSharedConfig::openConfig(QStringLiteral("darklyrc"));
    config->reparseConfiguration();
    setcornerRadius(qBound(1, config->group(QStringLiteral("Common")).readEntry("CornerRadius", 9), 16));
}

#include "moc_units.cpp"
