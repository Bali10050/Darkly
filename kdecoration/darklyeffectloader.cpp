/*
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License or (at your option) version 3 or any later version
 * accepted by the membership of KDE e.V. (or its successor approved
 * by the membership of KDE e.V.), which shall act as a proxy
 * defined in Section 14 of version 3 of the license.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "darklyeffectloader.h"

#include <KConfigGroup>
#include <KPluginMetaData>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QLibrary>
#include <QPluginLoader>

#include <algorithm>
#include <utility>

// KCoreAddons has this for the code that it generates for static plugins, and no header
// that declares it
extern void kRegisterStaticPluginFunction(const QString &pluginId, const QString &directory, QStaticPlugin plugin);

namespace
{
// the plugin's id, which is the base name of its file, see kwineffect/CMakeLists.txt
const QString s_name = QStringLiteral("floatingTitlebar");
const QString s_folder = QStringLiteral("kwin/effects/plugins");

// What an effect was built with is at the end of the name of its interface
QVersionNumber builtWith(const QPluginLoader &loader)
{
    const QString interface = QStringLiteral("org.kde.kwin.EffectPluginFactory");
    const QString iid = loader.metaData().value(QLatin1String("IID")).toString();
    return iid.startsWith(interface) ? QVersionNumber::fromString(QStringView(iid).mid(interface.size())) : QVersionNumber();
}

// Whether other libraries that KWin has loaded were replaced as well, by an update of the
// system. Then what is installed now was not made for the KWin that is running, and the next
// login is due anyway.
bool othersWereReplaced()
{
    QFile maps(QStringLiteral("/proc/self/maps"));
    if (!maps.open(QIODevice::ReadOnly)) {
        return true; // there is no telling
    }
    const QByteArray replaced(" (deleted)");
    const QList<QByteArray> lines = maps.readAll().split('\n');
    return std::any_of(lines.begin(), lines.end(), [&replaced](const QByteArray &line) {
        if (!line.endsWith(replaced)) {
            return false;
        }
        const QString file = QString::fromLocal8Bit(line.mid(line.indexOf('/')).chopped(replaced.size()));
        return QLibrary::isLibrary(file) && !file.contains(QLatin1String("darkly")) && !file.contains(s_name);
    });
}
}

namespace Darkly
{

//________________________________________________________________
void EffectLoader::start()
{
    // not in System Settings, where the decoration is loaded for its preview, and not in
    // KWin for X11, which has effects of its own
    if (!QCoreApplication::instance() || !QCoreApplication::instance()->inherits("KWin::ApplicationWayland")) {
        return;
    }
    // KWin was restarted as it kept crashing, and from 6.9 on it leaves out every effect
    // that is not its own then. It takes a static one for its own.
    if (qEnvironmentVariableIntValue("KWIN_RESTART_COUNT") >= 2) {
        return;
    }
    // stays, as the library does when another decoration is chosen
    static EffectLoader *const loader = new EffectLoader;
    loader->look();
}

//________________________________________________________________
EffectLoader::EffectLoader()
    : m_running(QVersionNumber::fromString(QCoreApplication::applicationVersion()))
{
    m_settled.setSingleShot(true);
    m_settled.setInterval(2000);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, &m_settled, qOverload<>(&QTimer::start));
    connect(&m_settled, &QTimer::timeout, this, &EffectLoader::look);
}

//________________________________________________________________
bool EffectLoader::willDo(const QVersionNumber &built) const
{
    // Only another 6.8 for an effect built with 6.8, up to the version that master has until 6.9
    return built.majorVersion() == m_running.majorVersion() && built.minorVersion() == m_running.minorVersion();
}

//________________________________________________________________
void EffectLoader::look()
{
    // All folders anew, as one that was removed and is there again is another one. The last one
    // comes with the first effect that is installed, so the one above is watched too.
    if (const QStringList watched = m_watcher.directories(); !watched.isEmpty()) {
        m_watcher.removePaths(watched);
    }
    const QStringList folders = QCoreApplication::libraryPaths();
    for (const QString &folder : folders) {
        m_watcher.addPaths({folder + QLatin1String("/kwin/effects"), folder + QLatin1Char('/') + s_folder});
    }

    const QList<KPluginMetaData> found = KPluginMetaData::findPlugins(s_folder, [](const KPluginMetaData &data) {
        return data.pluginId() == s_name && !data.isStaticPlugin();
    });
    if (found.isEmpty()) {
        return; // it is not installed
    }
    const QFileInfo file(found.first().fileName());
    if (file.filePath() == m_path && file.lastModified() == m_changed) {
        return; // that was something else
    }
    m_path = file.filePath();
    m_changed = file.lastModified();
    ++m_updates;

    // (after an update this can still be what the one before was built with)
    const QVersionNumber built = builtWith(QPluginLoader(m_path));
    if (!willDo(built)) {
        return; // KWin is right not to load it
    }
    QString next = m_path;
    if (m_updates > 0) {
        if (othersWereReplaced()) {
            qWarning() << "Darkly: more of the system was updated, so the new effect is there after the next login";
            return;
        }
        // The library in memory is what one gets for every name that was used before. So for
        // each update there is another name, for the same file.
        next = s_folder + QLatin1Char('/') + QStringLiteral("./").repeated(m_updates) + s_name;
    }
    if ((m_updates > 0 || built != m_running) && !offer(next)) {
        return;
    }
    const QString before = std::exchange(m_used, next);

    // While KWin starts there are no effects yet, and it loads this one along with the others
    QObject *effects = QDBusConnection::sessionBus().objectRegisteredAt(QStringLiteral("/Effects"));
    if (!effects) {
        return;
    }
    bool loaded = false;
    QMetaObject::invokeMethod(effects, "isEffectLoaded", Q_RETURN_ARG(bool, loaded), Q_ARG(QString, s_name));
    const KConfigGroup settings = KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("Plugins"));
    const bool enabled = settings.readEntry(s_name + QLatin1String("Enabled"), found.first().isEnabledByDefault());
    if (loaded ? m_updates > 0 : enabled) {
        // when KWin is done with what it does now
        QMetaObject::invokeMethod(effects, [=, this] { load(effects, loaded, before); }, Qt::QueuedConnection);
    }
}

//________________________________________________________________
bool EffectLoader::offer(const QString &file) const
{
    // Qt looks whether it is a plugin for this version of Qt, and whether all of it is there.
    // If something is missing that it needs, it is not loaded at all. Without that hint KWin
    // would run until that is needed, and end there.
    QPluginLoader loader(file);
    loader.setLoadHints(QLibrary::ResolveAllSymbolsHint | QLibrary::PreventUnloadHint);
    if (!willDo(builtWith(loader))) {
        return false;
    }
    if (!loader.load()) {
        qWarning() << "Darkly:" << loader.errorString();
        return false;
    }
    QLibrary library(loader.fileName());
    const auto instance = reinterpret_cast<QtPluginInstanceFunction>(library.resolve("qt_plugin_instance"));
    const auto metaData = reinterpret_cast<QtPluginMetaDataFunction>(library.resolve("qt_plugin_query_metadata_v2"));
    if (!instance || !metaData) {
        return false;
    }
    kRegisterStaticPluginFunction(s_name, s_folder, QStaticPlugin(instance, metaData));
    return true;
}

//________________________________________________________________
void EffectLoader::load(QObject *effects, bool instead, const QString &before)
{
    if (instead) {
        QMetaObject::invokeMethod(effects, "unloadEffect", Q_ARG(QString, s_name));
    }
    bool loaded = false;
    QMetaObject::invokeMethod(effects, "loadEffect", Q_RETURN_ARG(bool, loaded), Q_ARG(QString, s_name));
    if (instead && !loaded && offer(before)) {
        // the new one cannot work with this version of KWin, so on with the one before
        m_used = before;
        QMetaObject::invokeMethod(effects, "loadEffect", Q_ARG(QString, s_name));
    }
}

}
