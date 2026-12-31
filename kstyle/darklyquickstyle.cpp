/*
    SPDX-FileCopyrightText: 2026 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "darklyquickstyle.h"

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileSelector>
#include <QLibrary>
#include <QLibraryInfo>
#include <QQuickStyle>
#include <QStringList>
#include <QThread>
#include <QtQml/qqmlprivate.h>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto darklyStyle = "org.kde.darkly"_L1;
constexpr auto desktopStyle = "org.kde.desktop"_L1;

//* true while Darkly is the widget style of the application
bool isCurrent = false;

//* true if the application would use org.kde.desktop without Darkly
bool hasReplacedDesktopStyle = false;

//* Applications are not able to load any controls if their style does not exist
bool isInstalled()
{
    // same as in QQmlTypeLoader. The last variable only exists in NixOS
    QStringList paths(QLibraryInfo::path(QLibraryInfo::QmlImportsPath));
    for (const char *variable : {"QML2_IMPORT_PATH", "QML_IMPORT_PATH", "NIXPKGS_QT6_QML_IMPORT_PATH"}) {
        paths += qEnvironmentVariable(variable).split(QDir::listSeparator(), Qt::SkipEmptyParts);
    }

    return std::any_of(paths.cbegin(), paths.cend(), [](const QString &path) {
        return QFile::exists(path + "/org/kde/darkly/qmldir"_L1);
    });
}

//* True if the user has chosen Darkly. The platform theme of KDE uses the same settings for the widget style, and for the controls of Union
bool isConfigured()
{
    if (qEnvironmentVariable("QT_STYLE_OVERRIDE").compare("Darkly"_L1, Qt::CaseInsensitive) == 0) {
        return true;
    }

    // they are often changed right before this
    const auto config = KSharedConfig::openConfig();
    config->reparseConfiguration();
    return KConfigGroup(config, u"KDE"_s).readEntry("widgetStyle", QString()).compare("Darkly"_L1, Qt::CaseInsensitive) == 0;
}

//* The style can not be changed anymore if there are already controls. Qt adds its name to the file selectors when it loads them
bool isLoaded(const QString &style)
{
    return !QCoreApplication::startingUp() && QFileSelector().allSelectors().contains(style);
}

//* The platform theme of KDE decides about the style when the application is created, before there is a widget style
bool hasKdePlatformTheme()
{
    // see QGuiApplicationPrivate::init_platform
    return qEnvironmentVariable("QT_QPA_PLATFORMTHEME", qEnvironmentVariable("XDG_CURRENT_DESKTOP")).compare("KDE"_L1, Qt::CaseInsensitive) == 0;
}

//* uses the style of Darkly if the controls would be painted by the widget style otherwise. Everything else stays the way it is
void replaceDesktopStyle()
{
    const QString style = QQuickStyle::name();
    const QString variable = qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE");
    const bool isDesktopStyle = style == desktopStyle && (variable.isEmpty() || variable == darklyStyle);

    // Qt also uses QT_STYLE_OVERRIDE for Qt Quick. There is no style with the name of the widget style, so that nothing would work
    const bool isOverride = style.compare("Darkly"_L1, Qt::CaseInsensitive) == 0;

    // Some applications replace their widget style with Breeze, even if they only consist of controls. The settings decide about them
    if ((isDesktopStyle || isOverride) && !isLoaded(style) && isInstalled() && (isCurrent || isConfigured())) {
        QQuickStyle::setStyle(darklyStyle);
        hasReplacedDesktopStyle = isDesktopStyle;
    }
}

//* called by the QML engine before it loads a file. It never gets anything from here
const QQmlPrivate::CachedQmlUnit *beforeLoading(const QUrl &)
{
    // the first file is loaded by the thread that has created the engine, everything it imports by another one
    if (QThread::isMainThread()) {
        replaceDesktopStyle();
    }
    return nullptr;
}

}

void Darkly::QuickStyle::select()
{
    isCurrent = true;

    // Many applications set org.kde.desktop on their own, but only after their widget style exists. The first QML file is the last chance to
    // replace it. This function is not a part of the public API: if it does not exist in another version of Qt, these applications keep
    // org.kde.desktop. See also qqc2/style/qtquickcontrols/overrides.cpp
    static const bool isPrepended = [] {
        using Prepend = void (*)(QQmlPrivate::QmlUnitCacheLookupFunction);
        const auto prepend = reinterpret_cast<Prepend>(
            QLibrary::resolve(u"Qt6Qml"_s, 6, "_ZN12QQmlMetaType31prependCachedUnitLookupFunctionEPFPKN11QQmlPrivate13CachedQmlUnitERK4QUrlE"));
        if (prepend) {
            prepend(&beforeLoading);
        }
        return prepend != nullptr;
    }();
    Q_UNUSED(isPrepended)

    // Do not do this without the platform theme of KDE. Qt decides about the style as soon as something asks for it, which means that
    // everything an application does for it afterwards, like setting an environment variable, would not have an effect anymore
    if (hasKdePlatformTheme()) {
        replaceDesktopStyle();
    }
}

void Darkly::QuickStyle::unselect()
{
    isCurrent = false;

    if (hasReplacedDesktopStyle && !isLoaded(darklyStyle) && QQuickStyle::name() == darklyStyle && !isConfigured()) {
        QQuickStyle::setStyle(desktopStyle);
        hasReplacedDesktopStyle = false;
    }
}
