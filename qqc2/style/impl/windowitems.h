/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef WINDOWITEMS_H
#define WINDOWITEMS_H

#include "painteditem.h"

#include <QBasicTimer>
#include <QHash>
#include <QQuickWindow>
#include <QSet>

namespace Darkly
{

class TextShift;
class WindowBackground;

/**
 * What is behind the contents of a window. There is one object for each of them.
 *
 * The color of the window can be translucent if the color scheme has an alpha channel. Bars can be translucent as well, which means
 * that the background of the window must have a hole at their position. The compositor blurs whatever is visible then
 */
class WindowSurface : public QObject
{
    Q_OBJECT

public:
    static WindowSurface *of(QQuickWindow *window);
    ~WindowSurface() override;

    //* the color that has been requested by the application. The actual one is transparent if something else paints it
    QColor color() const;

    /**
     * The color that is visible if there are no contents, but not at the position of a translucent bar. Pages can have an opacity of their
     * own. It is invalid if the background is not known, which is the case for the windows of popups
     */
    QColor visibleColor(bool isPage = true) const;

    /**
     * What has to be below of something with the given color. If this is the color of a window, the result of both must be as translucent
     * as the window. It must not be visible that there are several backgrounds
     */
    QColor colorBelow(const QColor &color) const;

    /**
     * What is visible in the background of an item, including what is below of it.
     *
     * \param color of this background
     */
    QColor pageColor(const QQuickItem *item, const QColor &color) const;

    //* there can only be holes if something paints the background around them
    void addBackground(WindowBackground *background);
    void removeBackground(WindowBackground *background);

    //* what the background must not paint, in coordinates of the window. There are only holes if cutouts are not supported
    QList<QRectF> holes() const;

    /**
     * Find out which part of the window has the given item as its background.
     *
     * \param size of the item
     * \param set colors of the item
     */
    StyleManager::Area areaOf(const QQuickItem *item, const QSizeF &size, StyleManager::Theme::ColorSet set) const;

    /**
     * Same for the closest background below of an item.
     *
     * \param set only return the area if the background has these colors. With an opaque color scheme, an item with the same ones would not
     * be visible on top of it. It must not be different if the background is translucent, so that both need the same opacity
     */
    StyleManager::Area areaBelow(const QQuickItem *item, std::optional<StyleManager::Theme::ColorSet> set = {}) const;

    //* same as StyleManager::opacity, but it also depends on the state of the window
    std::optional<qreal> opacity(StyleManager::Area area) const;

    /**
     * Has to be called for all items with an opacity of their own.
     *
     * \param source the item with the geometry, or nullptr if it is not translucent anymore
     */
    void setTranslucent(QQuickItem *item, const QQuickItem *source, qreal opacity = 1);

    //* false if the window has been created without an alpha channel
    bool supportsTranslucency() const;

    //* false if it is not possible to replace what is below of an item, see CutoutNode
    bool supportsCutouts() const;

    //* true if the window does not show its own color
    bool needsBackground() const;

    //* This is about the window around of it for a QQuickWidget. A window that is not visible yet counts as active
    bool isActive() const;

    //* true if the window has already been shown, but it is not on the screen yet, or not anymore
    bool isWaiting() const
    {
        return m_waiting;
    }

    //* true for a QQuickWidget with animations that are advanced once per frame, see FrameDriver
    bool isSynchronized() const
    {
        return m_synchronized;
    }

    //* has to be called if the device pixel ratio has changed
    void updateTextShift();

Q_SIGNALS:
    void changed();
    void activeChanged();
    void waitingChanged();

protected:
    void timerEvent(QTimerEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    explicit WindowSurface(QQuickWindow *window);

    //* True for the pages of System Settings, as long as they are on top of the background of the window. See QuickWidgetInterface
    bool isConfigModule() const;

    //* false if an application uses another color for its window
    bool hasThemeColor() const;

    //* a translucent rectangle with the color of the theme, which some applications have instead of a color of the window
    QQuickItem *customBackground() const;

    QPalette::ColorGroup colorGroup() const;

    void updateWaiting();
    void updateRenderWindow();
    void updateWidget();
    void updateTranslucentItems();
    void updateColor();
    void updateBackground();
    void updateBlur();
    void requestBlur();
    QRegion blurRegion() const;
    void update();

    static QHash<const QQuickWindow *, WindowSurface *> s_surfaces;
    QQuickWindow *const m_window;
    QColor m_color;
    QSet<WindowBackground *> m_backgrounds;
    QPointer<WindowBackground> m_ownBackground; ///< for windows that have none
    QPointer<QQuickItem> m_customBackground;
    QPointer<TextShift> m_textShift;
    QPointer<QWindow> m_renderWindow; ///< the window with the QQuickWidget
    //* position of the items, which can belong to another one
    struct TranslucentItem {
        const QQuickItem *source;
        QRectF rect;
        qreal opacity;
    };
    QHash<QQuickItem *, TranslucentItem> m_translucentItems;
    QMetaObject::Connection m_frameConnection;
    std::optional<QRegion> m_blurRegion;
    QBasicTimer m_blurTimer;
    bool m_blurred = false;
    bool m_replacesWidget = false; ///< true if this is a QQuickWidget without a background below of it
    bool m_synchronized = false;
    bool m_waiting = false;
    bool m_colorReplaced = false;
    bool m_updating = false;
};

//* background of a window, with holes for translucent bars
class WindowBackground : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit WindowBackground(QQuickItem *parent = nullptr);
    ~WindowBackground() override;

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;

private:
    QPointer<WindowSurface> m_surface;
};

/**
 * Moves the contents of a window by a tiny part of a pixel. This has only an effect on text.
 *
 * With native rendering, Qt Quick moves each corner of a letter to the closest pixel. All of them have the same distance to it, but they
 * often are exactly in the middle between two pixels at fractional scale factors. It depends on rounding errors then, and letters are
 * distorted if their corners do not go to the same direction. See QTBUG-126577
 */
class TextShift : public QQuickItem
{
    Q_OBJECT

public:
    explicit TextShift(QQuickItem *parent);

protected:
    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;
};

/**
 * Background of pages and panes. It is invisible if the window already has the same color, since translucent colors would become
 * more opaque with every layer
 */
class BackgroundPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* for something that has no background of its own. It is only visible if it is a side bar with another opacity than the window
    Q_PROPERTY(bool sideBarOnly MEMBER m_sideBarOnly NOTIFY stateChanged)

public:
    explicit BackgroundPanel(QQuickItem *parent = nullptr);
    ~BackgroundPanel() override;

    //* the part of the window with this background
    virtual StyleManager::Area area() const;

    //* false if the application has set another color
    bool hasSchemeColor() const;

protected:
    void updateAnimations() override;
    bool inheritsColors() const override
    {
        return true;
    }
    bool hasContents() const override;
    std::optional<Cutout> cutout() const override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

    //* the part of the window with the background below of this one, if it has the same color
    StyleManager::Area areaBelow() const;

    //* opacity of this part of the window, if it is not the one of its color
    std::optional<qreal> areaOpacity() const;

    //* true if the color is already there
    bool isSameAsWindow(const QColor &color) const;

    QPointer<WindowSurface> m_surface;
    bool m_sideBarOnly = false;
};

/**
 * Applications and Kirigami often use a rectangle with a color of the theme as background. If it is translucent, everything below of the
 * rectangle would be visible, and the color would be added to the one of the window. This is a child of such a rectangle, but below of it.
 * It has no size, and it is created by PlasmaDesktopTheme
 */
class RectangleCutout : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* The color of the rectangle must have this opacity, or its own one if this is negative
    Q_PROPERTY(qreal colorOpacity READ colorOpacity NOTIFY colorOpacityChanged)

public:
    explicit RectangleCutout(QQuickItem *parent = nullptr);
    ~RectangleCutout() override;

    qreal colorOpacity() const
    {
        return m_colorOpacity;
    }

Q_SIGNALS:
    void colorOpacityChanged();

protected:
    void updateAnimations() override;
    void componentComplete() override
    {
        // it has no colors of its own
        QQuickItem::componentComplete();
    }
    bool hasContents() const override
    {
        return false;
    }
    std::optional<Cutout> cutout() const override;
    QSizeF contentsSize() const override;
    void paint(QPainter *, const QRect &) override
    {
    }
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private Q_SLOTS:
    void updateCutout();

private:
    QPointer<QQuickItem> m_rectangle;
    QPointer<WindowSurface> m_surface;
    qreal m_areaOpacity = -1; ///< of the part of the window that the rectangle belongs to, negative if it is not translucent on its own
    qreal m_colorOpacity = -1;
};

//* background of QMenuBar and QToolBar
class BarPanel : public BackgroundPanel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Darkly::BarPanel::Type type MEMBER m_type NOTIFY stateChanged)

    //* below of the contents
    Q_PROPERTY(bool atBottom MEMBER m_atBottom NOTIFY stateChanged)

    //* line between the bar and the contents of the window
    Q_PROPERTY(bool separator MEMBER m_separator NOTIFY stateChanged)

public:
    enum Type {
        MenuBar,
        ToolBar,
        TabBar,
    };
    Q_ENUM(Type)

    explicit BarPanel(QQuickItem *parent = nullptr);

    StyleManager::Area area() const override;

protected:
    bool hasContents() const override;
    std::optional<Cutout> cutout() const override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    //* the color of the bar, it is not painted if the window has the same
    QColor backgroundColor() const;

    //* false if an application uses other colors, for example in a tool bar that belongs to a table
    bool hasWindowColors() const;

    //* false for windows that have no header, see StyleManager::hasTranslucentWindows
    bool isHeaderVisible() const;

    Type m_type = ToolBar;
    bool m_atBottom = false;
    bool m_separator = false;
};

}

#endif
