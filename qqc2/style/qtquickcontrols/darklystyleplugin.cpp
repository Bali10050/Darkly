/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "overrides.h"

#include <QQmlEngineExtensionPlugin>

extern void qml_register_types_org_kde_darkly();
Q_GHS_KEEP_REFERENCE(qml_register_types_org_kde_darkly)

class DarklyStylePlugin : public QQmlEngineExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlEngineExtensionInterface_iid)

public:
    explicit DarklyStylePlugin(QObject *parent = nullptr)
        : QQmlEngineExtensionPlugin(parent)
    {
        volatile auto registration = &qml_register_types_org_kde_darkly;
        Q_UNUSED(registration)

        Darkly::Overrides::install();
    }
};

#include "darklystyleplugin.moc"
