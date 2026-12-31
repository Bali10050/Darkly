/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2018 Vlad Zahorodnii <vlad.zahorodnii@kde.org>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "darklypopupshadow.h"

#include "darkly.h"
#include "darklyboxshadowrenderer.h"
#include "darklystyleconfigdata.h"

#include <KWindowSystem>

#include <QPainter>

namespace Darkly
{

namespace
{

struct ShadowParams {
    QPoint offset;
    int radius = 0;
    qreal opacity = 0;

    void operator*=(const qreal factor)
    {
        offset *= factor;
        radius = qRound(radius * factor);
    }
};

struct CompositeShadowParams {
    QPoint offset;
    ShadowParams shadow1;
    ShadowParams shadow2;

    void operator*=(const qreal factor)
    {
        offset *= factor;
        shadow1 *= factor;
        shadow2 *= factor;
    }
};

CompositeShadowParams lookupShadowParams(const int size)
{
    switch (size) {
    case StyleConfigData::ShadowNone:
        return {};
    case StyleConfigData::ShadowSmall:
        return {QPoint(0, 3), {QPoint(0, 0), 12, 0.26}, {QPoint(0, -2), 6, 0.16}};
    case StyleConfigData::ShadowMedium:
        return {QPoint(0, 4), {QPoint(0, 0), 16, 0.24}, {QPoint(0, -2), 8, 0.14}};
    case StyleConfigData::ShadowVeryLarge:
        return {QPoint(0, 6), {QPoint(0, 0), 24, 0.2}, {QPoint(0, -3), 12, 0.1}};
    case StyleConfigData::ShadowLarge:
    default:
        return {QPoint(0, 5), {QPoint(0, 0), 20, 0.22}, {QPoint(0, -3), 10, 0.12}};
    }
}

int lookupIntensity(const int intensity)
{
    switch (intensity) {
    case StyleConfigData::Low:
        return 1;
    case StyleConfigData::Medium:
        return 2;
    case StyleConfigData::Maximum:
        return 4;
    case StyleConfigData::High:
    default:
        return 3;
    }
}

QColor withOpacity(QColor color, const qreal opacity)
{
    // colors can not be more than opaque, and a warning is all that would happen
    color.setAlphaF(qBound(0.0, opacity, 1.0));
    return color;
}

}

PopupShadow PopupShadow::create(const qreal scale)
{
    CompositeShadowParams params = lookupShadowParams(StyleConfigData::shadowSize());
    if (qMax(params.shadow1.radius, params.shadow2.radius) == 0) {
        return {};
    }
    params *= scale;

    const QColor color = StyleConfigData::shadowColor();
    const qreal strength = qreal(StyleConfigData::shadowStrength() * lookupIntensity(StyleConfigData::shadowIntensity())) / 255.0;
    const qreal frameRadius = StyleConfigData::cornerRadius() * scale;

    // the widget style only multiplies the size of the shadow. Compositors on Wayland do this with the result
    const qreal overlap = int(Metrics::Shadow_Overlap) * (KWindowSystem::isPlatformWayland() ? scale : 1);

    const QSize boxSize =
        BoxShadowRenderer::calculateMinimumBoxSize(params.shadow1.radius).expandedTo(BoxShadowRenderer::calculateMinimumBoxSize(params.shadow2.radius));

    BoxShadowRenderer shadowRenderer;
    shadowRenderer.setBorderRadius(frameRadius);
    shadowRenderer.setBoxSize(boxSize);
    shadowRenderer.addShadow(params.shadow1.offset, params.shadow1.radius, withOpacity(color, params.shadow1.opacity * strength));
    shadowRenderer.addShadow(params.shadow2.offset, params.shadow2.radius, withOpacity(color, params.shadow2.opacity * strength));

    PopupShadow shadow;
    shadow.image = shadowRenderer.render();

    const QRect outerRect(QPoint(0, 0), shadow.image.size());
    QRect boxRect(QPoint(0, 0), boxSize);
    boxRect.moveCenter(outerRect.center());

    shadow.margins = QMargins(qRound(boxRect.left() - outerRect.left() - overlap - params.offset.x()),
                              qRound(boxRect.top() - outerRect.top() - overlap - params.offset.y()),
                              qRound(outerRect.right() - boxRect.right() - overlap + params.offset.x()),
                              qRound(outerRect.bottom() - boxRect.bottom() - overlap + params.offset.y()));
    shadow.center = outerRect.center();

    // Mask out inner rect.
    QPainter painter(&shadow.image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.drawRoundedRect(outerRect - shadow.margins, frameRadius, frameRadius);

    // Draw outline.
    painter.setPen(withOpacity(Qt::black, 0.1 * strength));
    painter.setBrush(Qt::NoBrush);
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.drawRoundedRect(outerRect - shadow.margins, frameRadius - 1, frameRadius - 1);

    return shadow;
}

QImage PopupShadow::composed(const QSize &size) const
{
    // position between the corners in the result, and how much of the image has to be skipped after that
    const auto cut = [](const int length, const int first, const int available, int *skipped) {
        const int last(length - first - 1);
        *skipped = qMax(0, length - available);
        if (first + last <= available) {
            return first;
        }
        return qBound(0, (first + available - last) / 2, available);
    };

    int skippedX, skippedY;
    const int x = cut(image.width(), center.x(), size.width(), &skippedX);
    const int y = cut(image.height(), center.y(), size.height(), &skippedY);

    // stretched as well, if only one of the directions is too small
    const int stretchedX = qMax(0, size.width() - image.width());
    const int stretchedY = qMax(0, size.height() - image.height());

    QImage result(size, QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::transparent);
    QPainter painter(&result);
    painter.setCompositionMode(QPainter::CompositionMode_Source);

    struct Part {
        int source;
        int sourceLength;
        int target;
        int targetLength;
    };
    const auto split = [](const int length, const int available, const int position, const int skipped, const int stretched) {
        QList<Part> parts;
        if (stretched > 0) {
            parts << Part{0, position, 0, position} << Part{position, 1, position, 1 + stretched}
                  << Part{position + 1, length - position - 1, position + 1 + stretched, length - position - 1};
        } else {
            parts << Part{0, position, 0, position} << Part{position + skipped, available - position, position, available - position};
        }
        return parts;
    };

    const QList<Part> columns = split(image.width(), size.width(), x, skippedX, stretchedX);
    const QList<Part> rows = split(image.height(), size.height(), y, skippedY, stretchedY);
    for (const Part &row : rows) {
        for (const Part &column : columns) {
            painter.drawImage(QRect(column.target, row.target, column.targetLength, row.targetLength),
                              image,
                              QRect(column.source, row.source, column.sourceLength, row.sourceLength));
        }
    }

    return result;
}

}
