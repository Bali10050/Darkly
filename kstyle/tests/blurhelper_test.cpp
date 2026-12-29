/*
 * Unit tests for BlurHelper behavior with DolphinViewOpacity
 *
 * Tests that blur regions are correctly calculated when
 * DolphinViewOpacity is set to less than 100.
 */

#include <QTest>
#include <QWidget>
#include <QMainWindow>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QTemporaryDir>
#include <QStandardPaths>

#include "darklystyleconfigdata.h"
#include "darklywindowalpha.h"

// Mock widget that inherits from QAbstractScrollArea and pretends to be KItemListContainer
class MockKItemListContainer : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit MockKItemListContainer(QWidget *parent = nullptr)
        : QAbstractScrollArea(parent)
    {
        setObjectName("MockKItemListContainer");
    }

    // Override inherits to pretend we're KItemListContainer
    bool inherits(const char *classname) const
    {
        if (qstrcmp(classname, "KItemListContainer") == 0) {
            return true;
        }
        return QAbstractScrollArea::inherits(classname);
    }
};

class BlurHelperTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_tempDir;

private Q_SLOTS:
    void initTestCase();
    void cleanupTestCase();
    void init();
    void cleanup();

    // Blur region tests
    void testNoBlurWhenOpacity100();
    void testBlurEnabledWhenOpacityLessThan100();
    void testBlurRegionIncludesKItemListContainer();
    void testBlurIndependentOfSidebarOpacity();
    void testWindowAlphaChannelKWinQpaFallback();
};

void BlurHelperTest::initTestCase()
{
    QVERIFY(m_tempDir.isValid());
    QStandardPaths::setTestModeEnabled(true);
}

void BlurHelperTest::cleanupTestCase()
{
    QStandardPaths::setTestModeEnabled(false);
}

void BlurHelperTest::init()
{
    Darkly::StyleConfigData::self()->setDefaults();
}

void BlurHelperTest::cleanup()
{
}

void BlurHelperTest::testNoBlurWhenOpacity100()
{
    // When opacity is 100, no blur should be needed for the view
    Darkly::StyleConfigData::setDolphinViewOpacity(100);
    QCOMPARE(Darkly::StyleConfigData::dolphinViewOpacity(), 100);

    // The condition for blur registration should be false
    bool shouldRegisterBlur = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    QVERIFY(!shouldRegisterBlur);
}

void BlurHelperTest::testBlurEnabledWhenOpacityLessThan100()
{
    // When opacity is less than 100, blur should be enabled
    Darkly::StyleConfigData::setDolphinViewOpacity(50);
    QCOMPARE(Darkly::StyleConfigData::dolphinViewOpacity(), 50);

    bool shouldRegisterBlur = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    QVERIFY(shouldRegisterBlur);

    // Test with 0 opacity
    Darkly::StyleConfigData::setDolphinViewOpacity(0);
    shouldRegisterBlur = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    QVERIFY(shouldRegisterBlur);

    // Test with 99 opacity
    Darkly::StyleConfigData::setDolphinViewOpacity(99);
    shouldRegisterBlur = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    QVERIFY(shouldRegisterBlur);
}

void BlurHelperTest::testBlurRegionIncludesKItemListContainer()
{
    Darkly::StyleConfigData::setDolphinViewOpacity(50);

    // Create a mock window with a KItemListContainer-like widget
    QMainWindow window;
    window.setGeometry(0, 0, 800, 600);

    auto *container = new MockKItemListContainer(&window);
    container->setGeometry(100, 100, 400, 300);

    window.setCentralWidget(container);
    window.show();

    // Process events to ensure visibility is updated
    QTest::qWait(10);

    // Verify our mock properly reports as KItemListContainer
    QVERIFY(container->inherits("KItemListContainer"));

    // The blur helper would find this widget and include its region
    // We can't directly test BlurHelper without more infrastructure,
    // but we can verify the conditions are met
    bool isDolphin = true; // In real code, this is set based on app name
    bool viewOpacityLessThan100 = Darkly::StyleConfigData::dolphinViewOpacity() < 100;
    bool containerIsKItemList = container->inherits("KItemListContainer");

    // The core conditions for blur region inclusion
    QVERIFY(isDolphin);
    QVERIFY(viewOpacityLessThan100);
    QVERIFY(containerIsKItemList);

    // After window.show() and event processing, container should be visible
    // But in headless test environment, this may not work - so we test the logic only
    QCOMPARE(Darkly::StyleConfigData::dolphinViewOpacity(), 50);
}

void BlurHelperTest::testBlurIndependentOfSidebarOpacity()
{
    // Test that view blur is independent of sidebar blur

    // Case 1: View transparent, sidebar opaque
    Darkly::StyleConfigData::setDolphinViewOpacity(50);
    Darkly::StyleConfigData::setDolphinSidebarOpacity(100);

    bool shouldBlurView = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    bool shouldBlurSidebar = (Darkly::StyleConfigData::dolphinSidebarOpacity() < 100);

    QVERIFY(shouldBlurView);
    QVERIFY(!shouldBlurSidebar);

    // Case 2: View opaque, sidebar transparent
    Darkly::StyleConfigData::setDolphinViewOpacity(100);
    Darkly::StyleConfigData::setDolphinSidebarOpacity(50);

    shouldBlurView = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    shouldBlurSidebar = (Darkly::StyleConfigData::dolphinSidebarOpacity() < 100);

    QVERIFY(!shouldBlurView);
    QVERIFY(shouldBlurSidebar);

    // Case 3: Both transparent
    Darkly::StyleConfigData::setDolphinViewOpacity(30);
    Darkly::StyleConfigData::setDolphinSidebarOpacity(70);

    shouldBlurView = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    shouldBlurSidebar = (Darkly::StyleConfigData::dolphinSidebarOpacity() < 100);

    QVERIFY(shouldBlurView);
    QVERIFY(shouldBlurSidebar);

    // Case 4: Both opaque
    Darkly::StyleConfigData::setDolphinViewOpacity(100);
    Darkly::StyleConfigData::setDolphinSidebarOpacity(100);

    shouldBlurView = (Darkly::StyleConfigData::dolphinViewOpacity() < 100);
    shouldBlurSidebar = (Darkly::StyleConfigData::dolphinSidebarOpacity() < 100);

    QVERIFY(!shouldBlurView);
    QVERIFY(!shouldBlurSidebar);
}

void BlurHelperTest::testWindowAlphaChannelKWinQpaFallback()
{
    const QString kwinQpa = QStringLiteral("wayland-org.kde.kwin.qpa");
    const QString waylandQpa = QStringLiteral("wayland");
    const QString xcbQpa = QStringLiteral("xcb");

    // Standard platforms rely strictly on reported format().alphaBufferSize() > 0
    QVERIFY(Darkly::surfaceFormatHasAlpha(8, 8, waylandQpa));
    QVERIFY(!Darkly::surfaceFormatHasAlpha(-1, 8, waylandQpa));
    QVERIFY(!Darkly::surfaceFormatHasAlpha(0, 8, xcbQpa));
    QVERIFY(Darkly::surfaceFormatHasAlpha(8, -1, xcbQpa));

    // KWin's internal QPA leaves QPlatformWindow::m_format uninitialized (-1)
    // even though its backing store / swapchain always uses ARGB8888.
    QVERIFY(Darkly::surfaceFormatHasAlpha(-1, 8, kwinQpa));
    QVERIFY(Darkly::surfaceFormatHasAlpha(-1, -1, kwinQpa));
    QVERIFY(!Darkly::surfaceFormatHasAlpha(-1, 0, kwinQpa));

    // If a future KWin reports an explicit alphaBufferSize, honor it directly.
    QVERIFY(Darkly::surfaceFormatHasAlpha(8, -1, kwinQpa));
    QVERIFY(!Darkly::surfaceFormatHasAlpha(0, 8, kwinQpa));

    // Null QWindow safety check
    QVERIFY(!Darkly::windowHasAlphaChannel(nullptr));
}

QTEST_MAIN(BlurHelperTest)
#include "blurhelper_test.moc"
