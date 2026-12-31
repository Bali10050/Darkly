/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef VIEWITEMS_H
#define VIEWITEMS_H

#include "buttonitems.h"

#include <QAbstractItemModel>
#include <QPersistentModelIndex>
#include <QPointer>

namespace Darkly
{

//* QFrame and QAbstractScrollArea
class FramePanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* margins of the contents, which must not cover the frame
    Q_PROPERTY(int leftPadding READ leftPadding NOTIFY paddingChanged)
    Q_PROPERTY(int topPadding READ topPadding NOTIFY paddingChanged)
    Q_PROPERTY(int rightPadding READ rightPadding NOTIFY paddingChanged)
    Q_PROPERTY(int bottomPadding READ bottomPadding NOTIFY paddingChanged)

    //* use all of the available space. There can be a gap at the right side otherwise, see Helper::frameRect
    Q_PROPERTY(bool filled MEMBER m_filled NOTIFY paddingChanged)

public:
    explicit FramePanel(QQuickItem *parent = nullptr);

    int leftPadding() const;
    int topPadding() const;
    int rightPadding() const;
    int bottomPadding() const;

Q_SIGNALS:
    void paddingChanged();

protected:
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    QMargins padding() const;

    bool m_filled = false;
};

/**
 * Covers everything that is in the corners outside of a FramePanel, with the color that is behind of it. This is for contents that reach to
 * the edges of the frame, but do not have rounded corners
 */
class FrameCornerMask : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QColor color MEMBER m_color NOTIFY stateChanged)

public:
    using PaintedItem::PaintedItem;

protected:
    std::optional<Cutout> cutout() const override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    //* radius of the visible part of the frame
    qreal cornerRadius() const;

    QColor m_color;
};

//* QGroupBox
class GroupBoxPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    using LabeledItem::LabeledItem;

    QColor textColor() const override;

protected:
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;
};

//* tab of a QTabBar
class TabPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    //* first and last of all tabs, independent of the layout direction
    Q_PROPERTY(bool first MEMBER m_first NOTIFY stateChanged)
    Q_PROPERTY(bool last MEMBER m_last NOTIFY stateChanged)
    Q_PROPERTY(bool previousSelected MEMBER m_previousSelected NOTIFY stateChanged)
    Q_PROPERTY(bool nextSelected MEMBER m_nextSelected NOTIFY stateChanged)

    //* below of the contents
    Q_PROPERTY(bool atBottom MEMBER m_atBottom NOTIFY stateChanged)

public:
    using LabeledItem::LabeledItem;

protected:
    QMargins paintMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;
    QColor textColor() const override;

private:
    bool m_first = false;
    bool m_last = false;
    bool m_previousSelected = false;
    bool m_nextSelected = false;
    bool m_atBottom = false;
};

//* section of a QHeaderView
class HeaderSectionPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool horizontal MEMBER m_horizontal NOTIFY stateChanged)

    //* there is no line between this section and the next one
    Q_PROPERTY(bool last MEMBER m_last NOTIFY stateChanged)

    //* 1 for an ascending order, -1 for a descending one, and 0 if the section is not sorted
    Q_PROPERTY(int sortOrder MEMBER m_sortOrder NOTIFY stateChanged)

public:
    explicit HeaderSectionPanel(QQuickItem *parent = nullptr);

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override
    {
        return QPalette::ButtonText;
    }

private:
    StateAnimation *const m_hoverAnimation;
    bool m_horizontal = true;
    bool m_last = false;
    int m_sortOrder = 0;
};

//* item of a QListView
class ItemViewPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool selected MEMBER m_selected NOTIFY stateChanged)
    Q_PROPERTY(bool alternate MEMBER m_alternate NOTIFY stateChanged)

    //* cells of a table are only rounded at the outside of a selected row
    Q_PROPERTY(bool roundedLeft MEMBER m_roundedLeft NOTIFY stateChanged)
    Q_PROPERTY(bool roundedRight MEMBER m_roundedRight NOTIFY stateChanged)

    //* fill the background as well, for items on top of others
    Q_PROPERTY(bool opaque MEMBER m_opaque NOTIFY stateChanged)

    //* space between the item and the edges of its row. Only the background of the row is painted there
    Q_PROPERTY(int leftRowMargin MEMBER m_leftRowMargin NOTIFY stateChanged)
    Q_PROPERTY(int rightRowMargin MEMBER m_rightRowMargin NOTIFY stateChanged)
    Q_PROPERTY(int topRowMargin MEMBER m_topRowMargin NOTIFY stateChanged)
    Q_PROPERTY(int bottomRowMargin MEMBER m_bottomRowMargin NOTIFY stateChanged)

public:
    using LabeledItem::LabeledItem;

protected:
    bool inheritsColors() const override
    {
        return true;
    }
    QPalette::ColorGroup colorGroup() const override;
    bool hasContents() const override;
    std::optional<QMargins> stretchMargins() const override;
    QMargins paintMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;

private:
    int m_leftRowMargin = 0;
    int m_rightRowMargin = 0;
    int m_topRowMargin = 0;
    int m_bottomRowMargin = 0;
    bool m_selected = false;
    bool m_alternate = false;
    bool m_roundedLeft = true;
    bool m_roundedRight = true;
    bool m_opaque = false;
};

//* The arrow of an item in a tree and the lines that connect it to the others, see QTreeView::drawBranches
class TreeBranchPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QModelIndex modelIndex READ modelIndex WRITE setModelIndex NOTIFY modelIndexChanged)
    Q_PROPERTY(QModelIndex rootIndex READ rootIndex WRITE setRootIndex NOTIFY rootIndexChanged)

    Q_PROPERTY(bool hasChildren MEMBER m_hasChildren NOTIFY stateChanged)
    Q_PROPERTY(bool expanded MEMBER m_expanded NOTIFY stateChanged)

    //* width of each level
    Q_PROPERTY(int indentation MEMBER m_indentation NOTIFY stateChanged)

public:
    using PaintedItem::PaintedItem;

    QModelIndex modelIndex() const
    {
        return m_modelIndex;
    }
    void setModelIndex(const QModelIndex &index);

    QModelIndex rootIndex() const
    {
        return m_rootIndex;
    }
    void setRootIndex(const QModelIndex &index);

Q_SIGNALS:
    void modelIndexChanged();
    void rootIndexChanged();

protected:
    void paint(QPainter *painter, const QRect &rect) override;

private:
    enum BranchFlag {
        Item = 1,
        Children = 2,
        Sibling = 4
    };
    Q_DECLARE_FLAGS(BranchFlags, BranchFlag)

    //* see Style::drawIndicatorBranchPrimitive
    void paintBranch(QPainter *painter, const QRect &rect, BranchFlags flags) const;

    static bool hasNextSibling(const QModelIndex &index);

    QPersistentModelIndex m_modelIndex;
    QPersistentModelIndex m_rootIndex;
    QPointer<const QAbstractItemModel> m_model;
    bool m_hasChildren = false;
    bool m_expanded = false;
    int m_indentation = 20;
};

}

#endif
