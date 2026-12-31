/*
 * Unit tests for the selection of the style for Qt Quick Controls
 *
 * Tests that org.kde.darkly is only used instead of org.kde.desktop, and
 * only as long as Darkly is the widget style.
 */

#include <KConfigGroup>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickStyle>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

#include "darklyquickstyle.h"

class QuickStyleTest : public QObject
{
    Q_OBJECT

public:
    //* called before there is an application. Nothing else must decide about the style, no matter where the tests are running
    static void initMain()
    {
        qputenv("QT_QPA_PLATFORM", "offscreen");
        for (const char *variable : {"QT_QPA_PLATFORMTHEME", "XDG_CURRENT_DESKTOP", "QT_QUICK_CONTROLS_STYLE", "QT_STYLE_OVERRIDE"}) {
            qunsetenv(variable);
        }
    }

private:
    QTemporaryDir m_tempDir;

    //* creates a style that only has a button
    void createStyle(const QString &name);

    //* loads a QML file that imports the given module
    void load(const QString &module);

    //* changes the widget style in the settings
    void configure(const QString &widgetStyle);

    //* starts the calibration of HDR like System Settings. Returns the style in its environment, and its arguments
    QByteArray startCalibration();

private Q_SLOTS:
    void initTestCase();
    void cleanup();

    // has to be the first one, because Qt only decides once
    void testOtherPlatformTheme();

    void testKdePlatformTheme();
    void testApplicationSetsDesktopStyle();
    void testOtherStyles();
    void testEnvironmentVariable_data();
    void testEnvironmentVariable();
    void testStyleOverride();
    void testOtherWidgetStyle();
    void testApplicationReplacesWidgetStyle();
    void testSystemSettings_data();
    void testSystemSettings();
    void testOtherApplications();

    // has to be the last one, because the style can not be changed afterwards
    void testLoadedControls();
};

void QuickStyleTest::createStyle(const QString &name)
{
    const QDir dir(m_tempDir.filePath(QString(name).replace('.', '/')));
    QVERIFY(dir.mkpath("."));

    QFile qmldir(dir.filePath("qmldir"));
    QVERIFY(qmldir.open(QIODevice::WriteOnly));
    qmldir.write("module " + name.toUtf8() + "\nButton 1.0 Button.qml\n");

    QFile button(dir.filePath("Button.qml"));
    QVERIFY(button.open(QIODevice::WriteOnly));
    button.write("import QtQml\nQtObject {}\n");
}

void QuickStyleTest::load(const QString &module)
{
    static int count = 0;
    QFile file(m_tempDir.filePath(QString("Test%1.qml").arg(++count)));
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("import " + module.toUtf8() + "\nimport QtQml\nQtObject {}\n");
    file.close();

    QQmlEngine engine;
    const QQmlComponent component(&engine, file.fileName());
    QVERIFY2(component.isReady(), qPrintable(component.errorString()));
}

void QuickStyleTest::configure(const QString &widgetStyle)
{
    // like System Settings, which is another process
    KConfig config("kdeglobals", KConfig::SimpleConfig);
    config.group("KDE").writeEntry("widgetStyle", widgetStyle);
}

QByteArray QuickStyleTest::startCalibration()
{
    QProcess process;
    process.start("hdrcalibrator", {"HDMI-A-1", "with a space"});
    return process.waitForFinished() ? process.readAllStandardOutput().trimmed() : process.errorString().toUtf8();
}

void QuickStyleTest::initTestCase()
{
    QStandardPaths::setTestModeEnabled(true);
    configure("Breeze");

    QVERIFY(m_tempDir.isValid());
    createStyle("org.kde.darkly");
    createStyle("org.kde.desktop");
    qputenv("QML_IMPORT_PATH", m_tempDir.path().toLocal8Bit());

    // the one that is installed together with the style
    const QString programs = m_tempDir.filePath("org/kde/darkly/programs");
    QVERIFY(QDir().mkpath(programs));
    QVERIFY(QFile::copy(QFINDTESTDATA("../../qqc2/style/programs/hdrcalibrator"), programs + "/hdrcalibrator"));

    // the original
    QVERIFY(QDir().mkpath(m_tempDir.filePath("bin")));
    QFile original(m_tempDir.filePath("bin/hdrcalibrator"));
    QVERIFY(original.open(QIODevice::WriteOnly));
    original.write("#!/bin/sh\necho \"style: $QT_QUICK_CONTROLS_STYLE, $# arguments: $1, $2\"\n");
    original.close();

    for (const QString &program : {programs + "/hdrcalibrator", original.fileName()}) {
        QVERIFY(QFile::setPermissions(program, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
    }
    qputenv("PATH", QFile::encodeName(m_tempDir.filePath("bin")) + ':' + qgetenv("PATH"));
}

void QuickStyleTest::cleanup()
{
    configure("Breeze");
    Darkly::QuickStyle::unselect();
    qunsetenv("QT_QPA_PLATFORMTHEME");
    qunsetenv("QT_QUICK_CONTROLS_STYLE");
    QCoreApplication::setApplicationName("quickstyle_test6");
}

void QuickStyleTest::testOtherPlatformTheme()
{
    // applications can still decide about their style after the widget style has been created
    Darkly::QuickStyle::select();
    qputenv("QT_QUICK_CONTROLS_STYLE", "Material");
    QCOMPARE(QQuickStyle::name(), "Material");
}

void QuickStyleTest::testKdePlatformTheme()
{
    qputenv("QT_QPA_PLATFORMTHEME", "kde");
    QQuickStyle::setStyle("org.kde.desktop");

    Darkly::QuickStyle::select();
    QCOMPARE(QQuickStyle::name(), "org.kde.darkly");

    Darkly::QuickStyle::unselect();
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
}

void QuickStyleTest::testApplicationSetsDesktopStyle()
{
    // it does not matter which platform theme there is
    Darkly::QuickStyle::select();
    QQuickStyle::setStyle("org.kde.desktop");
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");

    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.darkly");

    Darkly::QuickStyle::unselect();
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
}

void QuickStyleTest::testOtherStyles()
{
    qputenv("QT_QPA_PLATFORMTHEME", "kde");
    for (const QString style : {"Material", "Fusion", "org.kde.breeze", "org.kde.union"}) {
        QQuickStyle::setStyle(style);
        Darkly::QuickStyle::select();
        load("QtQml");
        QCOMPARE(QQuickStyle::name(), style);

        Darkly::QuickStyle::unselect();
        QCOMPARE(QQuickStyle::name(), style);
    }
}

void QuickStyleTest::testEnvironmentVariable_data()
{
    // some applications set org.kde.desktop without looking at it
    QTest::addColumn<QString>("style");
    QTest::newRow("other style") << "org.kde.desktop";
    QTest::newRow("Darkly") << "org.kde.darkly";
}

void QuickStyleTest::testEnvironmentVariable()
{
    QFETCH(QString, style);
    qputenv("QT_QPA_PLATFORMTHEME", "kde");
    qputenv("QT_QUICK_CONTROLS_STYLE", style.toUtf8());
    QQuickStyle::setStyle("org.kde.desktop");

    Darkly::QuickStyle::select();
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), style);
}

void QuickStyleTest::testStyleOverride()
{
    // this is the name that Qt uses with QT_STYLE_OVERRIDE
    for (const QString style : {"Darkly", "darkly"}) {
        QQuickStyle::setStyle(style);
        Darkly::QuickStyle::select();
        load("QtQml");
        QCOMPARE(QQuickStyle::name(), "org.kde.darkly");

        // there is no other style that would work
        Darkly::QuickStyle::unselect();
        QCOMPARE(QQuickStyle::name(), "org.kde.darkly");
    }
}

void QuickStyleTest::testOtherWidgetStyle()
{
    Darkly::QuickStyle::select();
    Darkly::QuickStyle::unselect();

    QQuickStyle::setStyle("org.kde.desktop");
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
}

void QuickStyleTest::testApplicationReplacesWidgetStyle()
{
    // some applications always use Breeze and org.kde.desktop
    configure("Darkly");
    Darkly::QuickStyle::select();
    Darkly::QuickStyle::unselect();
    QQuickStyle::setStyle("org.kde.desktop");
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.darkly");

    // the user has chosen another one, and the application gets it from the platform theme
    configure("Breeze");
    Darkly::QuickStyle::unselect();
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");

    // the same without a change of the widget style, because the application has already replaced it
    configure("Darkly");
    Darkly::QuickStyle::select();
    Darkly::QuickStyle::unselect();
    configure("Breeze");
    QQuickStyle::setStyle("org.kde.desktop");
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
}

void QuickStyleTest::testSystemSettings_data()
{
    QTest::addColumn<QString>("application");
    QTest::newRow("System Settings") << "systemsettings";
    QTest::newRow("single page") << "kcmshell6";
}

void QuickStyleTest::testSystemSettings()
{
    QFETCH(QString, application);
    QCoreApplication::setApplicationName(application);
    const QByteArray path = qgetenv("PATH");

    // the calibration of HDR does not support QtWidgets, but it is a window of System Settings
    Darkly::QuickStyle::select();
    QCOMPARE(startCalibration(), "style: org.kde.darkly, 2 arguments: HDMI-A-1, with a space");

    // nothing else knows about it
    QVERIFY(qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_STYLE"));

    // this happens if there is another System Settings that has been started by this one
    Darkly::QuickStyle::select();
    qputenv("PATH", QFile::encodeName(m_tempDir.filePath("org/kde/darkly/programs")) + ':' + qgetenv("PATH"));
    QCOMPARE(startCalibration(), "style: org.kde.darkly, 2 arguments: HDMI-A-1, with a space");
    qputenv("PATH", qgetenv("PATH").sliced(m_tempDir.filePath("org/kde/darkly/programs:").size()));

    // the environment variable always has priority
    qputenv("QT_QUICK_CONTROLS_STYLE", "org.kde.desktop");
    QCOMPARE(startCalibration(), "style: org.kde.desktop, 2 arguments: HDMI-A-1, with a space");
    qunsetenv("QT_QUICK_CONTROLS_STYLE");

    Darkly::QuickStyle::unselect();
    QCOMPARE(startCalibration(), "style: , 2 arguments: HDMI-A-1, with a space");
    QCOMPARE(qgetenv("PATH"), path);
}

void QuickStyleTest::testOtherApplications()
{
    // terminals and launchers would pass it on to everything that is started by them
    QCoreApplication::setApplicationName("plasmashell");
    const QByteArray path = qgetenv("PATH");
    Darkly::QuickStyle::select();
    QCOMPARE(qgetenv("PATH"), path);
}

void QuickStyleTest::testLoadedControls()
{
    // Qt has a warning for this
    QTest::failOnWarning(QRegularExpression(".*"));

    qputenv("QT_QPA_PLATFORMTHEME", "kde");
    QQuickStyle::setStyle("org.kde.desktop");
    load("QtQuick.Controls");

    Darkly::QuickStyle::select();
    load("QtQml");
    QCOMPARE(QQuickStyle::name(), "org.kde.desktop");
}

QTEST_MAIN(QuickStyleTest)
#include "quickstyle_test.moc"
