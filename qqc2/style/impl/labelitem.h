/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef LABELITEM_H
#define LABELITEM_H

#include "painteditem.h"

#include <QFont>

class QTextLayout;

namespace Darkly
{

/**
 * Text of a control.
 *
 * Qt Quick is only able to render exactly the same text as QtWidgets if the scale factor is an integer. If it is not, there can be
 * different distances between the letters, and parts of a pixel are shared with the background because the positions of items are
 * not rounded. QPainter is used in this case, see the painted property. There has to be a Text item otherwise
 */
class LabelItem : public PaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    //* plain text, or a rich text with an underlined mnemonic. Everything else needs a Text item
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(QFont font READ font WRITE setFont NOTIFY fontChanged)
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(int horizontalAlignment READ horizontalAlignment WRITE setHorizontalAlignment NOTIFY alignmentChanged)
    Q_PROPERTY(int verticalAlignment READ verticalAlignment WRITE setVerticalAlignment NOTIFY alignmentChanged)

    //* use several lines if there is not enough space for the text. It is elided otherwise
    Q_PROPERTY(bool wrap READ wrap WRITE setWrap NOTIFY wrapChanged)
    Q_PROPERTY(bool wrapped READ isWrapped NOTIFY wrappedChanged)

    //* true if a Text item is not needed
    Q_PROPERTY(bool painted READ isPainted NOTIFY paintedChanged)

    //* vertical position of the text. It is rounded to a pixel, in the same way as by QPainter
    Q_PROPERTY(qreal textY READ textY NOTIFY textYChanged)

    Q_PROPERTY(bool truncated READ isTruncated NOTIFY truncatedChanged)

public:
    explicit LabelItem(QQuickItem *parent = nullptr);

    QString text() const
    {
        return m_text;
    }
    void setText(const QString &text);

    QFont font() const
    {
        return m_font;
    }
    void setFont(const QFont &font);

    QColor color() const
    {
        return m_color;
    }
    void setColor(const QColor &color);

    int horizontalAlignment() const
    {
        return m_alignment & Qt::AlignHorizontal_Mask;
    }
    void setHorizontalAlignment(int alignment);

    int verticalAlignment() const
    {
        return m_alignment & Qt::AlignVertical_Mask;
    }
    void setVerticalAlignment(int alignment);

    bool wrap() const
    {
        return m_wrap;
    }
    void setWrap(bool wrap);
    bool isWrapped() const
    {
        return m_wrapped;
    }

    bool isPainted() const
    {
        return m_painted;
    }
    qreal textY() const
    {
        return m_textY;
    }
    bool isTruncated() const
    {
        return m_truncated;
    }

Q_SIGNALS:
    void textChanged();
    void fontChanged();
    void colorChanged();
    void alignmentChanged();
    void wrapChanged();
    void wrappedChanged();
    void paintedChanged();
    void textYChanged();
    void truncatedChanged();

protected:
    bool hasContents() const override;
    QMargins paintMargins() const override;
    void paint(QPainter *painter, const QRect &rect) override;
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    void updateText();
    void updateLayout();
    void updateLines();

    //* returns the height of the text
    qreal layoutLines(QTextLayout &layout) const;

    QString m_text;
    QString m_mnemonicText; ///< in the format of QtWidgets
    QFont m_font;
    QColor m_color = Qt::black;
    Qt::Alignment m_alignment = Qt::AlignLeft | Qt::AlignTop;
    bool m_isPlain = true;
    bool m_painted = false;
    bool m_truncated = false;
    bool m_wrap = false;
    bool m_wrapped = false;
    qreal m_lineHeight = 0;
    qreal m_textHeight = 0; ///< the implicit height is rounded up, same as the one of a Text item
    qreal m_textAscent = 0;
    qreal m_textY = 0;
};

}

#endif
