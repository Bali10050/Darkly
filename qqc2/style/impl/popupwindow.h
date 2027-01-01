/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef POPUPWINDOW_H
#define POPUPWINDOW_H

#include <QBasicTimer>
#include <QPointer>
#include <QQuickItem>

#include <limits>
#include <memory>
#include <vector>

namespace Darkly
{

class WindowSurface;

/**
 * Prepares the window of a popup right before it is shown. This is only needed for popups with a window of their own.
 *
 * Qt shows the contents of the popup after the window. Their size is not final before they are visible, so a compositor would get requests
 * for many different sizes, and answer them later on. The last answer was not always the one with the right size.
 *
 * On Wayland, Qt also ignores the position of a popup. It is always below of its parent item, even if this is a menu that has been opened at
 * the cursor.
 *
 * Another problem is that buttons outside of the popup do not work properly as long as it is open, see eventFilter()
 *
 * A modal popup would also block all other windows of the application, which menus of widgets never do, see prepare()
 *
 * If the window with the parent item is not on the screen yet, Qt waits for this before it opens the popup. But it does not stop waiting, so
 * that the popup is opened again each time there is something new to show, even if it has already been deleted. See openPopup() in
 * qquickpopup.cpp. This must never happen, the popup has to stay inside of the window in this case. Sub menus always have the same type as
 * the first menu, so that they can only be opened as soon as this one is on the screen
 */
class PopupWindow : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QObject *popup READ popup WRITE setPopup NOTIFY popupChanged REQUIRED FINAL)

    //* there is no space for a window that is higher than this
    Q_PROPERTY(qreal maximumHeight READ maximumHeight NOTIFY maximumHeightChanged FINAL)

    //* false if the popup can not have a window right now. It does not change while the popup is open
    Q_PROPERTY(bool available READ isAvailable NOTIFY availableChanged FINAL)

public:
    using QObject::QObject;

    QObject *popup() const
    {
        return m_popup;
    }
    void setPopup(QObject *popup);

    /**
     * Menus can be opened at the cursor, but QQuickItem::mapFromGlobal returns a wrong position in a QQuickWidget. This is only necessary for
     * menus that do not have a window
     */
    Q_INVOKABLE void correctPosition();

    qreal maximumHeight() const
    {
        return m_maximumHeight;
    }

    bool isAvailable() const
    {
        return m_available;
    }

Q_SIGNALS:
    void popupChanged();
    void maximumHeightChanged();
    void availableChanged();

    //* the contents are visible, but the window is not. Whatever has an influence on the size has to be updated now
    void aboutToShow();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;
    void timerEvent(QTimerEvent *event) override;

private Q_SLOTS:
    void updateParent();
    void updateAvailable();

private:
    void updateWindow(QQuickWindow *window);
    void prepare();
    void setMaximumHeight(int height);

    //* the popup that decides whether it has a window, see QQuickMenuPrivate::rootMenu
    QObject *rootPopup() const;

    //* tell a Wayland compositor where the popup should be
    void updatePlacement(const QQuickItem *parentItem, const QWindow *parentWindow, const QPoint &offset);
    QPointF requestedPosition();

    //* true if the item in the parent window gets this event instead of the popup
    bool isOutside(const QPointerEvent *event) const;
    bool m_isPressed = false;

    QPointer<QObject> m_popup;
    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_window;

    //* the window behind of a modal popup, as long as it is open
    QPointer<QWindow> m_blockedWindow;

    QPointer<QQuickItem> m_parentItem;
    QPointer<WindowSurface> m_parentSurface;
    bool m_available = true;

    int m_maximumHeight = std::numeric_limits<int>::max();
    int m_screenHeight = 0;

    //* keys that have been pressed before the window is on the screen
    std::vector<std::unique_ptr<QEvent>> m_waitingEvents;

    //* used to notice windows that do not fit
    QBasicTimer m_timer;
    int m_requestedHeight = 0;
};

}

#endif
