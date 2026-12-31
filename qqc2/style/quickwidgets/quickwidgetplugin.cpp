/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "framedriver.h"
#include "quickwidgetinterface.h"

#include <QApplication>
#include <QQuickWidget>
#include <QQuickWindow>

namespace Darkly
{

class QuickWidgetPlugin : public QObject, public QuickWidgetInterface
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID DarklyQuickWidgetInterface_iid)
    Q_INTERFACES(Darkly::QuickWidgetInterface)

public:
    bool removeBackground(QQuickWindow *window) override
    {
        QQuickWidget *widget = widgetOf(window);
        if (!widget || !widget->testAttribute(Qt::WA_AlwaysStackOnTop)) {
            return false;
        }
        widget->setAttribute(Qt::WA_AlwaysStackOnTop, false);
        widget->window()->update();
        return true;
    }

    bool synchronizeAnimations(QQuickWindow *window) override
    {
        // the other render loops do not have a clock of their own
        const bool isThreaded = qgetenv("QSG_RENDER_LOOP") != "basic" && QQuickWindow::sceneGraphBackend() != QLatin1String("software");
        QQuickWidget *widget = widgetOf(window);
        if (!isThreaded || !widget) {
            return false;
        }
        static auto driver = new FrameDriver(qApp);
        driver->addWidget(widget);
        return true;
    }

private:
    static QQuickWidget *widgetOf(const QQuickWindow *window)
    {
        const QWidgetList widgets = QApplication::allWidgets();
        for (QWidget *widget : widgets) {
            const auto quickWidget = qobject_cast<QQuickWidget *>(widget);
            if (quickWidget && quickWidget->quickWindow() == window) {
                return quickWidget;
            }
        }
        return nullptr;
    }
};

}

#include "quickwidgetplugin.moc"
