/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef MENUITEMS_H
#define MENUITEMS_H

#include "buttonitems.h"

class KWindowShadow;

namespace Darkly
{

class PopupAlignment;
class WindowSurface;

/**
 * Background of menus and everything else that opens on top of a window.
 *
 * If the popup is a window of its own, it gets the shadow and the blur effect of the compositor. A popup inside of a window needs a
 * PopupShadowItem. It can only be translucent if the window is as well, because it has to be cut out of the contents of the window
 */
class PopupPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Darkly::PopupPanel::Type type MEMBER m_type NOTIFY stateChanged)

    //* true if the popup is a window
    Q_PROPERTY(bool inWindow READ isInWindow NOTIFY inWindowChanged)

public:
    enum Type {
        Menu,
        ComboBox,
        ToolTip,
        Dialog,
    };
    Q_ENUM(Type)

    explicit PopupPanel(QQuickItem *parent = nullptr);
    ~PopupPanel() override;

    bool isInWindow() const
    {
        return !m_popupWindow.isNull();
    }

Q_SIGNALS:
    void inWindowChanged();

protected:
    std::optional<Cutout> cutout() const override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    //* true for popups inside of a translucent window
    bool isCutOut() const;

    QColor backgroundColor(const StylePalette &palette) const;
    void updateEffects();

    Type m_type = Menu;
    QPointer<WindowSurface> m_surface;
    QPointer<QWindow> m_popupWindow;
    std::unique_ptr<PopupAlignment> m_alignment;
    std::unique_ptr<KWindowShadow> m_shadow;
    bool m_blurred = false;
};

/**
 * Shadow of a popup inside of a window. It has to be larger than the popup by the margins
 */
class PopupShadowItem : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int leftMargin READ leftMargin NOTIFY marginsChanged)
    Q_PROPERTY(int topMargin READ topMargin NOTIFY marginsChanged)
    Q_PROPERTY(int rightMargin READ rightMargin NOTIFY marginsChanged)
    Q_PROPERTY(int bottomMargin READ bottomMargin NOTIFY marginsChanged)

public:
    explicit PopupShadowItem(QQuickItem *parent = nullptr);

    int leftMargin() const;
    int topMargin() const;
    int rightMargin() const;
    int bottomMargin() const;

Q_SIGNALS:
    void marginsChanged();

protected:
    bool hasContents() const override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
};

//* item of a QMenu
class MenuItemPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    //* it looks the same as an item of a view then, see ItemViewPanel
    Q_PROPERTY(bool inComboBox MEMBER m_inComboBox NOTIFY stateChanged)

public:
    using LabeledItem::LabeledItem;

    QIcon::Mode iconMode() const override;

protected:
    bool hasContents() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;

private:
    bool m_inComboBox = false;
};

//* item of a QMenuBar
class MenuBarItemPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    using LabeledItem::LabeledItem;

protected:
    bool inheritsColors() const override
    {
        return true;
    }
    bool hasContents() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;
};

//* arrow of menu items with a submenu. It is on, if it is on top of a highlighted background
class ArrowItem : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Qt::ArrowType type MEMBER m_type NOTIFY stateChanged)

public:
    explicit ArrowItem(QQuickItem *parent = nullptr);

protected:
    bool inheritsColors() const override
    {
        return true;
    }
    void paint(QPainter *painter, const QRect &rect) override;

private:
    Qt::ArrowType m_type = Qt::RightArrow;
};

//* thin line in the center of the item
class SeparatorItem : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool vertical MEMBER m_vertical NOTIFY stateChanged)

public:
    explicit SeparatorItem(QQuickItem *parent = nullptr);

protected:
    bool inheritsColors() const override
    {
        return true;
    }
    QMargins paintMargins() const override
    {
        // half of the line can be outside of the item, since its center is where the first pixel starts
        return QMargins(1, 1, 1, 1);
    }
    void paint(QPainter *painter, const QRect &rect) override;

private:
    bool m_vertical = false;
};

}

#endif
