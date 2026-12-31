/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: LGPL-2.1-only OR LGPL-3.0-only OR LicenseRef-KDE-Accepted-LGPL
*/

#ifndef PROGRAMSTYLE_H
#define PROGRAMSTYLE_H

#include <QObject>
#include <QString>
#include <qqmlregistration.h>

/**
 * Selects this style for a program that is started by a button. This is only needed for windows that are programs of their own without support
 * for QtWidgets, because the widget style is never loaded there.
 *
 * The application still starts its own program, this has no influence on which one it is, and where it is searched for. The style is only
 * selected while the button is clicked, so that no other program gets to know about it.
 */
class ProgramStyle : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    using QObject::QObject;

    //* does nothing if there is no button with this text in the item
    Q_INVOKABLE void addButton(const QObject *item, const QString &text);

private Q_SLOTS:
    void select();
    void unselect();

private:
    bool m_isSelected = false;
};

#endif
