#ifndef darklywindowalpha_h
#define darklywindowalpha_h

#include <QGuiApplication>
#include <QString>
#include <QWindow>

namespace Darkly
{

inline bool surfaceFormatHasAlpha(int formatAlphaBufferSize, int requestedAlphaBufferSize, const QString &platformName)
{
    if (formatAlphaBufferSize > 0) {
        return true;
    }

    // KWin's internal QPA plugin (wayland-org.kde.kwin.qpa) always allocates an
    // ARGB8888 backing store / swapchain for internal windows (such as the
    // titlebar UserActionsMenu), but leaves QPlatformWindow::m_format
    // uninitialized so window->format().alphaBufferSize() reports -1.
    if (formatAlphaBufferSize < 0 && platformName.compare(QLatin1String("wayland-org.kde.kwin.qpa"), Qt::CaseInsensitive) == 0) {
        return requestedAlphaBufferSize != 0;
    }

    return false;
}

inline bool windowHasAlphaChannel(const QWindow *window)
{
    if (!window) {
        return false;
    }

    return surfaceFormatHasAlpha(window->format().alphaBufferSize(), window->requestedFormat().alphaBufferSize(), QGuiApplication::platformName());
}

}

#endif
