/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "labelitem.h"

#include "textaligner.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QQuickWindow>
#include <QTextDocument>
#include <QTextLayout>
#include <QtMath>

namespace Darkly
{

LabelItem::LabelItem(QQuickItem *parent)
    : PaintedItem(parent)
{
}

void LabelItem::setText(const QString &text)
{
    if (m_text != text) {
        m_text = text;
        updateText();
        Q_EMIT textChanged();
    }
}

void LabelItem::setFont(const QFont &font)
{
    if (m_font != font) {
        m_font = font;
        updateText();
        Q_EMIT fontChanged();
    }
}

void LabelItem::setColor(const QColor &color)
{
    if (m_color != color) {
        m_color = color;
        polish();
        Q_EMIT colorChanged();
    }
}

void LabelItem::setHorizontalAlignment(const int alignment)
{
    const auto aligned = Qt::Alignment(alignment & Qt::AlignHorizontal_Mask) | (m_alignment & Qt::AlignVertical_Mask);
    if (m_alignment != aligned) {
        m_alignment = aligned;
        polish();
        Q_EMIT alignmentChanged();
    }
}

void LabelItem::setVerticalAlignment(const int alignment)
{
    const auto aligned = Qt::Alignment(alignment & Qt::AlignVertical_Mask) | (m_alignment & Qt::AlignHorizontal_Mask);
    if (m_alignment != aligned) {
        m_alignment = aligned;
        updateLayout();
        polish();
        Q_EMIT alignmentChanged();
    }
}

void LabelItem::setWrap(const bool wrap)
{
    if (m_wrap != wrap) {
        m_wrap = wrap;
        updateLayout();
        polish();
        Q_EMIT wrapChanged();
    }
}

void LabelItem::updateText()
{
    if (!isComponentComplete()) {
        return;
    }

    // see MnemonicAttached::richTextLabel
    static const QString start = QStringLiteral("<u>");
    static const QString end = QStringLiteral("</u>");
    m_mnemonicText = m_text;
    const qsizetype position = m_mnemonicText.indexOf(start);
    const bool hasMnemonic = position >= 0 && m_mnemonicText.indexOf(end, position) == position + start.size() + 1;
    if (hasMnemonic) {
        m_mnemonicText.remove(position + start.size() + 1, end.size());
        m_mnemonicText.remove(position, start.size());
    }
    m_isPlain = !Qt::mightBeRichText(m_mnemonicText);

    // all other markers have to be escaped
    const qsizetype count = QStringView(m_mnemonicText).left(position).count(QLatin1Char('&'));
    m_mnemonicText.replace(QLatin1Char('&'), QLatin1String("&&"));
    if (hasMnemonic) {
        m_mnemonicText.insert(position + count, QLatin1Char('&'));
    }

    const QFontMetricsF metrics(m_font);
    const LineMetrics line = LineMetrics::of(m_text, m_font);
    m_textAscent = line.ascent;
    m_lineHeight = line.height + m_text.count(QLatin1Char('\n')) * metrics.lineSpacing();
    m_textHeight = m_lineHeight;
    m_wrapped = false;
    setImplicitSize(m_text.isEmpty() ? 0 : metrics.size(Qt::TextShowMnemonic, m_mnemonicText).width(), std::ceil(m_textHeight));
    updateLayout();
    polish();
}

qreal LabelItem::layoutLines(QTextLayout &layout) const
{
    // it ignores all other kinds of line breaks
    layout.setText(QString(m_text).replace(QLatin1Char('\n'), QChar::LineSeparator));
    layout.setFont(m_font);
    QTextOption option(m_alignment & Qt::AlignHorizontal_Mask);
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);

    qreal height = 0;
    layout.beginLayout();
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width());
        line.setPosition(QPointF(0, height));
        height += line.height() + line.leading();
    }
    layout.endLayout();
    return height;
}

void LabelItem::updateLines()
{
    // sizes are often rounded
    const bool wrapped = m_wrap && m_isPlain && width() > 0 && width() < implicitWidth() - 0.5;
    qreal textHeight = m_lineHeight;
    if (wrapped) {
        QTextLayout layout;
        textHeight = layoutLines(layout);
    }
    const bool hasChanged = m_wrapped != wrapped;
    m_wrapped = wrapped;
    if (m_textHeight != textHeight) {
        m_textHeight = textHeight;
        setImplicitHeight(std::ceil(m_textHeight));
        polish();
    }
    if (hasChanged) {
        polish();
        Q_EMIT wrappedChanged();
    }
}

void LabelItem::updateLayout()
{
    if (!isComponentComplete()) {
        return;
    }
    updateLines();

    const qreal scale = window() ? window()->effectiveDevicePixelRatio() : 1;
    const bool isFractional = scale != std::floor(scale);
    // the colors of a pixel can not be antialiased on their own in a translucent image
    const bool isSubpixelText = StyleManager::hasSubpixelText() && !(m_font.styleStrategy() & QFont::NoSubpixelAntialias);
    const bool painted = m_isPlain && isFractional && !isSubpixelText;
    if (m_painted != painted) {
        m_painted = painted;
        Q_EMIT paintedChanged();
        polish();
    }

    const qreal ascent = m_textAscent;
    qreal top = 0;
    if (m_alignment & Qt::AlignVCenter) {
        top = (height() - m_textHeight) / 2;
    } else if (m_alignment & Qt::AlignBottom) {
        top = height() - m_textHeight;
    }
    setBaselineOffset(top + ascent);

    // It is the position of the letters that is rounded, and Qt Quick does this inside of the Text item. The remainder is only relevant if
    // the item itself does not start at a whole pixel
    const qreal baseline = (top + ascent) * scale;
    const qreal textY = ((isFractional ? baseline : std::floor(baseline + 0.5)) - std::floor(ascent * scale + 0.5)) / scale;
    if (m_textY != textY) {
        m_textY = textY;
        Q_EMIT textYChanged();
    }

    const bool truncated = !m_wrapped && width() < implicitWidth() - 0.5;
    if (m_truncated != truncated) {
        m_truncated = truncated;
        Q_EMIT truncatedChanged();
        polish();
    }
}

void LabelItem::componentComplete()
{
    PaintedItem::componentComplete();
    updateText();
}

void LabelItem::itemChange(const ItemChange change, const ItemChangeData &value)
{
    PaintedItem::itemChange(change, value);
    if (change == ItemDevicePixelRatioHasChanged || change == ItemSceneChange) {
        updateLayout();
    }
}

void LabelItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    PaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        updateLayout();
    }
}

bool LabelItem::hasContents() const
{
    return m_painted && !m_text.isEmpty();
}

QMargins LabelItem::paintMargins() const
{
    // letters can extend beyond their nominal size
    const int margin = m_painted ? qCeil(implicitHeight() / 4) : 0;
    return QMargins(margin, margin, margin, margin);
}

void LabelItem::paint(QPainter *painter, const QRect &rect)
{
    if (m_wrapped) {
        QTextLayout layout;
        const qreal textHeight = layoutLines(layout);
        painter->setPen(m_color);
        layout.draw(painter, QPointF(rect.x(), rect.y() + std::floor((rect.height() - textHeight) / 2)));
        return;
    }

    // see QStyle::drawItemText
    QString text(m_mnemonicText);
    if (m_truncated) {
        text = QFontMetricsF(m_font).elidedText(text, Qt::ElideRight, rect.width(), Qt::TextShowMnemonic);
    }
    painter->setFont(m_font);
    painter->setPen(m_color);
    painter->drawText(rect, int(m_alignment | Qt::AlignAbsolute) | Qt::TextShowMnemonic, text);
}

}

#include "moc_labelitem.cpp"
