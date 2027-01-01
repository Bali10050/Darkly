/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "popupwindow.h"

#include "windowitems.h"

#include <KWindowSystem>

#include <QCursor>
#include <QPointerEvent>
#include <QQmlContext>
#include <QQmlProperty>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QScreen>
#include <QSignalBlocker>
#include <QTimerEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace Darkly
{

namespace
{

//* true if an item is inside of a popup that is fading out
bool isFadingOut(const QQuickItem *item)
{
    for (; item; item = item->parentItem()) {
        if (item->inherits("QQuickPopupItem")) {
            const auto transition = item->parent()->property("exit").value<QObject *>();
            if (transition && transition->property("running").toBool()) {
                return true;
            }
        }
    }
    return false;
}

}

//______________________________________________________________
void PopupWindow::setPopup(QObject *popup)
{
    if (m_popup == popup) {
        return;
    }
    if (m_item) {
        disconnect(m_item, nullptr, this, nullptr);
    }
    if (m_popup) {
        disconnect(m_popup, nullptr, this, nullptr);
    }

    m_popup = popup;
    m_item = nullptr;
    if (m_popup) {
        // there is no public class for popups
        connect(m_popup, SIGNAL(parentChanged()), this, SLOT(updateParent()));
        connect(m_popup, SIGNAL(visibleChanged()), this, SLOT(updateAvailable()));
    }
    const QObjectList children = popup ? popup->children() : QObjectList();
    for (QObject *child : children) {
        // there are no public classes for the item and the window of a popup
        if (child->inherits("QQuickPopupItem")) {
            m_item = qobject_cast<QQuickItem *>(child);
            connect(m_item, &QQuickItem::windowChanged, this, &PopupWindow::updateWindow);
        }
    }
    updateWindow(m_item ? m_item->window() : nullptr);
    updateParent();
    Q_EMIT popupChanged();
}

void PopupWindow::updateParent()
{
    if (m_parentItem) {
        disconnect(m_parentItem, &QQuickItem::windowChanged, this, &PopupWindow::updateParent);
    }
    m_parentItem = m_popup ? m_popup->property("parent").value<QQuickItem *>() : nullptr;
    if (m_parentItem) {
        connect(m_parentItem, &QQuickItem::windowChanged, this, &PopupWindow::updateParent);
    }

    if (m_parentSurface) {
        disconnect(m_parentSurface, nullptr, this, nullptr);
    }
    m_parentSurface = m_parentItem ? WindowSurface::of(m_parentItem->window()) : nullptr;
    if (m_parentSurface) {
        connect(m_parentSurface, &WindowSurface::waitingChanged, this, &PopupWindow::updateAvailable);
    }
    updateAvailable();
}

void PopupWindow::updateAvailable()
{
    // see QQuickPopupPrivate::adjustPopupItemParentAndWindow, the window would not be closed anymore
    if (m_popup && m_popup->property("visible").toBool()) {
        return;
    }
    const bool available = !m_parentSurface || !m_parentSurface->isWaiting();
    if (m_available != available) {
        m_available = available;
        Q_EMIT availableChanged();
    }
}

void PopupWindow::updateWindow(QQuickWindow *window)
{
    if (m_window) {
        m_window->removeEventFilter(this);
        disconnect(m_window, nullptr, this, nullptr);
    }

    if (m_blockedWindow) {
        m_blockedWindow->removeEventFilter(this);
        m_blockedWindow = nullptr;
    }

    m_timer.stop();
    m_waitingEvents.clear();
    m_window = window && window->inherits("QQuickPopupWindow") ? window : nullptr;
    if (!m_window) {
        return;
    }

    // This happens each time the popup is opened. If it belongs to a dialog that is about to disappear, its parent item can already be gone
    // as soon as the window is visible, and Qt crashes. It does not show windows without a parent
    const auto parentItem = m_popup->property("parent").value<QQuickItem *>();
    if (isFadingOut(parentItem)) {
        m_window->setTransientParent(nullptr);
        QMetaObject::invokeMethod(m_popup, "close", Qt::QueuedConnection);
        return;
    }
    if (!m_window->transientParent() && parentItem) {
        QWindow *parentWindow = parentItem->window();
        while (parentWindow && parentWindow->parent()) {
            parentWindow = parentWindow->parent();
        }
        m_window->setTransientParent(parentWindow);
    }

    // the platform does not know about the window yet if this signal is emitted
    connect(m_window, &QWindow::visibleChanged, this, [this](const bool visible) {
        if (visible) {
            prepare();
        }
    });
    m_window->installEventFilter(this);
    if (KWindowSystem::isPlatformWayland()) {
        connect(m_window, &QWindow::heightChanged, this, [this]() {
            if (m_window->isVisible()) {
                m_timer.start(50, this);
            }
        });
    }
}

void PopupWindow::setMaximumHeight(const int height)
{
    if (m_maximumHeight != height) {
        m_maximumHeight = height;
        Q_EMIT maximumHeightChanged();
    }
}

void PopupWindow::prepare()
{
    // The window of a modal popup is modal as well, and blocks all others of the application. Kwi disables its actions while this is the
    // case, and the items of the menu that is about to open together with them. The window of a QMenu is never modal, because popups get
    // all clicks anyway. This has no effect before the window is shown, and some versions of Qt only set it after updateWindow()
    m_window->setModality(Qt::NonModal);

    const auto parentItem = m_popup ? m_popup->property("parent").value<QQuickItem *>() : nullptr;
    if (!m_item || !parentItem || !parentItem->window()) {
        return;
    }

    // the contents of a QQuickWidget are in a window as well, but nobody can see it
    QPoint offset;
    QWindow *parentWindow = QQuickRenderControl::renderWindowFor(parentItem->window(), &offset);
    if (parentWindow) {
        m_window->setTransientParent(parentWindow);
    } else {
        parentWindow = parentItem->window();
    }

    // unlike clicks, wheel events are not sent to the popup first, see eventFilter()
    if (m_popup->property("modal").toBool()) {
        m_blockedWindow = parentWindow;
        m_blockedWindow->installEventFilter(this);
    }

    const int screenHeight = parentWindow->screen() ? parentWindow->screen()->availableGeometry().height() : 0;
    if (m_screenHeight != screenHeight) {
        m_screenHeight = screenHeight;
        setMaximumHeight(screenHeight > 0 ? screenHeight : std::numeric_limits<int>::max());
    }

    // popups without a window inherit the direction of the layout from the items around them
    const QString mirroring(QStringLiteral("LayoutMirroring.enabled"));
    const bool isMirrored = QQmlProperty::read(parentItem, mirroring, qmlContext(this)).toBool();
    if (m_item->property("mirrored").toBool() != isMirrored) {
        QQmlProperty::write(m_item, QStringLiteral("LayoutMirroring.childrenInherit"), true, qmlContext(this));
        QQmlProperty::write(m_item, mirroring, isMirrored, qmlContext(this));
    }

    m_requestedHeight = 0;
    m_isPressed = false;
    m_item->setVisible(true);
    Q_EMIT aboutToShow();
    if (!m_popup || !m_item || !m_window) {
        return;
    }

    // The window has the size of the popup from before it was inside of the window. It is updated by these signals, but only if the size
    // does not depend on something else
    QMetaObject::invokeMethod(m_popup, "implicitWidthChanged");
    QMetaObject::invokeMethod(m_popup, "implicitHeightChanged");
    m_item->setSize(m_window->size());

    correctPosition();
    if (KWindowSystem::isPlatformWayland()) {
        updatePlacement(parentItem, parentWindow, offset);
    } else {
        // this moves the window, it would only happen after it is visible otherwise
        m_item->ensurePolished();
    }
}

QObject *PopupWindow::rootPopup() const
{
    QObject *root = m_popup;
    if (root && root->inherits("QQuickMenu")) {
        for (QObject *parent = root->parent(); parent; parent = parent->parent()) {
            if (parent->inherits("QQuickMenu")) {
                root = parent;
            }
        }
    }
    return root;
}

QPointF PopupWindow::requestedPosition()
{
    // The position of a popup is the one of its window, and there is no property for the one that was requested. But popups without a
    // window are moved there. All menus have the type of the first one
    QObject *root = rootPopup();
    const auto setType = [root](const QVariant &type) {
        const QSignalBlocker blocker(root);
        root->setProperty("popupType", type);
    };
    const QVariant type = root->property("popupType");
    setType(0);
    m_item->ensurePolished();
    setType(type);

    const QPointF position = m_item->position();
    m_item->setPosition(QPointF());
    return position;
}

void PopupWindow::correctPosition()
{
    const auto parentItem = m_popup ? m_popup->property("parent").value<QQuickItem *>() : nullptr;
    QPoint offset;
    const QWindow *widgetWindow = m_item && parentItem && parentItem->window() ? QQuickRenderControl::renderWindowFor(parentItem->window(), &offset) : nullptr;
    if (!widgetWindow) {
        return;
    }

    const QPointF cursor(widgetWindow->mapFromGlobal(QCursor::pos()));
    if ((parentItem->mapToScene(requestedPosition()) - cursor).manhattanLength() < 2) {
        const QPointF position(parentItem->mapFromScene(cursor - offset));
        m_popup->setProperty("x", position.x());
        m_popup->setProperty("y", position.y());
    }
}

void PopupWindow::updatePlacement(const QQuickItem *parentItem, const QWindow *parentWindow, const QPoint &offset)
{
    const QRectF parent = parentItem->mapRectToScene(parentItem->boundingRect()).translated(offset);
    QRectF popup(parentItem->mapToScene(requestedPosition()) + offset, m_window->size());

    // Menus of buttons, lists of comboboxes and tooltips are below or above of their parent item. The ones that have been opened at the
    // cursor are not
    constexpr qreal maximumDistance = 16;
    const auto isNext = [&](const qreal distance) {
        return distance >= -2 && distance <= maximumDistance && popup.left() < parent.right() && popup.right() > parent.left();
    };
    const qreal distanceBelow(popup.top() - parent.bottom());
    const qreal distanceAbove(parent.top() - popup.bottom());
    const bool isSubMenu(parentItem->property("subMenu").value<QObject *>() == m_popup);
    const bool isBelow(!isSubMenu && isNext(distanceBelow));
    const bool isAbove(!isSubMenu && !isBelow && isNext(distanceAbove));

    // Items are at the other side in a right-to-left layout, but Qt opens the menus of a menubar at the left of its items nevertheless. The
    // ones of QtWidgets have the right position
    bool isAtRight(false);
    if (isBelow || isAbove) {
        const bool isAtLeft(std::abs(popup.left() - parent.left()) < 1);
        if (isAtLeft && m_item->property("mirrored").toBool()) {
            popup.moveRight(parent.right());
        }
        isAtRight = std::abs(popup.right() - parent.right()) < 1 && std::abs(popup.left() - parent.left()) >= 1;
    }

    // One side of this rectangle is where the popup starts. The other one is used if there is not enough space
    QPointF start(popup.topLeft());
    QPointF end(start + QPointF(1, 1));
    Qt::Edges anchor(Qt::TopEdge | Qt::LeftEdge);
    Qt::Edges gravity(Qt::BottomEdge | Qt::RightEdge);

    // see xdg_positioner.constraint_adjustment
    enum Adjustment {
        SlideX = 1,
        SlideY = 2,
        FlipX = 4,
        FlipY = 8,
        ResizeX = 16,
        ResizeY = 32,
    };
    uint adjustment(SlideX | SlideY | ResizeX | ResizeY);

    if (isSubMenu) {
        // it can be on both sides of its parent
        adjustment |= FlipX;
        if (popup.center().x() < parent.center().x()) {
            start.setX(popup.right());
            end.setX(parent.right());
            gravity = Qt::BottomEdge | Qt::LeftEdge;
        } else {
            start.setX(parent.left());
            end.setX(popup.left());
            anchor = Qt::TopEdge | Qt::RightEdge;
        }
    } else {
        adjustment |= FlipY;
        if (isBelow) {
            start.setY(parent.top() - distanceBelow);
            end.setY(popup.top());
            anchor = Qt::BottomEdge | Qt::LeftEdge;
        } else if (isAbove) {
            start.setY(popup.bottom());
            end.setY(parent.bottom() + distanceAbove);
            gravity = Qt::TopEdge | Qt::RightEdge;
        }

        // it stays there if the width changes
        if (isAtRight) {
            start.setX(popup.right() - 1);
            end.setX(popup.right());
            anchor ^= Qt::LeftEdge | Qt::RightEdge;
            gravity ^= Qt::LeftEdge | Qt::RightEdge;
        }
    }

    // the rectangle has to be inside of the parent window
    const auto limit = [](const qreal start, const qreal end, const bool isAtEnd, const int size) {
        const int position(qRound(isAtEnd ? end : start));
        const int limited(isAtEnd ? qBound(1, position, qMax(1, size)) : qBound(0, position, qMax(0, size - 1)));
        struct Range {
            int start;
            int length;
            int offset;
        };
        if (isAtEnd) {
            const int other(qBound(0, qRound(start), limited - 1));
            return Range{other, limited - other, position - limited};
        }
        return Range{limited, qBound(limited + 1, qRound(end), qMax(limited + 1, size)) - limited, position - limited};
    };
    const auto x = limit(start.x(), end.x(), anchor.testFlag(Qt::RightEdge), parentWindow->width());
    const auto y = limit(start.y(), end.y(), anchor.testFlag(Qt::BottomEdge), parentWindow->height());

    // these are the ones that other libraries of KDE use for this purpose too
    m_window->setProperty("_q_waylandPopupAnchorRect", QRect(x.start, y.start, x.length, y.length));
    m_window->setProperty("_q_waylandPopupAnchor", QVariant::fromValue(anchor));
    m_window->setProperty("_q_waylandPopupGravity", QVariant::fromValue(gravity));
    m_window->setProperty("_q_waylandPopupOffset", QPoint(x.offset, y.offset));
    m_window->setProperty("_q_waylandPopupConstraintAdjustment", adjustment);

    // Qt sends an enter event to the window as soon as it is shown. The item at a wrong position would be highlighted otherwise
    m_window->setPosition((popup.topLeft() + parentWindow->mapToGlobal(QPoint())).toPoint());
}

bool PopupWindow::isOutside(const QPointerEvent *event) const
{
    const QEventPoint &point = event->points().constFirst();
    const QPoint position(point.globalPosition().toPoint());
    bool isInside(false);
    for (const QWindow *window = m_window; window && window->inherits("QQuickPopupWindow"); window = window->transientParent()) {
        isInside |= window->geometry().contains(position);
    }
    if (isInside && !event->isEndEvent()) {
        return false;
    }

    // the item that the first menu belongs to, for example a button
    const QObject *popup = m_popup;
    const QQuickItem *parentItem = nullptr;
    while (popup) {
        parentItem = popup->property("parent").value<QQuickItem *>();
        const bool isSubMenu(parentItem && parentItem->property("subMenu").value<QObject *>() == popup);
        const QObject *menu = isSubMenu ? parentItem->property("menu").value<QObject *>() : nullptr;
        if (!menu) {
            break;
        }
        popup = menu;
    }
    QPoint offset;
    const QWindow *widgetWindow = parentItem && parentItem->window() ? QQuickRenderControl::renderWindowFor(parentItem->window(), &offset) : nullptr;

    if (event->isBeginEvent()) {
        const QWindow *window = widgetWindow ? widgetWindow : parentItem ? parentItem->window() : nullptr;
        if (!window) {
            return false;
        }
        const QPointF scenePosition(window->mapFromGlobal(position) - offset);
        const auto contains = [&scenePosition](const QQuickItem *item) {
            return item->contains(item->mapFromScene(scenePosition));
        };

        // The items of a menubar close their menu if they are pressed again, but Qt only tells the menu about it, which stays open
        if (parentItem->inherits("QQuickMenuBarItem") && parentItem->parentItem()) {
            const QList<QQuickItem *> items = parentItem->parentItem()->childItems();
            return std::any_of(items.cbegin(), items.cend(), [&contains](const QQuickItem *item) {
                return item->inherits("QQuickMenuBarItem") && item->isVisible() && contains(item);
            });
        }

        // Menus stay open if their button is pressed, because it closes them on its own. The position is wrong in a QQuickWidget, see
        // correctPosition(), so that Qt would close the menu, and the button would open it again
        constexpr int closeOnPressOutside = 1;
        return widgetWindow && !(popup->property("closePolicy").toInt() & closeOnPressOutside) && contains(parentItem);
    }

    // Qt sends the other events to the item that has been pressed, even if this is in another window, but with the position in the popup.
    // The button does not notice that it has been clicked then. Items of a menubar are different, because the pointer can be moved from
    // there to other items
    if (const auto item = qobject_cast<const QQuickItem *>(event->exclusiveGrabber(point))) {
        return !isInside && item->window() && !item->window()->inherits("QQuickPopupWindow") && !item->inherits("QQuickMenuBarItem");
    }

    // Items in a QQuickWidget are pressed by another device. If this has opened the menu, they are waiting for the end of it, even if the
    // pointer is inside of the menu now
    const bool isPressed(event->isEndEvent() || !event->isSinglePointEvent() || static_cast<const QSinglePointEvent *>(event)->buttons());
    return widgetWindow && isPressed && !m_isPressed;
}

bool PopupWindow::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::KeyRelease:
        // it could open a sub menu
        if (object == m_window && m_window->isVisible() && !m_window->isExposed()) {
            m_waitingEvents.emplace_back(event->clone());
            return true;
        }
        break;
    case QEvent::Expose:
        if (object == m_window && m_window->isExposed()) {
            for (std::unique_ptr<QEvent> &waitingEvent : std::exchange(m_waitingEvents, {})) {
                QCoreApplication::postEvent(m_window, waitingEvent.release());
            }
        }
        break;
    case QEvent::Wheel:
        // it must not be possible to scroll what is behind of a modal popup
        if (object == m_blockedWindow) {
            return true;
        }
        break;
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::MouseButtonRelease:
    case QEvent::TouchBegin:
    case QEvent::TouchUpdate:
    case QEvent::TouchEnd:
        if (object == m_window) {
            const auto pointerEvent = static_cast<const QPointerEvent *>(event);
            const bool outside(isOutside(pointerEvent));
            if (pointerEvent->isBeginEvent()) {
                m_isPressed = !outside;
            } else if (pointerEvent->isEndEvent()) {
                m_isPressed = false;
            }

            // the popup gets all of them first, and the parent window only if they have been ignored
            if (outside) {
                event->ignore();
                return true;
            }
        }
        break;
    default:
        break;
    }
    return QObject::eventFilter(object, event);
}

void PopupWindow::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_timer.timerId()) {
        QObject::timerEvent(event);
        return;
    }

    m_timer.stop();
    const int height = m_item ? qCeil(m_item->implicitHeight()) : 0;
    if (!m_window || !m_window->isVisible() || m_window->height() >= height) {
        return;
    }

    if (m_window->height() >= m_screenHeight / 2) {
        // The compositor made it smaller because there is not enough space, for example because of a panel
        setMaximumHeight(m_window->height());
    } else if (m_requestedHeight != height) {
        // it is the answer to an older request
        m_requestedHeight = height;
        QMetaObject::invokeMethod(m_popup, "implicitHeightChanged");
    }
}

}

#include "moc_popupwindow.cpp"
