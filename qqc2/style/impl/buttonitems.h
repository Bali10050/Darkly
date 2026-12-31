/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef BUTTONITEMS_H
#define BUTTONITEMS_H

#include "painteditem.h"

#include <QIcon>

namespace Darkly
{

/**
 * Item for controls that have a text on top of what is painted, which can require another color
 */
class LabeledItem : public PaintedItem
{
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QColor textColor READ textColor NOTIFY labelChanged)

    //* QIcon::Mode of the icon
    Q_PROPERTY(int iconMode READ iconMode NOTIFY labelChanged)

public:
    using PaintedItem::PaintedItem;

    virtual QColor textColor() const;
    virtual QIcon::Mode iconMode() const;

Q_SIGNALS:
    void labelChanged();

protected:
    virtual QPalette::ColorRole textRole() const = 0;
    void updateAnimations() override;

private:
    QColor m_textColor;
    QIcon::Mode m_iconMode = QIcon::Normal;
};

//* QPushButton
class ButtonPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    //* the one that is activated by the enter key
    Q_PROPERTY(bool defaultButton MEMBER m_defaultButton NOTIFY stateChanged)

    //* arrow of buttons that open a menu
    Q_PROPERTY(bool menuArrow MEMBER m_menuArrow NOTIFY stateChanged)

    //* use another radius than the one from the configuration
    Q_PROPERTY(qreal radius MEMBER m_radius NOTIFY stateChanged)

    //* true if the button is in front of other contents, which must not be visible through a translucent one
    Q_PROPERTY(bool floating MEMBER m_floating NOTIFY stateChanged)

public:
    explicit ButtonPanel(QQuickItem *parent = nullptr);

    QIcon::Mode iconMode() const override;

protected:
    void updateAnimations() override;
    std::optional<Cutout> cutout() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;

private:
    StateAnimation *const m_pressAnimation;
    bool m_defaultButton = false;
    bool m_menuArrow = false;
    bool m_floating = false;
    qreal m_radius = -1;
};

//* QToolButton
class ToolButtonPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    //* small arrow of buttons that open a menu
    Q_PROPERTY(bool menuArrow MEMBER m_menuArrow NOTIFY stateChanged)

public:
    explicit ToolButtonPanel(QQuickItem *parent = nullptr);

    QIcon::Mode iconMode() const override;

protected:
    void updateAnimations() override;
    bool hasContents() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;

private:
    StateAnimation *const m_hoverAnimation;
    StateAnimation *const m_focusAnimation;
    bool m_menuArrow = false;
};

//* base class for the indicators of buttons with a label
class IndicatorItem : public PaintedItem
{
    Q_OBJECT
    QML_ANONYMOUS

    //* the control. The shadow of the indicator is only visible in there
    Q_PROPERTY(QQuickItem *bounds READ bounds WRITE setBounds NOTIFY boundsChanged)

public:
    using PaintedItem::PaintedItem;

    QQuickItem *bounds() const
    {
        return m_bounds;
    }
    void setBounds(QQuickItem *bounds);

Q_SIGNALS:
    void boundsChanged();

protected:
    QMargins paintMargins() const override;

private:
    QPointer<QQuickItem> m_bounds;
};

//* indicator of QCheckBox
class CheckBoxIndicator : public IndicatorItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Qt::CheckState checkState MEMBER m_checkState NOTIFY stateChanged)
    Q_PROPERTY(bool inMenu MEMBER m_inMenu NOTIFY stateChanged)

public:
    explicit CheckBoxIndicator(QQuickItem *parent = nullptr);

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    StateAnimation *const m_checkAnimation;
    Qt::CheckState m_checkState = Qt::Unchecked;
    bool m_inMenu = false;
};

//* indicator of QRadioButton
class RadioButtonIndicator : public IndicatorItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool inMenu MEMBER m_inMenu NOTIFY stateChanged)

public:
    explicit RadioButtonIndicator(QQuickItem *parent = nullptr);

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    StateAnimation *const m_checkAnimation;
    bool m_inMenu = false;
};

/**
 * Indicator of switches. There is no such widget. It looks like the ones in the developer tools of the Firefox style of Darkly, with the
 * handle of a slider, but it is shorter
 */
class SwitchIndicatorPanel : public IndicatorItem
{
    Q_OBJECT
    QML_ELEMENT

    //* the position of a switch while its handle is dragged, or -1. It is the one of the mouse cursor inside of this item
    Q_PROPERTY(qreal dragPosition MEMBER m_dragPosition NOTIFY stateChanged)

    //* of whatever is behind of the switch, for example a selected row
    Q_PROPERTY(QColor backgroundColor MEMBER m_backgroundColor NOTIFY stateChanged)

public:
    explicit SwitchIndicatorPanel(QQuickItem *parent = nullptr);

protected:
    //* the shadow is larger than the item, even if the control is not
    QMargins paintMargins() const override
    {
        return QMargins(4, 4, 4, 4);
    }
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    //* between 0 and 1
    qreal handlePosition() const;

    struct Colors {
        QColor on; ///< the part of the groove in front of the handle
        QColor off; ///< the part behind of it
        QColor handle;
    };
    Colors colors() const;

    StateAnimation *const m_checkAnimation;
    QColor m_backgroundColor;
    qreal m_dragPosition = -1;
    qreal m_startPosition = 0; ///< position of the handle at the beginning of the animation
    bool m_dragged = false;
};

//* line below the text of a focused checkbox
class FocusLine : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit FocusLine(QQuickItem *parent = nullptr);

protected:
    //* the line is a bit longer than the text at higher resolutions
    QMargins paintMargins() const override
    {
        return QMargins(1, 0, 1, 0);
    }
    void updateAnimations() override;
    bool hasContents() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    StateAnimation *const m_focusAnimation;
};

}

#endif
