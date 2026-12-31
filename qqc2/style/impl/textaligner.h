/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef TEXTALIGNER_H
#define TEXTALIGNER_H

#include <QBasicTimer>
#include <QFont>
#include <QQuickItem>

namespace Darkly
{

/**
 * Size of the first line of a text.
 *
 * Letters that are not in a font are taken from another one, which happens for most scripts. A line can be higher or lower then
 */
struct LineMetrics {
    qreal ascent;
    qreal height;

    static LineMetrics of(const QString &text, const QFont &font);

    //* This is the case for almost all texts of many languages, and all common fonts have these letters
    static bool isLatin(const QString &text);
};

/**
 * Base class of the items below, which are children of a text. It makes sure that there are no colored edges around of the letters if the
 * background is translucent, see StyleOptions::windowFont.
 *
 * This font is usually inherited, but only from an ApplicationWindow. The pages of System Settings do not have one, and the page headers of
 * Kirigami can be translucent on their own. Applications can also replace the font of a window or of a control
 */
class TextHelper : public QQuickItem
{
    Q_OBJECT

public:
    explicit TextHelper(QQuickItem *parent);

protected:
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void updatePolish() override;
};

/**
 * Makes the text of its parent look the same as in QtWidgets at fractional scale factors.
 *
 * This needs native rendering, see StyleOptions::textRenderType. Qt Quick rounds each corner of a glyph on its own in this case, so that
 * they are distorted if they happen to be in the middle between two pixels. This can not happen after the translation, which moves the
 * whole item to a pixel.
 *
 * Moreover, the distances between the letters depend on the part of a pixel at which the text starts, and Qt Quick only takes the
 * position inside of the item into account. This is what the offset is needed for. It is not possible for text with more than one line
 */
class TextAligner : public TextHelper
{
    Q_OBJECT
    QML_ELEMENT

    //* true for a TextEdit. The position of its text does not include the padding
    Q_PROPERTY(bool multiLine MEMBER m_multiLine)
    Q_PROPERTY(QPointF padding MEMBER m_padding WRITE setPadding)

    //* has to be added to the position of the text inside of the item
    Q_PROPERTY(QPointF offset READ offset NOTIFY offsetChanged)

    //* has to be added to the position of the item, with a transformation
    Q_PROPERTY(QPointF translation READ translation NOTIFY offsetChanged)

public:
    explicit TextAligner(QQuickItem *parent = nullptr);

    void setPadding(const QPointF &padding);

    QPointF offset() const
    {
        return m_offset;
    }
    QPointF translation() const
    {
        return m_translation;
    }

Q_SIGNALS:
    void offsetChanged();

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void timerEvent(QTimerEvent *event) override;

private:
    void updateScale();
    void updateOffset();
    void checkPosition();

    //* position of the text item in the window or popup, without the translation
    QPointF textPosition() const;

    bool m_multiLine = false;
    QPointF m_padding;
    qreal m_scale = 1;
    QPointF m_offset;
    QPointF m_translation;

    QMetaObject::Connection m_frameConnection;
    QBasicTimer m_timer;
    QPointF m_lastPosition;
};

/**
 * Compares the vertical position of the text in a Label with the one in a QLabel.
 *
 * QStyle always centers it, even if there is no space left, because the height of a line is rounded up. On the other hand, Qt Quick
 * rounds the position inside of the item to a pixel first, and the position of the item afterwards.
 *
 * There can be a lot of labels, so this does not depend on their position. It is exact for the first line of a text
 */
class LabelAligner : public TextHelper
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString text MEMBER m_text WRITE setText)
    Q_PROPERTY(int textFormat MEMBER m_textFormat WRITE setTextFormat)
    Q_PROPERTY(QFont font MEMBER m_font WRITE setFont)

    //* position of the first line inside of the item
    Q_PROPERTY(qreal textBaseline MEMBER m_textBaseline WRITE setTextBaseline)

    //* has to be added to the position of the item, with a transformation
    Q_PROPERTY(qreal offset READ offset NOTIFY offsetChanged)

public:
    explicit LabelAligner(QQuickItem *parent = nullptr);

    void setText(const QString &text);
    void setTextFormat(int format);
    void setFont(const QFont &font);
    void setTextBaseline(qreal baseline);

    qreal offset() const
    {
        return m_offset;
    }

Q_SIGNALS:
    void offsetChanged();

protected:
    void componentComplete() override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    void updateFormat();
    void updateOffset();

    QString m_text;
    int m_textFormat = Qt::AutoText;
    bool m_isPlainText = true;
    QFont m_font;
    qreal m_textBaseline = 0;
    qreal m_offset = 0;
};

}

#endif
