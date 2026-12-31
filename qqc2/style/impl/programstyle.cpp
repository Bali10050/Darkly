/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#include "programstyle.h"

#include <QCoreApplication>
#include <QVariant>

#include <algorithm>

namespace
{

constexpr const char *styleVariable = "QT_QUICK_CONTROLS_STYLE";

//* The controls keep their style until the application is closed, but the widget style can change. It belongs to the application, so that there
//* is no need for QtWidgets to find it
bool isWidgetStyle()
{
    const QObjectList children = QCoreApplication::instance()->children();
    return std::any_of(children.cbegin(), children.cend(), [](const QObject *child) {
        return child->inherits("Darkly::Style");
    });
}

}

void ProgramStyle::addButton(const QObject *item, const QString &text)
{
    const QObjectList children = item->findChildren<QObject *>();
    for (const QObject *child : children) {
        if (child->inherits("QQuickAbstractButton") && child->property("text").toString() == text) {
            // The first signal is sent right before the second one. Signal handlers of QML files, like the one that starts the program, are always
            // called before the functions in here
            connect(child, SIGNAL(released()), this, SLOT(select()), Qt::UniqueConnection);
            connect(child, SIGNAL(clicked()), this, SLOT(unselect()), Qt::UniqueConnection);
        }
    }
}

void ProgramStyle::select()
{
    // the one of the user has priority, and is inherited anyway
    if (!m_isSelected && isWidgetStyle() && !qEnvironmentVariableIsSet(styleVariable)) {
        m_isSelected = qputenv(styleVariable, "org.kde.darkly");

        // there is no click if the button was released somewhere else
        QMetaObject::invokeMethod(this, &ProgramStyle::unselect, Qt::QueuedConnection);
    }
}

void ProgramStyle::unselect()
{
    if (m_isSelected) {
        qunsetenv(styleVariable);
        m_isSelected = false;
    }
}

#include "moc_programstyle.cpp"
