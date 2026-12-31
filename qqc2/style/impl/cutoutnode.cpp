/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "cutoutnode.h"

#include <QFile>
#include <QQuickGraphicsConfiguration>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QSGMaterialShader>
#include <QtMath>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Darkly
{

namespace
{

using Color = std::array<float, 4>;

//* premultiplied, with the same rounding as QPainter
Color premultiplied(const QColor &color)
{
    const QRgb pixel = qPremultiply(color.rgba());
    return {qRed(pixel) / 255.0f, qGreen(pixel) / 255.0f, qBlue(pixel) / 255.0f, qAlpha(pixel) / 255.0f};
}

struct Vertex {
    float x;
    float y;
    Color color;
};

/**
 * Modifies the pixels that are already there. The shaders are the ones of QSGVertexColorMaterial, only the blend mode is different.
 *
 * To replace a part of a pixel, the result has to be: old pixel * (1 - opacity) + color * opacity. Both parts are a step of their own
 */
class BlendMaterial : public QSGMaterial
{
public:
    enum Step {
        Erase,
        Fill,
    };

    explicit BlendMaterial(const Step step)
        : m_step(step)
    {
        setFlag(Blending);
    }

    static QString shader(const QLatin1StringView stage)
    {
        return QLatin1StringView(":/qt-project.org/scenegraph/shaders_ng/vertexcolor.%1.qsb").arg(stage);
    }

    static bool isSupported()
    {
        static const bool result = QFile::exists(shader(QLatin1StringView("vert"))) && QFile::exists(shader(QLatin1StringView("frag")));
        return result;
    }

    QSGMaterialType *type() const override
    {
        static std::array<QSGMaterialType, 2> types;
        return &types[m_step];
    }

    int compare(const QSGMaterial *) const override
    {
        // the colors are in the geometry
        return 0;
    }

    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;

private:
    const Step m_step;
};

class BlendShader : public QSGMaterialShader
{
public:
    explicit BlendShader(const BlendMaterial::Step step)
        : m_step(step)
    {
        setShaderFileName(VertexStage, BlendMaterial::shader(QLatin1StringView("vert")));
        setShaderFileName(FragmentStage, BlendMaterial::shader(QLatin1StringView("frag")));
        setFlag(UpdatesGraphicsPipelineState);
    }

    bool updateUniformData(RenderState &state, QSGMaterial *, QSGMaterial *) override
    {
        char *data = state.uniformData()->data();
        bool changed = false;
        if (state.isMatrixDirty()) {
            const QMatrix4x4 matrix = state.combinedMatrix();
            std::memcpy(data, matrix.constData(), 16 * sizeof(float));
            changed = true;
        }
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(data + 16 * sizeof(float), &opacity, sizeof(opacity));
            changed = true;
        }
        return changed;
    }

    bool updateGraphicsPipelineState(RenderState &, GraphicsPipelineState *state, QSGMaterial *, QSGMaterial *) override
    {
        state->blendEnable = true;
        state->separateBlendFactors = false;
        state->srcColor = m_step == BlendMaterial::Erase ? GraphicsPipelineState::Zero : GraphicsPipelineState::One;
        state->dstColor = m_step == BlendMaterial::Erase ? GraphicsPipelineState::OneMinusSrcAlpha : GraphicsPipelineState::One;
        return true;
    }

private:
    const BlendMaterial::Step m_step;
};

QSGMaterialShader *BlendMaterial::createShader(QSGRendererInterface::RenderMode) const
{
    return new BlendShader(m_step);
}

const QSGGeometry::AttributeSet &vertexAttributes()
{
    static const std::array<QSGGeometry::Attribute, 2> attributes = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 4, QSGGeometry::FloatType),
    };
    static const QSGGeometry::AttributeSet set = {int(attributes.size()), sizeof(Vertex), attributes.data()};
    return set;
}

QSGGeometryNode *createNode(const QSGGeometry::AttributeSet &attributes, QSGMaterial *material)
{
    auto geometry = new QSGGeometry(attributes, 0);
    geometry->setDrawingMode(QSGGeometry::DrawTriangles);

    auto node = new QSGGeometryNode;
    node->setGeometry(geometry);
    node->setMaterial(material);
    node->setFlags(QSGNode::OwnsGeometry | QSGNode::OwnsMaterial);
    return node;
}

//* how much of a pixel is inside of a rounded corner. The one in the corner has the position 0, 0
qreal cornerCoverage(const qreal radius, const int column, const int row)
{
    const qreal x = radius - column - 0.5;
    const qreal y = radius - row - 0.5;
    return x <= 0 || y <= 0 ? 1 : qBound(0.0, radius + 0.5 - std::hypot(x, y), 1.0);
}

//* two triangles
std::array<QPointF, 6> corners(const QRectF &rect)
{
    return {rect.topLeft(), rect.topRight(), rect.bottomLeft(), rect.topRight(), rect.bottomRight(), rect.bottomLeft()};
}

}

CutoutNode::CutoutNode(const QQuickWindow *window)
    : m_hasDepthBuffer(window->graphicsConfiguration().isDepthBufferEnabledFor2D())
    , m_opaqueNode(createNode(QSGGeometry::defaultAttributes_Point2D(), new QSGFlatColorMaterial))
{
    appendChildNode(m_opaqueNode);
    if (BlendMaterial::isSupported()) {
        m_eraseNode = createNode(vertexAttributes(), new BlendMaterial(BlendMaterial::Erase));
        appendChildNode(m_eraseNode);
        m_fillNode = createNode(vertexAttributes(), new BlendMaterial(BlendMaterial::Fill));
        appendChildNode(m_fillNode);
    }
}

void CutoutNode::setColor(const QColor &color)
{
    if (m_color == color) {
        return;
    }
    m_color = color;

    // the material multiplies the color with its alpha channel again
    const Color pixel = premultiplied(color);
    const float alpha = pixel[3] > 0 ? pixel[3] : 1;
    auto material = static_cast<QSGFlatColorMaterial *>(m_opaqueNode->material());
    material->setColor(QColor::fromRgbF(pixel[0] / alpha, pixel[1] / alpha, pixel[2] / alpha, pixel[3]));
    material->setFlag(QSGMaterial::Blending, false);
    m_opaqueNode->markDirty(DirtyMaterial);
    updateGeometry();
}

void CutoutNode::setRects(const QList<QRectF> &rects)
{
    QList<Area> areas;
    for (const QRectF &rect : rects) {
        areas.append({rect});
    }
    setAreas(areas);
}

void CutoutNode::setRoundedRect(const QRect &rect, const std::array<qreal, 4> &radii)
{
    const qreal maximum = qMin(rect.width(), rect.height()) / 2.0;
    const auto radius = [&radii, maximum](const int corner) {
        return qBound(0.0, radii[corner], maximum);
    };

    QList<Area> areas;
    // number of pixels at the end of a row that are not completely inside
    const auto addEdge = [&areas](const qreal radius, const int row, const QPoint &corner, const int direction) {
        int column = 0;
        for (; column < radius; ++column) {
            const qreal coverage = cornerCoverage(radius, column, row);
            if (coverage >= 1) {
                break;
            }
            if (coverage > 0) {
                areas.append({QRectF(corner.x() + direction * column, corner.y(), 1, 1), float(coverage)});
            }
        }
        return column;
    };
    const auto addRow = [&](const int row, const int y, const qreal leftRadius, const qreal rightRadius) {
        const int left = rect.left() + addEdge(leftRadius, row, QPoint(rect.left(), y), 1);
        const int right = rect.right() - addEdge(rightRadius, row, QPoint(rect.right(), y), -1);
        if (right >= left) {
            areas.append({QRectF(left, y, right - left + 1, 1)});
        }
    };

    const int top = qCeil(qMax(radius(0), radius(1)));
    const int bottom = qMin(qCeil(qMax(radius(3), radius(2))), rect.height() - top);
    for (int row = 0; row < top; ++row) {
        addRow(row, rect.top() + row, radius(0), radius(1));
    }
    if (rect.height() > top + bottom) {
        areas.append({QRectF(rect.adjusted(0, top, 0, -bottom))});
    }
    for (int row = 0; row < bottom; ++row) {
        addRow(row, rect.bottom() - row, radius(3), radius(2));
    }
    setAreas(areas);
}

void CutoutNode::setCorners(const QRect &rect, const std::array<qreal, 4> &radii)
{
    QList<Area> areas;
    const auto addCorner = [&areas](const qreal radius, const QPoint &corner, const QPoint &direction) {
        for (int row = 0; row < radius; ++row) {
            for (int column = 0; column < radius; ++column) {
                const qreal coverage = 1 - cornerCoverage(radius, column, row);
                if (coverage <= 0) {
                    break;
                }
                areas.append({QRectF(corner.x() + direction.x() * column, corner.y() + direction.y() * row, 1, 1), float(coverage)});
            }
        }
    };
    addCorner(radii[0], rect.topLeft(), QPoint(1, 1));
    addCorner(radii[1], rect.topRight(), QPoint(-1, 1));
    addCorner(radii[2], rect.bottomRight(), QPoint(-1, -1));
    addCorner(radii[3], rect.bottomLeft(), QPoint(1, -1));
    setAreas(areas);
}

void CutoutNode::setInheritedOpacity(const qreal opacity)
{
    // this is where the scene graph starts to blend nodes without blending as well
    const bool isOpaque = opacity > 0.999;

    // Items that are on top of others can be a bit translucent all of the time, for example the notifications of Kirigami. The text below of
    // them would still be visible. It is only possible to see through the ones that are more translucent than this, and while they fade in
    constexpr qreal minimum = 0.7;
    constexpr qreal maximum = 0.8;
    const qreal visible = opacity > minimum ? qMin(minimum + (opacity - minimum) * (1 - minimum) / (maximum - minimum), 1.0) : opacity;
    const float strength = isOpaque || opacity <= minimum ? 1 : float(visible / opacity);

    if (m_opaque != isOpaque || !qFuzzyCompare(m_strength, strength)) {
        m_opaque = isOpaque;
        m_strength = strength;
        updateGeometry();
    }
}

void CutoutNode::setAreas(const QList<Area> &areas)
{
    m_areas = areas;
    updateGeometry();
}

void CutoutNode::updateGeometry()
{
    QList<Area> opaque;
    QList<Area> blended;
    for (const Area &area : std::as_const(m_areas)) {
        if (!m_eraseNode) {
            // no antialiasing and no transitions
            if (m_opaque && area.coverage >= 0.5) {
                opaque.append(area);
            }
        } else if (m_opaque && m_hasDepthBuffer && area.coverage >= 1) {
            opaque.append(area);
        } else {
            blended.append(area);
        }
    }

    m_opaqueNode->geometry()->allocate(6 * opaque.size());
    auto points = m_opaqueNode->geometry()->vertexDataAsPoint2D();
    for (const Area &area : std::as_const(opaque)) {
        for (const QPointF &corner : corners(area.rect)) {
            (points++)->set(corner.x(), corner.y());
        }
    }
    m_opaqueNode->markDirty(DirtyGeometry);

    if (!m_eraseNode) {
        return;
    }
    const Color color = premultiplied(m_color);
    for (QSGGeometryNode *node : {m_eraseNode, m_fillNode}) {
        if (node->geometry()->vertexCount() == 0 && blended.isEmpty()) {
            continue;
        }
        node->geometry()->allocate(6 * blended.size());
        auto vertices = static_cast<Vertex *>(node->geometry()->vertexData());
        for (const Area &area : std::as_const(blended)) {
            const float coverage = area.coverage * m_strength;
            Vertex vertex = {0, 0, {0, 0, 0, coverage}};
            if (node == m_fillNode) {
                std::transform(color.cbegin(), color.cend(), vertex.color.begin(), [coverage](const float component) {
                    return component * coverage;
                });
            }
            for (const QPointF &corner : corners(area.rect)) {
                vertex.x = float(corner.x());
                vertex.y = float(corner.y());
                *vertices++ = vertex;
            }
        }
        node->markDirty(DirtyGeometry);
    }
}

}
