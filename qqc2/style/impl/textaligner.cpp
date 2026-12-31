/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "textaligner.h"

#include "popupalignment.h"
#include "stylemanager.h"

#include <QFontMetricsF>
#include <QPointer>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTextDocument>
#include <QTextLayout>

#include <algorithm>
#include <cmath>
#include <optional>

namespace Darkly
{

bool LineMetrics::isLatin(const QString &text)
{
    return std::all_of(text.cbegin(), text.cend(), [](const QChar character) {
        return character.unicode() < 0x250;
    });
}

LineMetrics LineMetrics::of(const QString &text, const QFont &font)
{
    if (!isLatin(text)) {
        constexpr int maximum = 200;
        QTextLayout layout(text.section(QLatin1Char('\n'), 0, 0).left(maximum), font);
        layout.beginLayout();
        const QTextLine line = layout.createLine();
        layout.endLayout();
        if (line.isValid()) {
            // the height of a QTextLine is rounded up
            return {line.ascent(), line.ascent() + line.descent()};
        }
    }

    const QFontMetricsF metrics(font);
    return {metrics.ascent(), metrics.height()};
}

//______________________________________________________________
TextHelper::TextHelper(QQuickItem *parent)
    : QQuickItem(parent)
{
    if (StyleManager::hasSubpixelText()) {
        connect(StyleManager::self(), &StyleManager::changed, this, &TextHelper::polish);
    }
}

void TextHelper::itemChange(const ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);
    if (change == ItemSceneChange && value.window && StyleManager::hasSubpixelText()) {
        polish();
    }
}

void TextHelper::updatePolish()
{
    using Theme = StyleManager::Theme;

    // nothing has to be changed before
    static bool wasTranslucent = false;
    const StyleManager *manager = StyleManager::self();
    wasTranslucent = wasTranslucent || manager->hasTranslucentWindows();
    if (!wasTranslucent || !StyleManager::hasSubpixelText()) {
        return;
    }

    const auto isHeader = [](QQuickItem *item) {
        const auto theme = static_cast<const Theme *>(qmlAttachedPropertiesObject<Theme>(item, false));
        return theme && !theme->inherit() && theme->colorSet() == Theme::Header;
    };
    const auto isOneOf = [](const QObject *object, const std::initializer_list<const char *> classes) {
        return std::any_of(classes.begin(), classes.end(), [object](const char *name) {
            return object->inherits(name);
        });
    };
    const auto fontOf = [](const QObject *object) {
        return object->property("font").value<QFont>();
    };

    // find out if this part of the window is translucent, and everything that the font can be inherited from
    std::optional<bool> isTranslucent;
    QList<QPointer<QObject>> objects;
    for (QQuickItem *item = parentItem(); item && !isTranslucent; item = item->parentItem()) {
        // see QQuickControlPrivate::parentFont
        if (isOneOf(item, {"QQuickControl", "QQuickLabel", "QQuickTextField", "QQuickTextArea"})) {
            if (isOneOf(item, {"QQuickPopupItem", "QQuickMenuBar", "QQuickToolBar", "QQuickTabBar"})) {
                // most of them have their own
                const QFont font = fontOf(item);
                if (font.resolveMask() & QFont::StyleStrategyResolved) {
                    isTranslucent = font.styleStrategy() & QFont::NoSubpixelAntialias;
                    break;
                }
            }
            objects.append(item);
        }
        if (isHeader(item)) {
            isTranslucent = manager->isTranslucent(StyleManager::ToolBar);
        }
    }
    if (!isTranslucent) {
        isTranslucent = manager->isTranslucent(StyleManager::NoArea);
        if (window()->inherits("QQuickApplicationWindow")) {
            objects.append(window());
        }
    }

    // The outermost one comes first, everything inside of it inherits the font unless it has been replaced. This can have side effects in
    // the application
    for (auto it = objects.crbegin(); it != objects.crend(); ++it) {
        if (!*it) {
            continue;
        }
        QFont font = fontOf(*it);
        if (bool(font.styleStrategy() & QFont::NoSubpixelAntialias) != *isTranslucent) {
            font.setStyleStrategy(QFont::StyleStrategy(font.styleStrategy() ^ QFont::NoSubpixelAntialias));
            (*it)->setProperty("font", font);
        }
    }
}

//______________________________________________________________
TextAligner::TextAligner(QQuickItem *parent)
    : TextHelper(parent)
{
}

void TextAligner::componentComplete()
{
    QQuickItem::componentComplete();
    updateScale();
}

void TextAligner::itemChange(const ItemChange change, const ItemChangeData &value)
{
    TextHelper::itemChange(change, value);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged || change == ItemVisibleHasChanged) {
        updateScale();
    }
}

void TextAligner::setPadding(const QPointF &padding)
{
    if (m_padding != padding) {
        m_padding = padding;
        if (isComponentComplete()) {
            updateOffset();
        }
    }
}

QPointF TextAligner::textPosition() const
{
    const QQuickItem *text = parentItem();
    if (!text) {
        return QPointF();
    }
    return text->parentItem() ? PopupAlignment::map(text->parentItem(), text->position()) : text->position();
}

void TextAligner::updateScale()
{
    if (!isComponentComplete()) {
        return;
    }

    m_scale = window() ? window()->effectiveDevicePixelRatio() : 1;
    const bool isFractional = m_scale != std::floor(m_scale);

    disconnect(m_frameConnection);
    if (isFractional && isVisible()) {
        m_frameConnection = connect(window(), &QQuickWindow::afterAnimating, this, &TextAligner::checkPosition);
    }
    updateOffset();
}

void TextAligner::updateOffset()
{
    QPointF offset;
    QPointF translation;
    // QPainter does not need any help
    if (m_scale != std::floor(m_scale) && window()->rendererInterface()->graphicsApi() != QSGRendererInterface::Software) {
        const auto align = [this](const qreal position, const qreal padding, qreal &offset, qreal &translation) {
            // Rounding errors must not have an effect on which pixel is selected. This is also relevant for the lines of a longer text and the
            // edges of the selection, which can be in the middle between two pixels as well
            constexpr qreal epsilon = 1.0 / 480;

            if (m_multiLine) {
                // half of a pixel is rounded down, so that everything else still stays at the same pixel
                const qreal device = (position + padding) * m_scale;
                translation = (std::ceil(device - 0.5 - epsilon) + epsilon - device) / m_scale;
                return;
            }

            // Text fields cut off everything in front of the text, and the edge is rounded to the closest pixel. It must be the one that
            // contains the edge. This limits how far the item can be away from the selected pixel, which has to be the closest one as well.
            // There is some tolerance because the scene can be stretched, see PaintedItem::renderScale. On the other hand, the translation
            // has to be a lot less than half a pixel, since all other parts of the item would be moved to the next one otherwise
            const qreal device = position * m_scale;
            const qreal fraction = device + epsilon - std::floor(device + epsilon);
            const qreal distance = qBound(-0.45, 0.25 - fraction, 0.0);
            const qreal pixel = std::floor(device + epsilon - distance + 0.5);
            translation = (pixel + distance + epsilon - device) / m_scale;

            // The precision of QFixed. If the position of a letter is not one of its multiples, the pixel and the part of a pixel that are
            // determined by QSGTextMaskMaterial do not always belong together
            offset = std::round((device - pixel) / m_scale * 64) / 64;
        };

        const QPointF position = textPosition();
        align(position.x(), m_padding.x(), offset.rx(), translation.rx());
        align(position.y(), m_padding.y(), offset.ry(), translation.ry());
    }

    // the text is rendered again if this changes
    if ((m_offset - offset).manhattanLength() > 1e-3 || (m_translation - translation).manhattanLength() > 1e-3) {
        m_offset = offset;
        m_translation = translation;
        Q_EMIT offsetChanged();
    }
}

void TextAligner::checkPosition()
{
    const QPointF position = textPosition();
    if (m_lastPosition != position) {
        m_lastPosition = position;
        // the text is rendered again each time, this can wait while something is scrolled
        if (!m_timer.isActive()) {
            updateOffset();
        }
        m_timer.start(50, this);
    }
}

void TextAligner::timerEvent(QTimerEvent *event)
{
    if (event->timerId() == m_timer.timerId()) {
        m_timer.stop();
        updateOffset();
    } else {
        QQuickItem::timerEvent(event);
    }
}

//______________________________________________________________
LabelAligner::LabelAligner(QQuickItem *parent)
    : TextHelper(parent)
{
}

void LabelAligner::componentComplete()
{
    QQuickItem::componentComplete();
    updateFormat();
    updateOffset();
}

void LabelAligner::itemChange(const ItemChange change, const ItemChangeData &value)
{
    TextHelper::itemChange(change, value);
    if (change == ItemSceneChange || change == ItemDevicePixelRatioHasChanged) {
        updateOffset();
    }
}

void LabelAligner::setText(const QString &text)
{
    if (m_text != text) {
        m_text = text;
        updateFormat();
        updateOffset();
    }
}

void LabelAligner::setTextFormat(const int format)
{
    if (m_textFormat != format) {
        m_textFormat = format;
        updateFormat();
    }
}

void LabelAligner::updateFormat()
{
    if (!isComponentComplete()) {
        return;
    }

    const bool isPlainText = m_textFormat == Qt::PlainText || (m_textFormat == Qt::AutoText && !Qt::mightBeRichText(m_text));
    if (m_isPlainText != isPlainText) {
        m_isPlainText = isPlainText;
        updateOffset();
    }
}

void LabelAligner::setFont(const QFont &font)
{
    if (m_font != font) {
        m_font = font;
        updateOffset();
        if (StyleManager::hasSubpixelText()) {
            polish();
        }
    }
}

void LabelAligner::setTextBaseline(const qreal baseline)
{
    if (m_textBaseline != baseline) {
        m_textBaseline = baseline;
        updateOffset();
    }
}

void LabelAligner::updateOffset()
{
    if (!isComponentComplete()) {
        return;
    }

    // a rich text is painted by a QTextDocument
    const qreal height = m_isPlainText ? LineMetrics::of(m_text, m_font).height : 0;
    qreal offset = (std::ceil(height) - height) / 2;

    // QPainter only rounds the result
    if (window() && window()->rendererInterface()->graphicsApi() != QSGRendererInterface::Software) {
        const qreal scale = window()->effectiveDevicePixelRatio();
        const qreal device = m_textBaseline * scale;
        offset += (device - qRound(device)) / scale;
    }

    if (!qFuzzyCompare(1 + m_offset, 1 + offset)) {
        m_offset = offset;
        Q_EMIT offsetChanged();
    }
}

}

#include "moc_textaligner.cpp"
