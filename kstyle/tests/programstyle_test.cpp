/*
    SPDX-FileCopyrightText: 2026 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "programstyle.h"

#include <QCoreApplication>
#include <QProcessEnvironment>
#include <QTest>

#include <memory>

// Only the names of the next two classes are used, so that there is no need for the real ones
namespace Darkly
{

class Style : public QObject
{
    Q_OBJECT

public:
    using QObject::QObject;
};

}

class QQuickAbstractButton : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString text MEMBER m_text)

public:
    QQuickAbstractButton(const QString &text, QObject *parent)
        : QObject(parent)
        , m_text(text)
    {
    }

Q_SIGNALS:
    void released();
    void clicked();

private:
    QString m_text;
};

/**
 * Tests that only the program of the button gets the style, and that nothing else is different for it
 */
class ProgramStyleTest : public QObject
{
    Q_OBJECT

private:
    //* clicks a button, and returns the environment that a program gets if it is started by it
    static QProcessEnvironment click(const QString &text);

private Q_SLOTS:
    void cleanup();

    void testClick_data();
    void testClick();
    void testReleaseWithoutClick();
    void testOtherButton();
};

QProcessEnvironment ProgramStyleTest::click(const QString &text)
{
    QObject page;
    QQuickAbstractButton button(text, &page);

    // the code of the application
    QProcessEnvironment environment;
    connect(&button, &QQuickAbstractButton::clicked, &page, [&environment] {
        environment = QProcessEnvironment::systemEnvironment();
    });

    ProgramStyle style;
    style.addButton(&page, "Calibrate");
    Q_EMIT button.released();
    Q_EMIT button.clicked();
    return environment;
}

void ProgramStyleTest::cleanup()
{
    qunsetenv("QT_QUICK_CONTROLS_STYLE");
}

void ProgramStyleTest::testClick_data()
{
    QTest::addColumn<bool>("isDarkly");
    QTest::addColumn<QString>("variable");
    QTest::addColumn<QString>("style");

    QTest::newRow("Darkly") << true << QString() << "org.kde.darkly";
    QTest::newRow("other widget style") << false << QString() << QString();
    QTest::newRow("environment variable") << true << "org.kde.desktop" << "org.kde.desktop";
}

void ProgramStyleTest::testClick()
{
    QFETCH(bool, isDarkly);
    QFETCH(QString, variable);
    QFETCH(QString, style);

    // it is owned by the application
    const std::unique_ptr<QObject> widgetStyle(isDarkly ? new Darkly::Style(qApp) : new QObject(qApp));
    if (!variable.isEmpty()) {
        qputenv("QT_QUICK_CONTROLS_STYLE", variable.toLocal8Bit());
    }

    const QProcessEnvironment before = QProcessEnvironment::systemEnvironment();
    QProcessEnvironment expected = before;
    if (!style.isEmpty()) {
        expected.insert("QT_QUICK_CONTROLS_STYLE", style);
    }

    // this also includes PATH: it decides about which program is started
    QVERIFY(click("Calibrate") == expected);

    // it is already gone for everything that is started afterwards
    QVERIFY(QProcessEnvironment::systemEnvironment() == before);
}

void ProgramStyleTest::testReleaseWithoutClick()
{
    const Darkly::Style widgetStyle(qApp);
    const QProcessEnvironment before = QProcessEnvironment::systemEnvironment();

    QObject page;
    QQuickAbstractButton button("Calibrate", &page);
    ProgramStyle style;
    style.addButton(&page, "Calibrate");
    Q_EMIT button.released();
    QCoreApplication::processEvents();
    QVERIFY(QProcessEnvironment::systemEnvironment() == before);
}

void ProgramStyleTest::testOtherButton()
{
    const Darkly::Style widgetStyle(qApp);
    QVERIFY(click("Something else") == QProcessEnvironment::systemEnvironment());
}

QTEST_GUILESS_MAIN(ProgramStyleTest)

#include "programstyle_test.moc"
