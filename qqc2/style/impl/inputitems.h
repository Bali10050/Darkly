/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef INPUTITEMS_H
#define INPUTITEMS_H

#include "buttonitems.h"

#include <QColor>
#include <QFont>
#include <QRectF>

namespace Darkly
{

//* QLineEdit
class LineEditFrame : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* there is no frame if there is not enough space for a line of text
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY stateChanged)

public:
    explicit LineEditFrame(QQuickItem *parent = nullptr);

protected:
    void updateAnimations() override;
    std::optional<QMargins> stretchMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;

private:
    StateAnimation *const m_focusAnimation;
    QFont m_font;
};

/**
 * Background of selected text. Its size and position have to be integers.
 *
 * QTextLayout rounds the selection to whole pixels, while the one of Qt Quick ends next to the letters. It is always larger, and
 * therefore it only has to be placed below of it
 */
class SelectionPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QColor color MEMBER m_color NOTIFY stateChanged)

public:
    using PaintedItem::PaintedItem;

protected:
    std::optional<QMargins> stretchMargins() const override
    {
        return QMargins(1, 1, 1, 1);
    }
    void paint(QPainter *painter, const QRect &rect) override;

private:
    QColor m_color = Qt::transparent;
};

/**
 * Text cursor.
 *
 * QTextLayout does not always use the color of the text for it. It inverts everything that is below of it if the window is opaque
 */
class TextCursor : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* exact position, relative to the item. The position of the item itself has to be an integer
    Q_PROPERTY(QRectF rectangle MEMBER m_rectangle NOTIFY stateChanged)

    //* area of the selected text next to the cursor, if there is any
    Q_PROPERTY(QRectF selection MEMBER m_selection NOTIFY stateChanged)

    Q_PROPERTY(QFont font MEMBER m_font NOTIFY stateChanged)

    //*@name colors
    //@{
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY stateChanged)
    Q_PROPERTY(QColor backgroundColor MEMBER m_backgroundColor NOTIFY stateChanged)
    Q_PROPERTY(QColor selectionColor MEMBER m_selectionColor NOTIFY stateChanged)
    //@}

    //* false if the color of the background is not known
    Q_PROPERTY(bool inverted MEMBER m_inverted NOTIFY stateChanged)

public:
    using PaintedItem::PaintedItem;

protected:
    //* its width is rounded to whole pixels, and it is centered
    QMargins paintMargins() const override
    {
        return QMargins(1, 0, 0, 0);
    }
    void paint(QPainter *painter, const QRect &rect) override;

private:
    bool isInverted() const;

    QRectF m_rectangle;
    QRectF m_selection;
    QFont m_font;
    QColor m_textColor = Qt::black;
    QColor m_backgroundColor = Qt::white;
    QColor m_selectionColor = Qt::white;
    bool m_inverted = true;
};

//* QComboBox
class ComboBoxPanel : public LabeledItem
{
    Q_OBJECT
    QML_ELEMENT

    //* an editable combobox has no frame if there is not enough space for a line of text
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY stateChanged)
    Q_PROPERTY(bool editable MEMBER m_editable NOTIFY stateChanged)
    Q_PROPERTY(bool empty MEMBER m_empty NOTIFY stateChanged)
    Q_PROPERTY(bool arrowHovered MEMBER m_arrowHovered NOTIFY stateChanged)

public:
    explicit ComboBoxPanel(QQuickItem *parent = nullptr);

    QIcon::Mode iconMode() const override;

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;
    QPalette::ColorRole textRole() const override;

private:
    StateAnimation *const m_hoverAnimation;
    StateAnimation *const m_focusAnimation;
    StateAnimation *const m_arrowAnimation;
    QFont m_font;
    bool m_editable = false;
    bool m_empty = false;
    bool m_arrowHovered = false;
};

//* QSpinBox
class SpinBoxPanel : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* there is no frame if there is not enough space for a line of text
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY stateChanged)
    Q_PROPERTY(bool upHovered MEMBER m_upHovered NOTIFY stateChanged)
    Q_PROPERTY(bool downHovered MEMBER m_downHovered NOTIFY stateChanged)
    Q_PROPERTY(bool upEnabled MEMBER m_upEnabled NOTIFY stateChanged)
    Q_PROPERTY(bool downEnabled MEMBER m_downEnabled NOTIFY stateChanged)

    //*@name areas of the buttons
    //@{
    Q_PROPERTY(QRect upRect READ upRect NOTIFY geometryChanged)
    Q_PROPERTY(QRect downRect READ downRect NOTIFY geometryChanged)
    //@}

public:
    explicit SpinBoxPanel(QQuickItem *parent = nullptr);

    QRect upRect() const;
    QRect downRect() const;

Q_SIGNALS:
    void geometryChanged();

protected:
    void updateAnimations() override;
    void paint(QPainter *painter, const QRect &rect) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QRect arrowRect(QRect rect, bool up) const;
    void renderArrow(QPainter *painter, const QRect &rect, bool up) const;

    StateAnimation *const m_focusAnimation;
    StateAnimation *const m_upAnimation;
    StateAnimation *const m_downAnimation;
    QFont m_font;
    bool m_upHovered = false;
    bool m_downHovered = false;
    bool m_upEnabled = true;
    bool m_downEnabled = true;
};

}

#endif
