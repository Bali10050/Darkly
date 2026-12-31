/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef CUTOUTNODE_H
#define CUTOUTNODE_H

#include <QColor>
#include <QList>
#include <QRectF>
#include <QSGNode>

#include <array>

class QQuickWindow;
class QSGGeometryNode;

namespace Darkly
{

/**
 * Replaces everything that is below of an area.
 *
 * Nodes without blending are rendered first, and nothing can be painted behind of them afterwards. The color can still be translucent, it is
 * just written into the window. This is not possible for antialiased edges and while something fades in. These pixels have to be mixed with
 * the ones that are already there, which needs another blend mode than the one of the scene graph. The same is done for everything if there is
 * no depth buffer, because all nodes are blended then. This is an option for devices that do not have much memory
 */
class CutoutNode : public QSGNode
{
public:
    explicit CutoutNode(const QQuickWindow *window);

    void setColor(const QColor &color);

    void setRects(const QList<QRectF> &rects);

    //* \param radii of the corners, clockwise from the top left one
    void setRoundedRect(const QRect &rect, const std::array<qreal, 4> &radii);

    //* everything in the rectangle that is not a part of the rounded one
    void setCorners(const QRect &rect, const std::array<qreal, 4> &radii);

    //* The opacity of all parents together. If something is nearly opaque, there is nothing left of what is below of it
    void setInheritedOpacity(qreal opacity);

private:
    struct Area {
        QRectF rect;
        float coverage = 1;
    };

    void setAreas(const QList<Area> &areas);
    void updateGeometry();

    const bool m_hasDepthBuffer;
    QSGGeometryNode *const m_opaqueNode;
    QSGGeometryNode *m_eraseNode = nullptr;
    QSGGeometryNode *m_fillNode = nullptr;
    QList<Area> m_areas;
    QColor m_color;
    float m_strength = 1; ///< the scene graph multiplies it with the inherited opacity
    bool m_opaque = true;
};

}

#endif
