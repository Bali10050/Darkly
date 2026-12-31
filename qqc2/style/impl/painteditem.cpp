/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "painteditem.h"

#include "cutoutnode.h"
#include "darklystateanimation.h"
#include "popupalignment.h"
#include "windowitems.h"

#include <QPainter>
#include <QQuickWindow>
#include <QSGImageNode>
#include <QSGNinePatchNode>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QSGTransformNode>
#include <QThread>
#include <QtMath>

#include <numeric>

namespace Darkly
{

namespace
{

//* differences that are caused by rounding errors
constexpr qreal s_epsilon = 1e-3;

/**
 * Items can also have fractional coordinates, since they are often centered. There is no equivalent in QtWidgets, and it looks blurred.
 * They are painted as if they were at the next integer, and the result is moved to the closest pixel
 */
qreal alignedCoordinate(const qreal value)
{
    return std::floor(value + 0.5 + s_epsilon);
}

//* number of logical pixels that are the same as an integer number of physical ones, or 0
int alignedLength(const qreal scale)
{
    // the denominator is the same as in the fractional scale protocol of Wayland
    constexpr int denominator = 120;
    const int numerator = qRound(scale * denominator);
    if (numerator <= 0 || qAbs(scale * denominator - numerator) > s_epsilon) {
        return 0;
    }
    return denominator / std::gcd(numerator, denominator);
}

/**
 * Shows an image without interpolating between its pixels.
 *
 * Items can be anywhere, for example because the contents of a view are scrolled. The position on the screen depends on everything
 * above of this node, and it is known just before a frame is rendered. This is where it is moved to the closest pixel
 */
class ImageNode : public QSGTransformNode
{
public:
    explicit ImageNode(const std::shared_ptr<PositionNotifier> &notifier)
        : m_notifier(notifier)
    {
        setFlag(QSGNode::UsePreprocess);
    }

    //* \p padding is only valid if the image has to be stretched
    void setImage(QQuickWindow *window, const QImage &image, const QSize &size, const QMargins &padding)
    {
        QSGTexture *texture = window->createTextureFromImage(image, QQuickWindow::TextureCanUseAtlas);
        const QRectF rect(QPointF(0, 0), size);

        // nodes have to be complete before they are added, the software renderer looks at them immediately
        if (padding.isNull()) {
            delete m_ninePatchNode;
            m_ninePatchNode = nullptr;

            const bool isNew = !m_imageNode;
            if (isNew) {
                m_imageNode = window->createImageNode();
                m_imageNode->setOwnsTexture(true);
                // The same as the closest pixel for a node that is aligned. It only makes a difference if the item is transformed
                m_imageNode->setFiltering(QSGTexture::Linear);
            }
            m_imageNode->setTexture(texture);
            m_imageNode->setSourceRect(QRectF(QPointF(0, 0), image.size()));
            m_imageNode->setRect(rect);
            if (isNew) {
                appendChildNode(m_imageNode);
            }

        } else {
            delete m_imageNode;
            m_imageNode = nullptr;

            const bool isNew = !m_ninePatchNode;
            if (isNew) {
                m_ninePatchNode = window->createNinePatchNode();
            }
            m_ninePatchNode->setTexture(texture);
            m_ninePatchNode->setBounds(rect);
            m_ninePatchNode->setDevicePixelRatio(1);
            m_ninePatchNode->setPadding(padding.left(), padding.top(), padding.right(), padding.bottom());
            m_ninePatchNode->update();
            if (isNew) {
                appendChildNode(m_ninePatchNode);
            }
        }
    }

    void removeImage()
    {
        delete m_imageNode;
        m_imageNode = nullptr;
        delete m_ninePatchNode;
        m_ninePatchNode = nullptr;
    }

    //* replace what is below of these pixels of the image, before it is shown
    void setCutout(const QQuickWindow *window, const QColor &color, const QRect &rect, const std::array<qreal, 4> &radii, const bool inverted)
    {
        if (rect.isEmpty()) {
            delete m_cutoutNode;
            m_cutoutNode = nullptr;
            return;
        }

        const bool isNew = !m_cutoutNode;
        if (isNew) {
            m_cutoutNode = new CutoutNode(window);
        }
        m_cutoutColor = color;
        m_cutoutNode->setColor(color);
        if (inverted) {
            m_cutoutNode->setCorners(rect, radii);
        } else {
            m_cutoutNode->setRoundedRect(rect, radii);
        }
        if (isNew) {
            prependChildNode(m_cutoutNode);
        }
    }

    /**
     * \param scale number of physical pixels per logical one
     * \param renderScale the one that is used by the renderer, see PaintedItem::renderScale
     * \param offset position of the item in the image, in physical pixels
     */
    void setPosition(const qreal scale, const QSizeF &renderScale, const QPointF &offset)
    {
        m_scale = scale;
        m_renderScale = renderScale;
        m_offset = offset;
        align();
    }

    void preprocess() override
    {
        align();
    }

private:
    void align()
    {
        // position of the item, either in the window or in the texture of a layer
        QMatrix4x4 transform;
        qreal opacity = 1;
        const QSGNode *node = parent();
        for (; node && node->type() != QSGNode::RootNodeType; node = node->parent()) {
            if (node->type() == QSGNode::TransformNodeType) {
                transform = static_cast<const QSGTransformNode *>(node)->matrix() * transform;
            } else if (node->type() == QSGNode::OpacityNodeType) {
                opacity *= static_cast<const QSGOpacityNode *>(node)->opacity();
            }
        }

        if (m_cutoutNode) {
            // The background of the window is not a part of a layer. The item of a layer is hidden in the window, there is only its texture
            bool isLayer = false;
            for (const QSGNode *outer = node ? node->parent() : nullptr; outer && !isLayer; outer = outer->parent()) {
                isLayer = outer->isSubtreeBlocked();
                if (outer->type() == QSGNode::TransformNodeType) {
                    break;
                }
            }
            m_cutoutNode->setColor(isLayer ? QColor(Qt::transparent) : m_cutoutColor);
            m_cutoutNode->setInheritedOpacity(opacity);
        }

        QMatrix4x4 matrix;
        const float *values = transform.constData();
        const bool isTranslated = qFuzzyCompare(values[0], 1.0f) && qFuzzyCompare(values[5], 1.0f) && qFuzzyIsNull(values[1]) && qFuzzyIsNull(values[4])
            && qFuzzyIsNull(values[3]) && qFuzzyIsNull(values[7]);
        if (isTranslated) {
            const QPointF position(values[12], values[13]);
            const QPointF exact = position * m_scale - m_offset;
            const QPointF aligned(std::floor(exact.x() + 0.5 + s_epsilon), std::floor(exact.y() + 0.5 + s_epsilon));
            matrix.translate(aligned.x() / m_renderScale.width() - position.x(), aligned.y() / m_renderScale.height() - position.y());
            matrix.scale(1 / m_renderScale.width(), 1 / m_renderScale.height());

            // let the item know if it might look different here, but only once per position
            const QPointF distance = exact - aligned;
            const auto differs = [](const QPointF &first, const QPointF &second) {
                return (first - second).manhattanLength() > 10 * s_epsilon;
            };
            if (!differs(distance, QPointF())) {
                m_reportedDistance = QPointF();
            } else if (differs(distance, m_reportedDistance) && !m_notifier->pending.exchange(true)) {
                m_reportedDistance = distance;
                Q_EMIT m_notifier->moved();
            }

        } else {
            matrix.scale(1 / m_scale);
            matrix.translate(-m_offset.x(), -m_offset.y());
        }

        if (matrix != this->matrix()) {
            setMatrix(matrix);
        }
    }

    std::shared_ptr<PositionNotifier> m_notifier;
    CutoutNode *m_cutoutNode = nullptr;
    QColor m_cutoutColor;
    QSGImageNode *m_imageNode = nullptr;
    QSGNinePatchNode *m_ninePatchNode = nullptr;
    QPointF m_offset;
    qreal m_scale = 1;
    QSizeF m_renderScale = QSizeF(1, 1);
    QPointF m_reportedDistance;
};

}

PaintedItem::PaintedItem(QQuickItem *parent)
    : QQuickItem(parent)
    // it can be the render thread that releases it
    , m_notifier(new PositionNotifier, [](PositionNotifier *notifier) {
        notifier->deleteLater();
    })
{
    setFlag(ItemHasContents);

    connect(this, &PaintedItem::stateChanged, this, &PaintedItem::requestPaint);
    connect(StyleManager::self(), &StyleManager::changed, this, &PaintedItem::requestPaint);

    // the signal is emitted by the render thread
    connect(
        m_notifier.get(),
        &PositionNotifier::moved,
        this,
        [this]() {
            m_lastPosition = mapToScene(QPointF());
            m_positionTimer.start(50, this);
            checkGeometry();
        },
        Qt::QueuedConnection);
}

PaintedItem::~PaintedItem() = default;

void PaintedItem::componentComplete()
{
    QQuickItem::componentComplete();
    setTheme(static_cast<StyleManager::Theme *>(qmlAttachedPropertiesObject<StyleManager::Theme>(this, true)));
    requestPaint();
}

void PaintedItem::setTheme(StyleManager::Theme *theme)
{
    m_theme = theme;
    if (m_theme) {
        connect(m_theme, &StyleManager::Theme::colorsChanged, this, &PaintedItem::requestPaint);
        connect(m_theme, &StyleManager::Theme::colorSetChanged, this, &PaintedItem::requestPaint);
        connect(m_theme, &StyleManager::Theme::colorGroupChanged, this, &PaintedItem::requestPaint);
    }
}

void PaintedItem::updateWindow(QQuickWindow *window)
{
    WindowSurface *surface = WindowSurface::of(window);
    if (m_window != surface) {
        if (m_window) {
            disconnect(m_window, &WindowSurface::activeChanged, this, &PaintedItem::requestPaint);
            disconnect(m_window, &WindowSurface::changed, this, &PaintedItem::checkCutout);
        }
        m_window = surface;
        if (m_window) {
            connect(m_window, &WindowSurface::activeChanged, this, &PaintedItem::requestPaint);
            connect(m_window, &WindowSurface::changed, this, &PaintedItem::checkCutout);
        }
    }
}

void PaintedItem::requestPaint()
{
    // animations are started while the item is painted, which already uses their first value
    if (!m_painting && isVisible()) {
        polish();
    }
}

void PaintedItem::checkGeometry()
{
    if (alignedSize() != m_paintedSize || pixelOffset() != m_paintedOffset) {
        requestPaint();
    }
}

void PaintedItem::checkCutout()
{
    if (!m_painting && isVisible() && isComponentComplete() && cutout().value_or(Cutout()).color != m_cutoutColor) {
        requestPaint();
    }
}

void PaintedItem::setTrackedParent(QQuickItem *parent)
{
    if (m_trackedParent == parent) {
        return;
    }
    if (m_trackedParent) {
        disconnect(m_trackedParent, &QQuickItem::xChanged, this, &PaintedItem::checkGeometry);
        disconnect(m_trackedParent, &QQuickItem::yChanged, this, &PaintedItem::checkGeometry);
    }
    m_trackedParent = parent;
    if (m_trackedParent) {
        connect(m_trackedParent, &QQuickItem::xChanged, this, &PaintedItem::checkGeometry);
        connect(m_trackedParent, &QQuickItem::yChanged, this, &PaintedItem::checkGeometry);
    }
}

StateAnimation *PaintedItem::createAnimation()
{
    auto animation = new StateAnimation(this);
    addAnimation(animation);
    return animation;
}

void PaintedItem::addAnimation(FrameAnimation *animation)
{
    connect(animation, &QVariantAnimation::valueChanged, this, &PaintedItem::requestPaint);
    connect(animation, &QAbstractAnimation::finished, this, &PaintedItem::requestPaint);
    m_animations.append(animation);
}

void PaintedItem::updateFrames()
{
    // the steps of the animations are enough otherwise, there is one for each frame
    const bool isInterpolated = !m_threaded && !(m_window && m_window->isSynchronized());
    bool isAnimated = false;
    for (FrameAnimation *animation : std::as_const(m_animations)) {
        animation->setInterpolated(isInterpolated);
        isAnimated |= animation->isRunning();
    }

    if (isAnimated && isInterpolated) {
        if (!m_frameConnection) {
            m_frameConnection = connect(window(), &QQuickWindow::afterAnimating, this, &PaintedItem::requestPaint);
        }
    } else if (m_frameConnection) {
        disconnect(m_frameConnection);
    }
}

QPalette::ColorGroup PaintedItem::colorGroup() const
{
    if (!isEnabled()) {
        return QPalette::Disabled;
    }
    if (!isWindowActive()) {
        return QPalette::Inactive;
    }
    return m_theme ? static_cast<QPalette::ColorGroup>(m_theme->colorGroup()) : QPalette::Active;
}

StylePalette PaintedItem::palette(const QPalette::ColorGroup group) const
{
    StylePalette palette(StyleManager::self()->palette(m_theme, colorSet(), group, inheritsColors()));
    if (m_onView) {
        palette.setColor(QPalette::Base, palette.color(QPalette::Window));
    }
    return palette;
}

StyleManager::Theme::ColorSet PaintedItem::colorSet() const
{
    using Theme = StyleManager::Theme;
    if (!m_theme) {
        return Theme::Window;
    }

    if (!isEnabled() && m_theme->inherit()) {
        for (const QQuickItem *item = parentItem(); item; item = item->parentItem()) {
            const auto theme = static_cast<const Theme *>(qmlAttachedPropertiesObject<Theme>(item, false));
            if (theme && (item->isEnabled() || !theme->inherit())) {
                return theme->colorSet();
            }
        }
    }
    return m_theme->colorSet();
}

bool PaintedItem::isWindowActive() const
{
    return m_popup || !m_window || m_window->isActive();
}

QRect PaintedItem::visualRect(const QRect &bounds, const QRect &rect) const
{
    return m_mirrored ? rect.translated(2 * (bounds.right() - rect.right()) + rect.width() - bounds.width(), 0) : rect;
}

void PaintedItem::itemChange(const ItemChange change, const ItemChangeData &value)
{
    QQuickItem::itemChange(change, value);

    switch (change) {
    case ItemSceneChange:
        // see renderScale
        disconnect(m_widthConnection);
        disconnect(m_heightConnection);
        disconnect(m_frameConnection);
        if (value.window) {
            const auto updateRenderScale = [this]() {
                if (m_paintedScale != std::floor(m_paintedScale)) {
                    update();
                }
            };
            m_widthConnection = connect(value.window, &QWindow::widthChanged, this, updateRenderScale);
            m_heightConnection = connect(value.window, &QWindow::heightChanged, this, updateRenderScale);
        }

        updateWindow(value.window);
        requestPaint();
        break;

    case ItemVisibleHasChanged:
        if (value.boolValue) {
            // what happened while it was hidden must not be animated now
            for (FrameAnimation *animation : std::as_const(m_animations)) {
                animation->reset();
            }
            requestPaint();
        }
        break;

    case ItemDevicePixelRatioHasChanged:
        if (m_window) {
            m_window->updateTextShift();
        }
        requestPaint();
        break;

    case ItemEnabledHasChanged:
        requestPaint();
        break;

    default:
        break;
    }
}

void PaintedItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    checkGeometry();
}

void PaintedItem::timerEvent(QTimerEvent *event)
{
    if (event->timerId() != m_positionTimer.timerId()) {
        QQuickItem::timerEvent(event);
        return;
    }

    // Painting it again for each frame would be a waste of time while something is scrolled. Wait until it has stopped
    const QPointF position = mapToScene(QPointF());
    if (position == m_lastPosition) {
        m_positionTimer.stop();
        m_notifier->pending = false;
        checkGeometry();
    }
    m_lastPosition = position;
}

qreal PaintedItem::scaleFactor() const
{
    return window() ? window()->effectiveDevicePixelRatio() : 1;
}

QSizeF PaintedItem::renderScale() const
{
    const qreal scale = scaleFactor();
    if (scale == std::floor(scale) || window()->rendererInterface()->graphicsApi() == QSGRendererInterface::Software) {
        return QSizeF(scale, scale);
    }

    // The size of the window in logical pixels that is assumed by QQuickWindowPrivate::renderSceneGraph is an integer. It is
    // stretched to the size in physical ones, which is also an integer
    const auto renderScale = [scale](const int length) {
        const int physical = qRound(length * scale);
        const int logical = qRound(physical / scale);
        return logical > 0 ? qreal(physical) / logical : scale;
    };
    return QSizeF(renderScale(window()->width()), renderScale(window()->height()));
}

QPointF PaintedItem::pixelOffset() const
{
    const qreal scale = scaleFactor();
    const QMargins margins = paintMargins();
    if (scale == std::floor(scale)) {
        return QPointF(margins.left(), margins.top()) * scale;
    }

    const QPointF position = PopupAlignment::map(this);
    const auto offset = [scale](const qreal value, const int margin) {
        const qreal device = (alignedCoordinate(value) - margin) * scale;
        const qreal result = device - std::floor(device + s_epsilon);
        return margin * scale + (qAbs(result) < s_epsilon ? 0 : result);
    };
    return QPointF(offset(position.x(), margins.left()), offset(position.y(), margins.top()));
}

QSize PaintedItem::alignedSize() const
{
    const QSizeF size = contentsSize();
    if (size == size.toSize()) {
        return size.toSize();
    }

    const QPointF position = window() ? PopupAlignment::map(this) : QPointF();
    const auto length = [](const qreal start, const qreal length) {
        return int(std::floor(start + length + 0.5 + s_epsilon) - std::floor(start + 0.5 + s_epsilon));
    };
    return QSize(length(position.x(), size.width()), length(position.y(), size.height()));
}

void PaintedItem::updatePolish()
{
    QQuickItem::updatePolish();

    if (!window() || !isVisible() || !isComponentComplete()) {
        return;
    }

    m_painting = true;
    updateAnimations();
    updateFrames();

    const QSize size = alignedSize();
    m_paintedSize = size;
    const bool hasImage = !size.isEmpty() && hasContents();
    const std::optional<Cutout> cutout = size.isEmpty() ? std::nullopt : this->cutout();
    if (!hasImage && !m_image.isNull()) {
        m_image = QImage();
        m_imageChanged = true;
        update();
    }
    if (!hasImage && !cutout) {
        setCutout(QColor(), QRect());
        m_painting = false;
        return;
    }

    const qreal scale = scaleFactor();
    const QPointF offset = pixelOffset();
    setTrackedParent(scale != std::floor(scale) ? parentItem() : nullptr);

    // widgets have as many pixels as there are between the closest pixels to their edges
    const QMargins outer = paintMargins();
    const auto pixelSize = [&](const QSize &size) {
        return QSize(int(std::floor(offset.x() + (size.width() + outer.right()) * scale + 0.5 + s_epsilon)),
                     int(std::floor(offset.y() + (size.height() + outer.bottom()) * scale + 0.5 + s_epsilon)));
    };
    m_pixelSize = pixelSize(size);

    if (cutout) {
        const auto closestPixel = [](const qreal value) {
            return int(std::floor(value + 0.5 + s_epsilon));
        };
        const QRectF area(QRectF(offset, QSizeF(size) * scale).marginsRemoved(QMarginsF(1, 1, 1, 1) * cutout->margin * scale));
        const QRect rect(QPoint(closestPixel(area.left()), closestPixel(area.top())), QPoint(closestPixel(area.right()) - 1, closestPixel(area.bottom()) - 1));
        std::array<qreal, 4> radii = cutout->radii;
        for (qreal &radius : radii) {
            radius *= scale;
        }
        setCutout(cutout->color, rect, radii, cutout->inverted);
    } else {
        setCutout(QColor(), QRect());
    }

    if (!hasImage) {
        m_paintedOffset = offset;
        m_paintedScale = scale;
        m_painting = false;
        return;
    }

    // leave out what is only repeated. The remaining length must end at the same part of a pixel
    QRect rect(QPoint(0, 0), size);
    QPoint center;
    const auto margins = outer.isNull() ? stretchMargins() : std::nullopt;
    if (const int step = margins ? alignedLength(scale) : 0) {
        const auto shorten = [scale, step](const int length, const int first, const int last, const qreal start, int *center) {
            // a few more pixels, because the ones next to the edges can still be a bit different at fractional scale factors
            constexpr int minimum = 8;
            const int excess = (length - first - last - minimum) / step * step;
            if (excess < 2 * minimum) {
                return length;
            }
            *center = qCeil(start + (first + minimum / 2) * scale);
            return length - excess;
        };
        rect.setWidth(shorten(size.width(), margins->left(), margins->right(), offset.x(), &center.rx()));
        rect.setHeight(shorten(size.height(), margins->top(), margins->bottom(), offset.y(), &center.ry()));
    }

    const QSize imageSize = pixelSize(rect.size());
    if (imageSize == m_pixelSize) {
        m_padding = QMargins();
    } else {
        // directions that are not stretched must have padding as well
        const int left = center.x() > 0 ? center.x() : imageSize.width() / 2;
        const int top = center.y() > 0 ? center.y() : imageSize.height() / 2;
        m_padding = QMargins(left, top, imageSize.width() - left - 1, imageSize.height() - top - 1);
    }

    QImage image(imageSize, QImage::Format_ARGB32_Premultiplied);
    image.setDevicePixelRatio(scale);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    // see QStylePainter::begin
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.translate(offset / scale);
    paint(&painter, rect);
    painter.end();
    image.setDevicePixelRatio(1);

    // The image starts at the pixel that contains the edge of the item. Widgets start at the closest one
    const bool skipColumn = offset.x() - outer.left() * scale >= 0.5 - s_epsilon;
    const bool skipRow = offset.y() - outer.top() * scale >= 0.5 - s_epsilon;
    if (skipColumn || skipRow) {
        painter.begin(&image);
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.fillRect(0, 0, skipColumn ? 1 : 0, image.height(), Qt::transparent);
        painter.fillRect(0, 0, image.width(), skipRow ? 1 : 0, Qt::transparent);
        painter.end();
    }

    m_image = image;
    m_imageChanged = true;
    m_paintedOffset = offset;
    m_paintedScale = scale;
    m_painting = false;
    update();
}

void PaintedItem::setCutout(const QColor &color, const QRect &rect, const std::array<qreal, 4> &radii, const bool inverted)
{
    if (m_cutoutColor != color || m_cutoutRect != rect || m_cutoutRadii != radii || m_cutoutInverted != inverted) {
        m_cutoutColor = color;
        m_cutoutRect = rect;
        m_cutoutRadii = radii;
        m_cutoutInverted = inverted;
        m_cutoutChanged = true;
        update();
    }
}

QSGNode *PaintedItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    m_threaded = QThread::currentThread() != thread();

    auto node = static_cast<ImageNode *>(oldNode);
    if (m_image.isNull() && m_cutoutRect.isEmpty()) {
        delete node;
        return nullptr;
    }

    if (!node) {
        node = new ImageNode(m_notifier);
        m_imageChanged = true;
        m_cutoutChanged = true;
    }

    if (m_imageChanged) {
        if (m_image.isNull()) {
            node->removeImage();
        } else {
            node->setImage(window(), m_image, m_pixelSize, m_padding);
        }
        m_imageChanged = false;
    }
    if (m_cutoutChanged) {
        node->setCutout(window(), m_cutoutColor, m_cutoutRect, m_cutoutRadii, m_cutoutInverted);
        m_cutoutChanged = false;
    }
    node->setPosition(m_paintedScale, renderScale(), m_paintedOffset);
    return node;
}

}

#include "moc_painteditem.cpp"
