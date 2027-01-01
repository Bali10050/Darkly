/*
    SPDX-FileCopyrightText: 2017 Marco Martin <mart@kde.org>
    SPDX-FileCopyrightText: 2020 Noah Davis <noahadvs@gmail.com>
    SPDX-FileCopyrightText: 2021 Arjen Hiemstra <ahiemstra@heimr.nl>
    SPDX-License-Identifier: LGPL-2.0-or-later
*/

#ifndef KIRIGAMIPLASMATHEME_H
#define KIRIGAMIPLASMATHEME_H

#include <Kirigami/Platform/PlatformTheme>

#include <QColor>
#include <QIcon>
#include <QObject>
#include <QPointer>
#include <QQuickItem>

class QQuickWindow;
class StyleSingleton;

class PlasmaDesktopTheme : public Kirigami::Platform::PlatformTheme
{
    Q_OBJECT

public:
    explicit PlasmaDesktopTheme(QObject *parent = nullptr);
    ~PlasmaDesktopTheme() override;

    Q_INVOKABLE QIcon iconFromTheme(const QString &name, const QColor &customColor = Qt::transparent) override;

    void syncFonts();
    void syncWindow();
    void syncFrameContrast();

public Q_SLOTS:
    void syncColors();

protected:
    bool event(QEvent *event) override;

private Q_SLOTS:
    void updateCutout();

private:
    // true for popups and everything inside of them
    bool isAboveContents(const QQuickItem *item);

    static bool isConfigModule(const QQuickWindow *window);

    // the configuration of the style, see StyleOptions
    QObject *styleOptions() const;

    // see RectangleCutout::colorOpacity
    void setAreaColors();
    void resetAreaColors();

    friend class StyleSingleton;
    QPointer<QWindow> m_window;
    QPointer<QQuickItem> m_cutout;
    bool m_isRectangle = false;
    bool m_hasAreaColors = false;
};

#endif // KIRIGAMIPLASMATHEME_H
