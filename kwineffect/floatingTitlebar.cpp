#include <KDecoration3/Decoration>
#include <KDecoration3/DecoratedWindow>

#include <core/colorspace.h>
#include <core/graphicsbuffer.h>
#include <core/graphicsbufferview.h>
#include <core/pixelgrid.h>
#include <core/region.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <effect/effect.h>
#include <effect/effecthandler.h>
#include <opengl/eglcontext.h>
#include <opengl/glframebuffer.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/gltexture.h>
#include <opengl/glvertexbuffer.h>
#include <scene/backgroundeffectitem.h>
#include <scene/imageitem.h>
#include <scene/item.h>
#include <scene/itemgeometry.h>
#include <scene/surfaceitem.h>
#include <scene/windowitem.h>
#include <wayland/surface.h>

#include <KConfig>
#include <KConfigGroup>

#include <QColor>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QPainter>
#include <QPalette>
#include <QScopeGuard>
#include <QScreen>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>
#include <vector>

#include <dlfcn.h>
#include <link.h>

namespace KWin
{

    class OutputFrame;
    class RenderDevice;
    class SceneView;

    // KWin 6.7 returns nothing when it paints, newer versions return a bool
    using PaintResult = decltype(std::declval<Effect &>().paintWindow(std::declval<const RenderTarget &>(), std::declval<const RenderViewport &>(), nullptr, 0, std::declval<const Region &>(), std::declval<WindowPaintData &>()));

    // -------------------------------------------------------------------------
    // One build for KWin 6.8 and for master
    //
    // KWin does not keep its ABI from one version to the next, but nearly all that
    // this effect uses of it is the same in 6.8.4 and in master, which is to
    // become 6.9. These are not:
    //
    //  - Effect has a prePaintView() in master. KWin calls the functions that an
    //    effect overrides by their place in a table, and that one has moved all
    //    that come after it by one place.
    //  - drawWindow() has the render device as its first argument in master.
    //  - BackgroundEffectItem is told a rectangle in 6.8 and a region in master,
    //    and is not of the same size.
    //
    // Whichever of the two this was built with, these are looked up by name in
    // the KWin that it runs in, and the table is put together from KWin's own.
    // What else is different is not used: the members of Window are in other
    // places, so EffectWindow and the decoration are asked instead, and there is no
    // makeOpenGLContextCurrent() in master, so what was made in a context
    // remembers it, see InContext. A RenderTarget holds a buffer in master where it
    // held an image, but neither if it is made from a framebuffer, as those here are.
    //
    // A KWin in which something of this is not found is neither of the two, but a
    // later one that has changed. Then the effect is not loaded, see isSupported()
    // at the end, as it would crash KWin. Not every change can be noticed that way: what
    // the headers have inline is compiled into this effect. So build it anew when master
    // has moved on.
    //
    // KWin also turns down an effect that was built with another version before
    // it looks at any of this. Darkly's decoration gets around that, see
    // offerRoundedContent() there.
    // -------------------------------------------------------------------------
    class RunningKWin
    {
    public:
        // The functions of Effect that this effect overrides, and provides(), which it
        // calls for other effects, in the order that KWin declares them in
        enum Function {
            Reconfigure,
            PrePaintScreen,
            PrePaintWindow,
            PaintWindow,
            Provides,
            DrawWindow,
            IsActive,
            RequestedEffectChainPosition,
            BlocksDirectScanout,
            BorderActivated, // the last one of them all
            FunctionCount,
        };
        // Functions that take the effect as their first argument, which is how a
        // member function is called. Null for those that are not overridden.
        using Functions = std::array<const void *, FunctionCount>;

        static const RunningKWin &self()
        {
            static const RunningKWin kwin;
            return kwin;
        }

        // What is not as this effect needs it, empty if nothing
        const QByteArray &problem() const
        {
            return m_problem;
        }

        bool drawsOnDevice() const
        {
            return m_drawWindowOnDevice;
        }

        // Has KWin call `functions`, in the places where it looks for them
        void adopt(Effect *effect, const Functions &functions) const
        {
            static std::vector<const void *> table;
            if (table.empty()) {
                table.assign(m_table, m_table + m_size);
                // what comes before the first one is QObject's, and is as the compiler made it
                std::copy_n(tableOf(effect) - TableHead, m_places[Reconfigure], table.begin());
                for (int i = 0; i < FunctionCount; ++i) {
                    if (functions[i]) {
                        table[m_places[i]] = functions[i];
                    }
                }
            }
            const void *const *start = table.data() + TableHead;
            std::memcpy(static_cast<void *>(effect), &start, sizeof(start));
        }

        // Effect::drawWindow(), which goes on to the next effect and to KWin
        PaintResult drawWindow(Effect *effect, RenderDevice *device, const RenderTarget &renderTarget, const RenderViewport &viewport,
                               EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) const
        {
            if (m_drawWindowOnDevice) {
                return m_drawWindowOnDevice(effect, device, renderTarget, viewport, window, mask, deviceRegion, data);
            }
            return m_drawWindow(effect, renderTarget, viewport, window, mask, deviceRegion, data);
        }

        bool provides(Effect *effect, Effect::Feature feature) const
        {
            void *function = const_cast<void *>(tableOf(effect)[m_places[Provides] - TableHead]);
            return reinterpret_cast<bool (*)(Effect *, Effect::Feature)>(function)(effect, feature);
        }

        std::unique_ptr<BackgroundEffectItem> createBackgroundEffectItem(WindowItem *parent) const
        {
            // as much room as it takes in this KWin, which its own constructor fills
            void *room = ::operator new(BackgroundEffectItem::staticMetaObject.metaType().sizeOf());
            return std::unique_ptr<BackgroundEffectItem>(new (room) BackgroundEffectItem(parent));
        }

        void setArea(BackgroundEffectItem *item, const RectF &area) const
        {
            if (m_setEffectRegion) {
                m_setEffectRegion(item, RegionF(area));
            } else {
                m_setEffectBoundingRect(item, area);
            }
        }

    private:
        static constexpr size_t TableHead = 2; // an offset and the type come first, and an effect points to what follows them

        static const void *const *tableOf(const Effect *effect)
        {
            const void *const *table;
            std::memcpy(&table, static_cast<const void *>(effect), sizeof(table));
            return table;
        }

        RunningKWin()
        {
            lookUp(m_drawWindow, "_ZN4KWin6Effect10drawWindowERKNS_12RenderTargetERKNS_14RenderViewportEPNS_12EffectWindowEiRKNS_6RegionERNS_15WindowPaintDataE");
            lookUp(m_drawWindowOnDevice, "_ZN4KWin6Effect10drawWindowEPNS_12RenderDeviceERKNS_12RenderTargetERKNS_14RenderViewportEPNS_12EffectWindowEiRKNS_6RegionERNS_15WindowPaintDataE");
            lookUp(m_setEffectBoundingRect, "_ZN4KWin20BackgroundEffectItem21setEffectBoundingRectERKNS_5RectFE");
            lookUp(m_setEffectRegion, "_ZN4KWin20BackgroundEffectItem15setEffectRegionERKNS_7RegionFE");
            if (!m_drawWindow == !m_drawWindowOnDevice) {
                m_problem = "drawWindow()";
            } else if (!m_setEffectBoundingRect == !m_setEffectRegion) {
                m_problem = "BackgroundEffectItem";
            } else if (Effect::staticMetaObject.metaType().sizeOf() != sizeof(Effect) || ImageItem::staticMetaObject.metaType().sizeOf() != sizeof(ImageItem)) {
                m_problem = "the size of Effect or ImageItem"; // these two are made here
            } else {
                readTable();
            }
        }

        template<typename Pointer>
        static void lookUp(Pointer &pointer, const char *name)
        {
            pointer = reinterpret_cast<Pointer>(dlsym(RTLD_DEFAULT, name));
        }

        // Finds the functions in the table that KWin has for Effect itself
        void readTable()
        {
            static constexpr std::array<const char *, FunctionCount> names{
                "_ZN4KWin6Effect11reconfigureE6QFlagsINS0_15ReconfigureFlagEE",
                "_ZN4KWin6Effect14prePaintScreenERNS_18ScreenPrePaintDataE",
                "_ZN4KWin6Effect14prePaintWindowEPNS_10RenderViewEPNS_12EffectWindowERNS_18WindowPrePaintDataE",
                "_ZN4KWin6Effect11paintWindowERKNS_12RenderTargetERKNS_14RenderViewportEPNS_12EffectWindowEiRKNS_6RegionERNS_15WindowPaintDataE",
                "_ZN4KWin6Effect8providesENS0_7FeatureE",
                nullptr, // drawWindow(), found already
                "_ZNK4KWin6Effect8isActiveEv",
                "_ZNK4KWin6Effect28requestedEffectChainPositionEv",
                "_ZNK4KWin6Effect19blocksDirectScanoutEv",
                "_ZN4KWin6Effect15borderActivatedENS_14ElectricBorderE",
            };
            lookUp(m_table, "_ZTVN4KWin6EffectE");
            if (!m_table) {
                m_problem = "Effect";
                return;
            }
            m_size = sizeOfTable();
            const size_t end = m_size ? m_size : 64;
            size_t place = TableHead;
            for (int i = 0; i < FunctionCount; ++i) {
                const void *function = nullptr;
                if (i == DrawWindow) {
                    function = m_drawWindow ? reinterpret_cast<const void *>(m_drawWindow) : reinterpret_cast<const void *>(m_drawWindowOnDevice);
                } else {
                    lookUp(function, names[i]);
                }
                // On from the one before, so that two that do the same, which a
                // compiler may make one of, are not taken for each other
                while (function && place < end && m_table[place] != function) {
                    ++place;
                }
                if (!function || place == end) {
                    m_problem = names[i] ? names[i] : "drawWindow()";
                    return;
                }
                m_places[i] = place++;
            }
            if (!m_size) {
                m_size = place;
            }
        }

        // How many places the table has, 0 if that cannot be told
        size_t sizeOfTable() const
        {
#ifdef __GLIBC__
            Dl_info info;
            ElfW(Sym) *symbol = nullptr;
            if (dladdr1(m_table, &info, reinterpret_cast<void **>(&symbol), RTLD_DL_SYMENT) && symbol) {
                return symbol->st_size / sizeof(void *);
            }
#endif
            return 0;
        }

        // Of either pair KWin has one
        PaintResult (*m_drawWindow)(Effect *, const RenderTarget &, const RenderViewport &, EffectWindow *, int, const Region &, WindowPaintData &) = nullptr;
        PaintResult (*m_drawWindowOnDevice)(Effect *, RenderDevice *, const RenderTarget &, const RenderViewport &, EffectWindow *, int, const Region &, WindowPaintData &) = nullptr;
        void (*m_setEffectBoundingRect)(BackgroundEffectItem *, const RectF &) = nullptr;
        void (*m_setEffectRegion)(BackgroundEffectItem *, const RegionF &) = nullptr;

        const void *const *m_table = nullptr;
        size_t m_size = 0;
        std::array<size_t, FunctionCount> m_places{};
        QByteArray m_problem;
    };

    // Remembers the OpenGL context that things were made in, as they can only be
    // deleted while it is the current one. Often none is: KWin has the effects get
    // ready for a frame, and tells them that a window is gone, at any time. And there
    // can be more than one, as each graphics card that KWin paints with has its own.
    class InContext
    {
    public:
        // Gives the context that was current back, see makeCurrent(). This is the
        // first member of what holds the things, so it goes last.
        ~InContext()
        {
            if (m_previous && m_previous != m_context.get()) {
                (void)m_previous->makeCurrent();
            }
        }

        // What is made from now on is made in the current context
        void enter()
        {
            if (!m_context) {
                m_context = EglContext::currentContext()->shared_from_this();
            }
        }

        // For the destructor of what holds these things, which comes before theirs.
        // The one that was current is current again afterwards: KWin may be getting
        // another graphics card's output ready, and would go on in this context.
        void makeCurrent()
        {
            if (m_context) {
                m_previous = EglContext::currentContext();
                (void)m_context->makeCurrent();
            }
        }

        EglContext *owner() const
        {
            return m_context.get();
        }

    private:
        std::shared_ptr<EglContext> m_context;
        EglContext *m_previous = nullptr;
    };

    // What is made once for every graphics card that paints. It is kept until the last of
    // the views that the card painted is gone, as the card itself may go with that one,
    // and its context must not be held on to then.
    template<typename Tools>
    class PerContext
    {
    public:
        // Those of the current context, while `view` is painted
        Tools &get(RenderView *view)
        {
            Entry &entry = m_entries[EglContext::currentContext()];
            entry.context.enter();
            if (view) {
                entry.views.insert(view);
            }
            return entry.tools;
        }

        void forgetView(RenderView *view)
        {
            for (auto it = m_entries.begin(); it != m_entries.end();) {
                it->second.views.erase(view);
                it = it->second.views.empty() ? m_entries.erase(it) : std::next(it);
            }
        }

        // Calls `function` with the tools of every context, which is made current for it
        template<typename Function>
        void forEach(Function function)
        {
            EglContext *previous = EglContext::currentContext();
            for (auto &[context, entry] : m_entries) {
                if (EglContext *owner = entry.context.owner(); owner && EglContext::currentContext() != owner) {
                    (void)owner->makeCurrent();
                }
                function(entry.tools);
            }
            if (previous && EglContext::currentContext() != previous) {
                (void)previous->makeCurrent();
            }
        }

    private:
        struct Entry {
            ~Entry()
            {
                context.makeCurrent();
            }

            InContext context;
            std::set<RenderView *> views;
            Tools tools;
        };
        std::map<EglContext *, Entry> m_entries;
    };

    // How Darkly has a window look. All of that is decided by its decoration, which
    // has the settings and the colours, and paints what is next to everything that
    // this effect adds. It says so in properties, explained in its init(), and this
    // effect goes by them alone.
    struct Look {
        bool maximized = false; // title bar, borders and the corners of the content in one piece
        qreal radius = 0;       // of the content's corners, in logical pixels
        QColor fill;            // what is behind the content, where it is cut off or leaves a gap
        QColor line;            // along the bottom edge of the content, no lines if not valid
        QColor topLine;         // the same along the top edge
        RectF blurShape;        // what the decoration's blur is to be cut to, if not empty
        qreal blurRadius = 0;
    };

    // Nothing if the window is not for this effect. It is for those that Darkly
    // decorates with a floating title bar: the rounded content, the corner fill and the
    // blur at the corners are all made for that look, and have no business with any
    // other decoration, or with Darkly's title bar when it is not floating.
    static std::optional<Look> lookOf(EffectWindow *window)
    {
        const KDecoration3::Decoration *decoration = window->decoration();
        if (!decoration || window->isFullScreen() || !(window->isNormalWindow() || window->isDialog()) || !window->screen()) {
            return std::nullopt;
        }
        const QVariant radius = decoration->property("darklyContentRadius");
        if (!radius.isValid()) {
            return std::nullopt;
        }
        const QColor line = decoration->property("darklyContentLine").value<QColor>();
        const QColor topLine = decoration->property("darklyContentTopLine").value<QColor>();
        return Look{
            .maximized = decoration->property("darklyShownMaximized").toBool(),
            .radius = radius.toReal(),
            .fill = decoration->property("darklyContentFill").value<QColor>(),
            .line = line,
            .topLine = topLine.isValid() ? topLine : line, // an older Darkly has one colour for both
            .blurShape = RectF(decoration->property("darklyBlurShape").toRectF()),
            .blurRadius = decoration->property("darklyBlurRadius").toReal(),
        };
    }

    // A colour the way that QPainter paints it, as a premultiplied pixel. The fill has
    // to be the same as the decoration next to it, and not a level off.
    static QRgb paintedPixel(const QColor &color)
    {
        QImage image(1, 1, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        painter.fillRect(image.rect(), color);
        painter.end();
        return *reinterpret_cast<const QRgb *>(image.constScanLine(0));
    }

    // Whether the decoration asks for blur behind it. Darkly does only while what
    // it paints is translucent, so while it does not the corners that are filled
    // to look like a part of it are opaque too, and get no blur either.
    static bool decorationAsksForBlur(EffectWindow *window)
    {
        const KDecoration3::Decoration *decoration = window->decoration();
        return decoration && !decoration->blurRegion().isEmpty();
    }

    // The corner radius of the window itself, as the decoration asks for it.
    // Window::borderRadius() starts out as the same, but some blur effects, Glass for
    // one, overwrite it with the radius they blur with, which must not change the
    // corners here.
    static BorderRadius decorationBorderRadius(EffectWindow *window)
    {
        const KDecoration3::Decoration *decoration = window->decoration();
        return decoration ? BorderRadius::from(decoration->borderRadius()) : BorderRadius();
    }

    // The surface that is seen at `point`, which is relative to `item`: the
    // topmost one that is opaque there. An application can have a video in a
    // surface of its own on top of the window's, and then that is the one the
    // corners are cut off.
    static const SurfaceItem *opaqueSurfaceAt(const Item *item, const QPointF &point)
    {
        const auto *surface = qobject_cast<const SurfaceItem *>(item);
        if (!surface || !surface->explicitVisible()) {
            return nullptr;
        }
        const bool opaque = surface->opaque().contains(point);
        // from the bottom to the top, those below the surface itself have a negative z
        const QList<Item *> children = surface->sortedChildItems();
        for (auto it = children.rbegin(); it != children.rend() && !(opaque && (*it)->z() < 0); ++it) {
            if (const SurfaceItem *found = opaqueSurfaceAt(*it, point - (*it)->position())) {
                return found;
            }
        }
        return opaque ? surface : nullptr;
    }

    // How much the content of a window hides of what is behind it, for what this
    // effect puts there.
    //
    // A window can be opaque in one corner and translucent in the next: the colour
    // scheme can have an alpha, and Darkly has an opacity of its own for the menu
    // bar, the side panel and so on. Nothing says which of them is in a corner, and a
    // window that is translucent anywhere does not declare the rest of it opaque
    // either. So the pixels themselves are looked at, which costs next to nothing
    // while they are in shared memory, as those of Qt Widgets applications are. What
    // the graphics card has drawn is not read back, as KWin would have to wait for
    // it: that content is taken to be as translucent as the colour scheme has it.
    //
    // All that this uses of KWin, GraphicsBufferView too, is the same in 6.8 and in
    // master, see RunningKWin.
    class ContentAlpha
    {
    public:
        // `fill` is what the decoration looks like next to the content
        ContentAlpha(EffectWindow *window, const SurfaceItem *surface, const QColor &fill)
            : m_surface(surface)
            , m_size(surface->size())
        {
            GraphicsBuffer *buffer = surface->buffer();
            if (!buffer || !surface->hasAlphaChannel()) {
                return;
            }
            if (buffer->shmAttributes()) {
                m_pixels.emplace(buffer);
                if (m_pixels->isNull()) {
                    m_pixels.reset();
                }
            }
            if (m_pixels) {
                m_source = surface->bufferSourceBox();
                m_transform = surface->bufferTransform();
                m_upright = m_transform.map(m_source.size());
            } else {
                const KDecoration3::Decoration *decoration = window->decoration();
                const int scheme = decoration ? decoration->window()->palette().color(QPalette::Window).alpha() : 255;
                m_otherwise = std::min(fill.alpha(), scheme);
            }
        }

        // The alpha of every pixel in `square`, row by row, or nothing if the content
        // is opaque there. The square is one of the content's corners, as big as its
        // radius, in physical pixels and relative to the content, which is `size` of
        // them big. Only the pixels along the curve are looked at, the others make no
        // difference to cornerImage() and count as opaque.
        //
        // An application that can be translucent, a terminal say, has an alpha channel and
        // declares nothing opaque, also while it paints all of its pixels opaque. Those
        // corners are opaque too, and are to be covered like any others, see CornerFill:
        // cutting them off has all of the content go through KWin's rounded corner shader,
        // and has SeamlessEdge copy the edges back from the screen, in every frame.
        QByteArray corner(const QRect &square, const QSize &size) const
        {
            // the point of the square that is the furthest in, as what an application
            // declares opaque can leave out its very corners
            const QPoint inside(square.x() == 0 ? square.width() : square.x(), square.y() == 0 ? square.height() : square.y());
            if (isOpaque(toSurface(inside, size))) {
                return QByteArray();
            }
            QByteArray alphas(square.width() * square.height(), char(m_otherwise));
            if (m_pixels) {
                int lowest = 255;
                const int radius = square.width();
                const qreal nearest = std::max(radius - 2, 0);
                const qreal farthest = radius + 1;
                char *alpha = alphas.data();
                for (int y = 0; y < square.height(); ++y) {
                    for (int x = 0; x < square.width(); ++x, ++alpha) {
                        const QPointF pixel = QPointF(square.topLeft()) + QPointF(x + 0.5, y + 0.5);
                        const QPointF fromCenter = pixel - QPointF(inside);
                        const qreal distance = QPointF::dotProduct(fromCenter, fromCenter);
                        if (distance >= nearest * nearest && distance <= farthest * farthest) {
                            const int found = at(toSurface(pixel, size));
                            lowest = std::min(lowest, found);
                            *alpha = char(found);
                        }
                    }
                }
                if (lowest == 255) {
                    return QByteArray();
                }
            }
            return alphas;
        }

        // Which of the content's sides are opaque in their middle: top, bottom, left, right
        std::array<bool, 4> opaqueSides() const
        {
            const auto opaque = [this](qreal x, qreal y) {
                return isOpaque(QPointF(x, y)) || at(QPointF(x, y)) == 255;
            };
            return {opaque(m_size.width() / 2, 0.5), opaque(m_size.width() / 2, m_size.height() - 0.5),
                    opaque(0.5, m_size.height() / 2), opaque(m_size.width() - 0.5, m_size.height() / 2)};
        }

        // Whether something can be seen through the content anywhere along its edges,
        // as far as a look at its corners and at the middle of its sides tells
        bool seeThroughAtEdges() const
        {
            for (const qreal x : {0.5, m_size.width() / 2, m_size.width() - 0.5}) {
                for (const qreal y : {0.5, m_size.height() / 2, m_size.height() - 0.5}) {
                    if (!isOpaque(QPointF(x, y)) && at(QPointF(x, y)) < 255) {
                        return true;
                    }
                }
            }
            return false;
        }

    private:
        // Known without a look at the pixels
        bool isOpaque(const QPointF &point) const
        {
            return (!m_pixels && m_otherwise == 255) || opaqueSurfaceAt(m_surface, point);
        }

        QPointF toSurface(const QPointF &pixel, const QSize &size) const
        {
            return QPointF(pixel.x() * m_size.width() / size.width(), pixel.y() * m_size.height() / size.height());
        }

        // From 0 to 255, at `point`, which is relative to the surface
        int at(const QPointF &point) const
        {
            if (!m_pixels) {
                return m_otherwise;
            }
            // as SurfaceItem::buildQuads() has it
            const QPointF pixel = m_source.topLeft()
            + m_transform.map(QPointF(point.x() * m_upright.width() / m_size.width(), point.y() * m_upright.height() / m_size.height()), m_upright);
            const QImage &image = *m_pixels->image();
            return qAlpha(image.pixel(std::clamp(int(pixel.x()), 0, image.width() - 1), std::clamp(int(pixel.y()), 0, image.height() - 1)));
        }

        const SurfaceItem *m_surface;
        const QSizeF m_size; // of the surface
        std::optional<GraphicsBufferView> m_pixels;
        RectF m_source; // what the surface shows of them, and how that is turned
        OutputTransform m_transform;
        QSizeF m_upright; // the size of it, once it is turned the way the surface is
        int m_otherwise = 255; // where there are no pixels to look at
    };

    // The colours of the screen that a window is painted on, described so that
    // KWin gets the antialiased edge of the window's rounded content right.
    //
    // KWin converts every colour for a screen that is not plain sRGB: with Night
    // Light on, with the brightness turned down in software, with a colour
    // profile, in HDR. For a dimmed window it does so on any screen. Black has
    // another luminance on the screen than in the content, and KWin's shader adds
    // the difference to colours that are already multiplied by their alpha, the
    // same amount whatever the alpha is. That is right for opaque pixels only: one
    // that the content covers by a quarter should get a quarter of it. The amount
    // is less than zero, so such a pixel comes out too dark, which is a dark rim
    // along the corners even where the content and the fill behind it have the
    // very same colour. A screenshot is painted in sRGB, where there is nothing to
    // convert, so it never shows it.
    //
    // What is written to the screen for a colour depends on how far its luminance
    // is from the screen's black and white, not on what those are. So the screen
    // is described just as well with all of its luminances moved by the same
    // amount, and moved by what KWin would add there is nothing left to add, which
    // is right for every alpha. Opaque pixels stay just as they were. Dimming comes
    // in between: KWin multiplies the luminances by `brightness` before they are
    // written, so there black is moved by that much less.
    static std::shared_ptr<ColorDescription> matchBlack(const std::shared_ptr<ColorDescription> &screen, EffectWindow *window, qreal brightness)
    {
        const SurfaceItem *content = window->windowItem()->surfaceItem();
        if (!content) {
            return screen;
        }
        const qreal radius = content->borderRadius().topLeft();
        if (const SurfaceItem *seen = opaqueSurfaceAt(content, QPointF(radius, radius))) {
            content = seen;
        }
        // the same for red, green and blue, as it goes from one black to another
        const double added = content->colorDescription()->toOther(*screen, content->renderingIntent())(0, 3);
        const TransferFunction transfer = screen->transferFunction();
        if (std::abs(added) < 0.0001 || !transfer.hasLinearMinLuminance()) {
            return screen;
        }
        const auto moved = [added](std::optional<double> luminance) {
            return luminance ? std::optional<double>(*luminance - added) : std::nullopt;
        };
        return std::make_shared<ColorDescription>(screen->containerColorimetry(),
                                                  TransferFunction(transfer.type, transfer.minLuminance - added * brightness, transfer.maxLuminance - added * brightness),
                                                  screen->referenceLuminance() - added, screen->minLuminance() - added,
                                                  moved(screen->maxAverageLuminance()), moved(screen->maxHdrLuminance()),
                                                  screen->masteringColorimetry(), screen->sdrColorimetry());
    }

    // -------------------------------------------------------------------------
    // Blur at the rounded corners
    //
    // A blur effect, KWin's own or a third party one, paints behind a window in
    // drawWindow(), ahead of this effect, and knows nothing about the corners cut
    // off the window's content. So the corners are corrected right after it,
    // without touching it: the background is saved in paintWindow(), before
    // anything of the window is painted, and the corners are repainted in
    // drawWindow(), between the blur and the window.
    //
    //  - not maximized, or maximized without a blurred title bar, which an opaque
    //    one always is: the saved background is put back, which takes the blur out
    //    of the cut corners
    //  - maximized with a blurred title bar: the cut corners are blurred, so that
    //    their title bar coloured fill matches the title bar. The top ones carry
    //    on the pixels the blur effect made right above them, and the bottom ones
    //    those in the window's bottom border right below them. That needs nothing of
    //    what is behind the window but what can be seen anyway, so the window is
    //    never taken as translucent for it, see prepare(). It used to blur a strip as
    //    wide as the window behind the bottom of its content, which had KWin paint
    //    all that lies behind a maximized window, in every
    //    frame. Corners that the effect blurs anyway are left alone: those
    //    that the application asks to have blurred, and those that it does not
    //    declare opaque anywhere, where the effect blurs what it is set to blur.
    //    A corner that the declared opaque region touches only in part, as
    //    mpv's does when it is a little off, is done here too.
    //
    // The borders of a maximized window with a blurred title bar are blurred here as well,
    // not by KWin's blur effect. They go all around the content, and what that effect
    // blurs of a window counts as a single rectangle, for KWin's repaints and for the blur
    // itself: with the borders in it that is all of the window. Then all of the screen was
    // painted and blurred whenever anything changed behind a maximized window, also in
    // one that is hidden entirely. So Darkly asks for blur behind the title bar only once
    // it is told that this effect does the borders, see tellDecoration(). Each of them is
    // blurred from what is behind that border alone, the way KWin's effect blurs a title bar
    // from what is behind that. Other blur effects are left to do the borders on their own.
    //
    // The decoration's own blur region gets the same treatment when the window
    // is not maximized. A decoration can only hand blur effects a region of
    // whole logical pixels, which cannot follow a curve, so it hands over a
    // plain rectangle, and tells this effect which rounded one that stands for:
    // the one that it paints the title bar in. The corners are cut to that here,
    // antialiased: the saved background is put back outside it, by as much of
    // each pixel as the title bar leaves uncovered, so the blur ends just where
    // the paint does.
    //
    // This is a part of the effect that is not in the window's scene, and it
    // cannot be: the blur is painted onto the screen behind the window, by
    // another effect, in its drawWindow(). A window screenshot, an overview
    // thumbnail or a cast of a single window never runs a blur effect, so there
    // is no blur in them to cut corners out of. A screenshot of a screen or of
    // an area is painted the way the screen is, effects included, and has it.
    // -------------------------------------------------------------------------

    static const QByteArray kCornerVertex = QByteArrayLiteral(R"glsl(
#version 140

uniform mat4 modelViewProjectionMatrix;

in vec2 position;
in vec2 texcoord;

out vec2 position0;
out vec2 texcoord0;

void main()
{
    position0 = position;
    texcoord0 = texcoord;
    gl_Position = modelViewProjectionMatrix * vec4(position, 0.0, 1.0);
}
    )glsl");

    // The two halves of the dual Kawase blur, with the sample pattern of KWin's
    static const QByteArray kBlurFragment = QByteArrayLiteral(R"glsl(
#version 140

uniform sampler2D sampler;
uniform vec2 reach;
uniform int upwards;

in vec2 texcoord0;

out vec4 fragColor;

void main()
{
    vec2 uv = texcoord0;
    vec2 o = reach;
    vec4 sum;
    if (upwards == 0) {
        sum = texture(sampler, uv) * 4.0;
        sum += texture(sampler, uv - o);
        sum += texture(sampler, uv + o);
        sum += texture(sampler, uv + vec2(o.x, -o.y));
        sum += texture(sampler, uv + vec2(-o.x, o.y));
        fragColor = sum / 8.0;
    } else {
        sum = texture(sampler, uv + vec2(-2.0 * o.x, 0.0));
        sum += texture(sampler, uv + vec2(2.0 * o.x, 0.0));
        sum += texture(sampler, uv + vec2(0.0, -2.0 * o.y));
        sum += texture(sampler, uv + vec2(0.0, 2.0 * o.y));
        sum += texture(sampler, uv + vec2(-o.x, -o.y)) * 2.0;
        sum += texture(sampler, uv + vec2(o.x, -o.y)) * 2.0;
        sum += texture(sampler, uv + vec2(-o.x, o.y)) * 2.0;
        sum += texture(sampler, uv + vec2(o.x, o.y)) * 2.0;
        fragColor = sum / 12.0;
    }
}
    )glsl");

    // Replaces what lies outside the rounded surface with the source texture.
    static const QByteArray kCornerFragment = QByteArrayLiteral(R"glsl(
#version 140

uniform sampler2D sampler;
uniform vec4 box;
uniform vec4 boxRadius;
uniform vec4 outline;
uniform vec4 outlineRadius;
uniform int insideOutline;
uniform int blurred;
uniform float amount;
uniform vec2 reach;
uniform mat4 colorMatrix;
uniform float noise;
uniform float noiseScale;
uniform vec4 tint; // alpha: how strong
uniform int autoTint;
uniform vec2 autoTintRange;
uniform float oklabSaturation;
uniform int painted; // box is something that the decoration paints, not a surface

in vec2 position0;
in vec2 texcoord0;

out vec4 fragColor;

// How much of the pixel a rounded rectangle covers, computed like KWin's own
// rounded corners. Radii: top left, top right, bottom left, bottom right.
float coverage(vec4 rect, vec4 radius)
{
    vec2 extents = rect.zw * 0.5;
    vec2 p = position0 - rect.xy - extents;
    float r = p.y < 0.0 ? (p.x < 0.0 ? radius.x : radius.y) : (p.x < 0.0 ? radius.z : radius.w);
    vec2 q = abs(p) - extents + r;
    float f = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - r;
    return 1.0 - clamp(0.5 + f / fwidth(f), 0.0, 1.0);
}

// The same for what the decoration paints. That is QPainter's work, which does not
// go by the distance to the edge, as KWin does, but by the area within it, and on a
// curve the two are up to an eighth of a pixel apart. In a single pixel the curve is
// as good as straight, so this is how much of a square lies on one side of a line.
float paintCoverage(vec4 rect, float r)
{
    vec2 extents = rect.zw * 0.5;
    vec2 q = abs(position0 - rect.xy - extents) - extents + r;
    vec2 outwards = min(q.x, q.y) > 0.0 ? normalize(q) : q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    float a = max(outwards.x, outwards.y);
    float b = max(min(outwards.x, outwards.y), 0.0001);
    float depth = clamp(0.5 * (a + b) + r - dot(q, outwards), 0.0, a + b);
    if (depth < b) {
        return depth * depth / (2.0 * a * b);
    } else if (depth <= a) {
        return (depth - 0.5 * b) / a;
    }
    float rest = a + b - depth;
    return 1.0 - rest * rest / (2.0 * a * b);
}

// The last upwards pass of the blur is done while painting.
vec4 upsample(vec2 uv, vec2 o)
{
    vec4 sum = texture(sampler, uv + vec2(-2.0 * o.x, 0.0));
    sum += texture(sampler, uv + vec2(2.0 * o.x, 0.0));
    sum += texture(sampler, uv + vec2(0.0, -2.0 * o.y));
    sum += texture(sampler, uv + vec2(0.0, 2.0 * o.y));
    sum += texture(sampler, uv + vec2(-o.x, -o.y)) * 2.0;
    sum += texture(sampler, uv + vec2(o.x, -o.y)) * 2.0;
    sum += texture(sampler, uv + vec2(-o.x, o.y)) * 2.0;
    sum += texture(sampler, uv + vec2(o.x, o.y)) * 2.0;
    return sum / 12.0;
}

// Glass's saturation in the Oklab colour space
vec3 saturateOklab(vec3 c, float saturation)
{
    c = clamp(c, 0.0, 1.0);
    c = mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c));
    float l = pow(max(dot(c, vec3(0.4122214708, 0.5363325363, 0.0514459929)), 0.0), 1.0 / 3.0);
    float m = pow(max(dot(c, vec3(0.2119034982, 0.6806995451, 0.1073969566)), 0.0), 1.0 / 3.0);
    float s = pow(max(dot(c, vec3(0.0883024619, 0.2817188376, 0.6299787005)), 0.0), 1.0 / 3.0);
    float L = dot(vec3(l, m, s), vec3(0.2104542553, 0.7936177850, -0.0040720468));
    float A = dot(vec3(l, m, s), vec3(1.9779984951, -2.4285922050, 0.4505937099)) * saturation;
    float B = dot(vec3(l, m, s), vec3(0.0259040371, 0.7827717662, -0.8086757660)) * saturation;
    l = L + 0.3963377774 * A + 0.2158037573 * B;
    m = L - 0.1055613458 * A - 0.0638541728 * B;
    s = L - 0.0894841775 * A - 1.2914855480 * B;
    vec3 lms = vec3(l * l * l, m * m * m, s * s * s);
    c = vec3(dot(lms, vec3(4.0767416621, -3.3077115913, 0.2309699292)),
             dot(lms, vec3(-1.2684380046, 2.6097574011, -0.3413193965)),
             dot(lms, vec3(-0.0041960863, -0.7034186147, 1.7076147010)));
    c = clamp(c, 0.0, 1.0);
    return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c));
}

void main()
{
    float covered = painted != 0 ? paintCoverage(box, boxRadius.x) : coverage(box, boxRadius);
    // A pixel the surface covers only in part needs all of what is put behind
    // it, as the surface and the fill already share the pixel between them.
    // Anything less lets the sharp background through along the curve, and the
    // fill is translucent like the title bar: that is a rim of another colour
    // and opacity than the title bar has. That holds for what is blurred here,
    // and for the rows of the title bar that are carried on, which are those
    // that come with an outline. Where the background is put back instead, the
    // pixel is shared with it as the surface covers it.
    // Where all of it is put behind, that is done a pixel further in than the
    // edge as computed here: the renderer places the surface on the pixel grid
    // on its own, and a pixel it covers less than all of that got nothing here
    // would be a rim of the sharp background along the curve.
    float coveredInside = coverage(vec4(box.xy + vec2(1.0), box.zw - vec2(2.0)), max(boxRadius - vec4(1.0), vec4(0.0)));
    float k = amount * ((blurred != 0 || insideOutline != 0) ? step(coveredInside, 0.999) : 1.0 - covered);
    if (insideOutline != 0) {
        k *= coverage(outline, outlineRadius);
    }

    vec4 color;
    if (blurred != 0) {
        color = upsample(texcoord0, reach);
        if (tint.a > 0.0) {
            float strength = tint.a;
            if (autoTint != 0 && strength >= 0.001) {
                const vec3 weights = vec3(0.299, 0.587, 0.114);
                float difference = clamp(abs(dot(color.rgb, weights) - dot(tint.rgb, weights)), 0.0, 1.0);
                strength *= mix(autoTintRange.x, autoTintRange.y, difference);
            }
            color.rgb = mix(color.rgb, tint.rgb, strength);
        }
        if (abs(oklabSaturation - 1.0) >= 0.001) {
            color.rgb = saturateOklab(color.rgb, oklabSaturation);
        }
        color = color * colorMatrix;
        float random = fract(sin(dot(floor(gl_FragCoord.xy / noiseScale), vec2(12.9898, 78.233))) * 43758.5453);
        color.rgb += floor(random * noise) / 255.0;
    } else {
        color = texture(sampler, texcoord0);
    }

    fragColor = vec4(color.rgb * k, k);
}
    )glsl");

    // How the blur effect in use is set up, as far as it can be told from outside.
    struct BlurSettings {
        QString effect;               // the blur effect that these were read for
        int iterations = 4;
        float offset = 8.0f;
        int noise = 5;
        bool glass = false;           // blurs the way Glass does
        float boost = 1.0f;           // Glass's saturation compensation
        bool titleBarDiffers = false; // title bars are blurred unlike contents
        QMatrix4x4 colorMatrix;

        // Glass only: what else it does to the colours of a blurred title bar
        float oklabSaturation = 1.0f;
        QColor tint = QColor(0, 0, 0, 0);
        bool titleBarTinted = true;
        bool paletteTint = false; // tinted in the window's own colour
        bool autoTint = false;
        QVector2D autoTintRange = QVector2D(0.0f, 1.0f);
        // Glass only: the window classes it leaves alone, or the only ones it blurs
        QStringList windowClasses;
        bool onlyThoseClasses = false;

        bool skips(EffectWindow *window) const
        {
            if (!glass) {
                return false;
            }
            // the window's name and its class, with a space between them
            const QString both = window->windowClass();
            const bool listed = std::any_of(windowClasses.begin(), windowClasses.end(), [&both](const QString &one) {
                return both.startsWith(one + QLatin1Char(' ')) || both.endsWith(QLatin1Char(' ') + one);
            });
            return listed != onlyThoseClasses;
        }

        // Whether the effect marks what it blurs behind a window with the
        // window's BackgroundEffectItems, as KWin's own does and Glass does
        bool usesItems() const
        {
            return glass || effect == QLatin1String("blur");
        }

        bool operator==(const BlurSettings &other) const = default;
    };

    // The effect that says it blurs. A third party one is preferred, as it is
    // what replaces KWin's. Empty if there is none.
    static QString blurEffectName()
    {
        QString name;
        const QStringList loaded = effects->loadedEffects();
        for (const QString &candidate : loaded) {
            Effect *effect = effects->findEffect(candidate);
            if (effect && RunningKWin::self().provides(effect, Effect::Blur) && (name.isEmpty() || candidate != QLatin1String("blur"))) {
                name = candidate;
            }
        }
        return name;
    }

    static BlurSettings readBlurSettings(const QString &name)
    {
        // Read from disk: KWin does not tell an effect that another one's settings changed.
        const KConfig config(effects->config()->name());
        const bool glass = name == QLatin1String("glass");
        QString groupName = glass ? QStringLiteral("Effect-blurplus") : QStringLiteral("Effect-") + name;
        if (!config.hasGroup(groupName)) {
            groupName.replace(QLatin1Char('_'), QLatin1Char('-')); // Better Blur DX
        }
        const KConfigGroup group = config.group(groupName);

        // KWin and its forks use percentages for these, some effects factors.
        const auto factor = [&group](const char *key, double fallback) {
            const double value = group.readEntry(key, fallback);
            return value > 4.0 ? value / 100.0 : value;
        };
        int strength = group.readEntry("BlurStrength", glass ? 6 : 15);
        int noise = group.readEntry("NoiseStrength", glass ? 0 : 5);
        bool titleBarDiffers = false;
        float spread = 1.0f;
        if (glass) { // title bars have settings of their own there
            const int contentStrength = std::exchange(strength, group.readEntry("DecorationBlurStrength", 6));
            const int contentNoise = std::exchange(noise, group.readEntry("DecorationNoiseStrength", 0));
            titleBarDiffers = contentStrength != strength || contentNoise != noise;
            spread = 0.5f + std::clamp(group.readEntry("BlurFinetune", 3), 0, 10) * 0.13f;
        }
        const double saturation = factor("Saturation", glass ? 1.0 : 150.0);
        const double contrast = factor("Contrast", 1.0);
        const double brightness = factor("Brightness", 1.0);

        // KWin's blur strengths 1 to 15, as {downsampling steps, sample offset}.
        static constexpr std::array<std::pair<int, float>, 15> strengths{{
            {1, 1.5f}, {1, 2.0f}, {2, 2.5f}, {2, 3.0f}, {3, 2.6f},
            {3, 3.2f}, {3, 3.8f}, {3, 4.4f}, {3, 5.0f}, {4, 3.8333333f},
            {4, 4.6666667f}, {4, 5.5f}, {4, 6.3333333f}, {4, 7.1666667f}, {4, 8.0f},
        }};
        const auto [iterations, offset] = strengths[std::clamp(strength, 1, 15) - 1];

        // The colour adjustment of KWin's blur. Glass can do the saturation in
        // its shader instead.
        const bool oklab = glass && group.readEntry("OklabSaturation", false);
        const double matrixSaturation = oklab ? 1.0 : saturation;
        const float r = (1.0 - matrixSaturation) * 0.2126;
        const float g = (1.0 - matrixSaturation) * 0.7152;
        const float b = (1.0 - matrixSaturation) * 0.0722;
        const QMatrix4x4 saturationMatrix(r + matrixSaturation, r, r, 0,
                                          g, g + matrixSaturation, g, 0,
                                          b, b, b + matrixSaturation, 0,
                                          0, 0, 0, 1);
        const float shift = (1.0 - contrast) / 2.0;
        const QMatrix4x4 contrastMatrix(contrast, 0, 0, 0,
                                        0, contrast, 0, 0,
                                        0, 0, contrast, 0,
                                        shift, shift, shift, 1);
        QMatrix4x4 brightnessMatrix;
        brightnessMatrix.scale(brightness, brightness, brightness);

        BlurSettings settings;
        settings.effect = name;
        settings.iterations = iterations;
        settings.offset = offset * spread;
        settings.noise = std::max(noise, 0);
        settings.glass = glass;
        settings.titleBarDiffers = titleBarDiffers;
        settings.colorMatrix = contrastMatrix * saturationMatrix * brightnessMatrix;
        if (glass) {
            if (group.readEntry("BlurSaturationCompensation", true)) {
                settings.boost = 1.18f + 0.13f * spread;
            }
            settings.oklabSaturation = oklab ? float(saturation) : 1.0f;
            settings.tint = QColor(group.readEntry("TintColor", QStringLiteral("#00000000")));
            settings.titleBarTinted = !group.readEntry("ExcludeDecorations", false);
            settings.paletteTint = group.readEntry("UseWindowPaletteTint", false);
            settings.autoTint = group.readEntry("AutoTintAlpha", false);
            const float low = std::clamp(group.readEntry("AutoTintAlphaMin", 0), 0, 100) / 100.0f;
            const float high = std::clamp(group.readEntry("AutoTintAlphaMax", 100), 0, 100) / 100.0f;
            settings.autoTintRange = QVector2D(std::min(low, high), std::max(low, high));
            settings.windowClasses = group.readEntry("WindowClasses", QString()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            settings.onlyThoseClasses = group.readEntry("BlurMatching", false);
        }
        return settings;
    }

    // What has to happen to the blur at one corner of the content.
    enum class Corner {
        Leave,    // nothing
        Cut,      // take the blur away: bring the background back as it was
        Continue, // top corner: carry the title bar's blur on below it
        Blur,     // bottom corner: carry the border's blur on above it
    };

    // Corners are numbered top left, top right, bottom left, bottom right: the
    // four of the content first, then the four of what the decoration blurs.
    constexpr int ContentCorners = 4;
    constexpr int AllCorners = 8;

    // The borders that are blurred here: left, right, bottom
    constexpr int Borders = 3;

    struct CornerPlan {
        std::array<Corner, AllCorners> corners{};
        RectF surface; // the rounded surface, relative to the window
        RectF blur;    // what the title bar is blurred from, relative to the window
        std::array<RectF, Borders> borders; // blurred here, relative to the window, empty if not
        RectF decorationBlur; // what the decoration has blurred, relative to the window
        qreal decorationBlurRadius = 0;
        bool decorationPaints = false; // that is what it paints, not all of the window
        QString note;         // why the title bar was taken as not blurred, for the log

        bool has(Corner corner) const
        {
            return std::find(corners.begin(), corners.end(), corner) != corners.end();
        }
        bool blursBorders() const
        {
            return std::any_of(borders.begin(), borders.end(), [](const RectF &border) {
                return !border.isEmpty();
            });
        }
        bool isEmpty() const
        {
            return !blursBorders() && std::all_of(corners.begin(), corners.end(), [](Corner corner) {
                return corner == Corner::Leave;
            });
        }
    };

    // What paintWindow() prepares for drawWindow(). Rectangles are in the
    // physical pixels of the whole screen layout, as the renderer places things.
    struct CornerPaint {
        EffectWindow *window = nullptr;
        GLFramebuffer *target = nullptr;
        RenderView *view = nullptr;
        CornerPlan plan;
        std::array<Rect, AllCorners> squares;
        std::array<Rect, Borders> borders;
        QVector4D box;
        QVector4D boxRadius;
        QVector4D decorationBlur; // rounded with decorationBlurRadius, for the last four corners
        QVector4D decorationBlurRadius;
        QVector4D outline;
        QVector4D outlineRadius;
        int titleBottom = 0; // where the title bar's blur ends
        QPointF scaling;     // the transformation it was all computed for
        QPointF translation;
    };

    class CornerBlur
    {
    public:
        // Before a frame: decides what each corner needs and has KWin repaint
        // enough for it when something changes behind the window.
        //
        // Returns whether the window has to be painted as translucent, which no
        // window does any more. All this effect does with the background is at
        // corners, which KWin knows to be see-through as the content is rounded
        // there, and the corners that match a blurred title bar only carry on what the
        // blur effect has made next to them. Taking a window as
        // translucent gives up occlusion culling: every window below it is painted,
        // and blurred, whether it can be seen or not, also whenever something
        // changes behind it, which made maximized windows with a blurred title bar
        // several times slower to paint.
        bool prepare(EffectWindow *window, const Look &look)
        {
            const CornerPlan plan = planFor(window, look);
            if (plan.isEmpty()) {
                forget(window);
                return false;
            }

            State &state = m_windows[window];
            state.plan = plan;
            if (state.corners != plan.corners) {
                state.views.clear(); // what was saved may be long out of date
                state.corners = plan.corners;
            }

            const bool blursBorders = plan.blursBorders();
            if (blursBorders || state.blursBorders) {
                // every time, as the window can have got another decoration. Nothing comes
                // of it when that knows already.
                tellDecoration(window, blursBorders);
            }
            if (state.blursBorders != blursBorders) {
                state.blursBorders = blursBorders;
                state.items = {}; // KWin goes through them in the order that they were made
            }
            std::array<RectF, RepaintItems> areas;
            const BorderRadius radius = window->windowItem()->surfaceItem()->borderRadius();
            const RectF contents = window->contentsRect();
            const bool top = plan.corners[0] == Corner::Continue || plan.corners[1] == Corner::Continue;
            const bool bottom = plan.corners[2] == Corner::Blur || plan.corners[3] == Corner::Blur;
            if (blursBorders) {
                // A border is blurred from all that is behind it, so all of it is painted again
                // when some of that changes. A corner is when what it carries on is, which is what
                // the logical pixel that it is made to reach into that is for. The corners come
                // after the borders for that, and nothing here is any bigger than it has to be: the
                // contents of a hidden window change all the time right next to these.
                std::copy(plan.borders.begin(), plan.borders.end(), areas.begin());
                const std::array<qreal, 4> size{radius.topLeft(), radius.topRight(), radius.bottomLeft(), radius.bottomRight()};
                for (int i = 0; i < ContentCorners; ++i) {
                    if (plan.corners[i] != Corner::Continue && plan.corners[i] != Corner::Blur) {
                        continue;
                    }
                    const qreal x = i % 2 == 0 ? plan.surface.left() : plan.surface.right() - size[i];
                    const qreal from = i < 2 ? contents.top() - 1 : plan.surface.bottom() - size[i];
                    const qreal to = i < 2 ? plan.surface.top() + size[i] : std::min<qreal>(contents.bottom() + 1, window->height());
                    areas[Borders + i] = RectF(x, from, size[i], to - from);
                }
            } else {
                if (top) {
                    areas[0] = RectF(0, 0, window->width(), contents.top() + std::max(radius.topLeft(), radius.topRight()));
                }
                // the same for the bottom corners and the border below them, which they carry on
                if (bottom) {
                    const qreal from = plan.surface.bottom() - std::max(radius.bottomLeft(), radius.bottomRight());
                    areas[1] = RectF(0, from, window->width(), window->height() - from);
                }
            }
            for (int i = 0; i < RepaintItems; ++i) {
                setRepaintArea(state.items[i], window, areas[i]);
            }
            return false;
        }

        // The same for a window that is closing, which keeps what it had
        bool prepareClosing(EffectWindow *) const
        {
            return false;
        }

        // Called before anything paints the window: saves the background. There is no
        // look for a window that is closing: the decoration and the content may not tell
        // what they did, and what the window was cut like is what the animation shows.
        CornerPaint begin(RenderView *view, const RenderTarget &renderTarget, const RenderViewport &viewport,
                          EffectWindow *window, const std::optional<Look> &look, int mask, const Region &deviceRegion, const WindowPaintData &data)
        {
            m_view = view;
            CornerPaint paint;
            if (data.rotationAngle() != 0) {
                return paint;
            }
            CornerPlan plan;
            if (look) {
                plan = planFor(window, *look);
            } else if (const auto it = m_windows.find(window); it != m_windows.end()) {
                plan = it->second.plan;
            }
            if (plan.isEmpty() || !window->windowItem()->surfaceItem()) {
                return paint; // no blur effect blurs this window, or none reaches its corners
            }
            // KWin's own blur paints nothing behind a window that is moved, scaled or
            // otherwise transformed: in every frame of a desktop switch, of a minimize, of
            // an open or close animation. Then there is no blur to cut out of the corners
            // either, and saving the background and putting it back would only cost a copy
            // and a draw for every corner of every window in every frame of it. Another blur
            // effect may blur during animations, so for those the corners are still cut.
            if (blurSettings().effect == QLatin1String("blur") && kwinBlurSkips(window, mask, data)) {
                return paint;
            }
            // Why a corner of the decoration's blur is not cut, for the log
            std::array<const char *, AllCorners> why{};
            const auto planned = plan.corners;
            for (int i = ContentCorners; i < AllCorners; ++i) {
                if (planned[i] != Corner::Cut) {
                    why[i] = plan.decorationBlur.isEmpty() ? "no blur region" : "meets the content, or no blur reaches it";
                }
            }
            if (blurSkipped(window, mask, data)) {
                // the title bar is not blurred now either
                for (Corner &corner : plan.corners) {
                    if (corner != Corner::Cut) {
                        corner = Corner::Leave;
                    }
                }
                plan.borders = {};
            }
            if (plan.isEmpty()) {
                return paint;
            }

            WindowItem *windowItem = window->windowItem();
            SurfaceItem *surface = windowItem->surfaceItem();
            const qreal scale = viewport.scale();
            const QPointF scaling(data.xScale(), data.yScale());
            const QPointF translation(data.xTranslation(), data.yTranslation());
            const QPointF origin = snapped(windowItem->position(), scale);

            // A rectangle in physical pixels relative to the window, placed on screen
            const auto place = [&](const RectF &rect) {
                return RectF(origin.x() + translation.x() * scale + rect.x() * scaling.x(),
                             origin.y() + translation.y() * scale + rect.y() * scaling.y(),
                             rect.width() * scaling.x(), rect.height() * scaling.y());
            };
            QPointF offset;
            for (Item *item = surface; item && item != windowItem; item = item->parentItem()) {
                offset += snapped(item->position(), scale);
            }
            const RectF box = place(RectF(offset, snappedSize(surface->size(), scale)));
            const RectF outline = place(RectF(QPointF(), snappedSize(window->frameGeometry().size(), scale)));
            const qreal radiusScale = std::min(scaling.x(), scaling.y());
            const BorderRadius boxRadius = surface->borderRadius().scaled(scale).rounded().scaled(radiusScale);
            const BorderRadius outlineRadius = decorationBorderRadius(window).scaled(scale).rounded().scaled(radiusScale);

            // The squares at the four corners of a rounded rectangle
            const auto cornerSquares = [&paint](int first, const RectF &rect, const std::array<qreal, 4> &radius) {
                for (int i = 0; i < 4; ++i) {
                    const qreal x = i % 2 == 0 ? rect.left() : rect.right() - radius[i];
                    const qreal y = i < 2 ? rect.top() : rect.bottom() - radius[i];
                    paint.squares[first + i] = RectF(x, y, radius[i], radius[i]).roundedOut();
                }
            };
            const std::array<qreal, 4> radius{boxRadius.topLeft(), boxRadius.topRight(), boxRadius.bottomLeft(), boxRadius.bottomRight()};
            cornerSquares(0, box, radius);
            paint.box = QVector4D(box.x(), box.y(), box.width(), box.height());
            paint.boxRadius = QVector4D(radius[0], radius[1], radius[2], radius[3]);

            if (!plan.decorationBlur.isEmpty()) {
                // Just where the decoration paints it, which need not be on whole pixels.
                // All of a window is on them, and so is the radius that KWin rounds it with.
                RectF unplaced = plan.decorationBlur.scaled(scale);
                qreal unscaledRadius = plan.decorationBlurRadius * scale;
                if (!plan.decorationPaints) {
                    unplaced = RectF(unplaced.rounded());
                    unscaledRadius = std::round(unscaledRadius);
                }
                const RectF blurred = place(unplaced);
                const qreal r = std::min({unscaledRadius * radiusScale, blurred.width() / 2, blurred.height() / 2});
                cornerSquares(ContentCorners, blurred, {r, r, r, r});
                paint.decorationBlur = QVector4D(blurred.x(), blurred.y(), blurred.width(), blurred.height());
                paint.decorationBlurRadius = QVector4D(r, r, r, r);
            }
            paint.outline = QVector4D(outline.x(), outline.y(), outline.width(), outline.height());
            paint.outlineRadius = QVector4D(outlineRadius.topLeft(), outlineRadius.topRight(), outlineRadius.bottomLeft(), outlineRadius.bottomRight());
            // Blur effects scale the title bar's rectangle as a whole, which at
            // fractional scales can round differently than the surface does.
            const qreal blurEnd = (window->y() + translation.y() + window->contentsRect().top() * scaling.y()) * scale;
            paint.titleBottom = int(std::min(std::round(blurEnd), std::floor(box.top())));
            paint.scaling = scaling;
            paint.translation = translation;
            paint.window = window;
            paint.view = view;
            paint.target = GLFramebuffer::currentFramebuffer();

            State &state = m_windows[window];
            ViewCopies &copies = state.views[view];
            copies.context.enter();

            for (int i = 0; i < AllCorners; ++i) {
                if (plan.corners[i] == Corner::Cut) {
                    if (paint.squares[i].isEmpty()) {
                        why[i] = "no square";
                    } else if (!touches(deviceRegion, toDevice(viewport, paint.squares[i]))) {
                        why[i] = "not repainted now";
                    } else if (!snapshot(copies.background[i], paint.squares[i], renderTarget, viewport)) {
                        why[i] = "background not saved";
                    }
                    if (why[i]) {
                        plan.corners[i] = Corner::Leave;
                    }
                }
            }

            for (int i = 0; i < Borders; ++i) {
                if (plan.borders[i].isEmpty()) {
                    continue;
                }
                paint.borders[i] = place(RectF(plan.borders[i].scaled(scale).rounded())).rounded();
                if (touches(deviceRegion, toDevice(viewport, paint.borders[i]))) {
                    updateBorder(copies.borders[i], paint.borders[i], renderTarget, viewport, deviceRegion);
                }
            }

            // ROUNDEDCONTENT_DEBUG=1 says, when it changes, which corners of the
            // decoration's blur are cut and why the others are not
            static const bool debug = qEnvironmentVariableIsSet("ROUNDEDCONTENT_DEBUG");
            if (debug && !plan.decorationBlur.isEmpty()) {
                static const char *const names[4] = {"top left", "top right", "bottom left", "bottom right"};
                QString report;
                for (int i = 0; i < 4; ++i) {
                    const char *reason = why[ContentCorners + i];
                    const QString verdict = plan.corners[ContentCorners + i] == Corner::Cut
                    ? QStringLiteral("cut")
                    : QStringLiteral("NOT cut (%1)").arg(QString::fromLatin1(reason ? reason : "?"));
                    report += QStringLiteral(" %1: %2;").arg(QString::fromLatin1(names[i]), verdict);
                }
                report += QStringLiteral(" [%1 %2,%3 %4x%5, radius %6, content top %7, scale %8, region %9]")
                .arg(plan.decorationPaints ? QStringLiteral("title bar") : QStringLiteral("window"))
                .arg(plan.decorationBlur.x()).arg(plan.decorationBlur.y())
                .arg(plan.decorationBlur.width()).arg(plan.decorationBlur.height())
                .arg(plan.decorationBlurRadius)
                .arg(window->contentsRect().top()).arg(scale)
                .arg(deviceRegion == Region::infinite() ? QStringLiteral("all") : QStringLiteral("part"));
                if (state.report != report) {
                    state.report = report;
                    qWarning().noquote() << "roundedcontent:" << window->caption() << report;
                }
            }

            // The same for the corners of the content of a maximized window: what
            // was decided for each, and what it was decided from
            if (debug && look && look->maximized && !plan.surface.isEmpty()) {
                const auto verdict = [](Corner corner) {
                    switch (corner) {
                        case Corner::Leave:
                            return "left as the blur effect has it";
                        case Corner::Cut:
                            return "cut";
                        case Corner::Continue:
                            return "continued from the title bar";
                        case Corner::Blur:
                            return "blurred here";
                    }
                    return "?";
                };
                static const char *const names[4] = {"top left", "top right", "bottom left", "bottom right"};
                QString report;
                for (int i = 0; i < 4; ++i) {
                    report += QStringLiteral(" %1: %2;").arg(QString::fromLatin1(names[i]), QString::fromLatin1(verdict(planned[i])));
                }
                const SurfaceInterface *wayland = window->surface();
                const RectF opaque = wayland ? wayland->opaque().boundingRect() : RectF();
                const RectF asked = wayland ? wayland->blurRegion().boundingRect() : RectF();
                report += QStringLiteral(" [surface %1x%2, opaque %3,%4 %5x%6, asked to blur %7,%8 %9x%10, effect blurs from %11,%12 %13x%14]")
                .arg(plan.surface.width()).arg(plan.surface.height())
                .arg(opaque.x()).arg(opaque.y()).arg(opaque.width()).arg(opaque.height())
                .arg(asked.x()).arg(asked.y()).arg(asked.width()).arg(asked.height())
                .arg(plan.blur.x()).arg(plan.blur.y()).arg(plan.blur.width()).arg(plan.blur.height());
                const RectF contents = window->contentsRect();
                report += QStringLiteral(" [frame %1x%2, contents %3,%4 %5x%6, surface at %7,%8, radius %9, blur effect \"%10\"]")
                .arg(window->width()).arg(window->height())
                .arg(contents.x()).arg(contents.y()).arg(contents.width()).arg(contents.height())
                .arg(plan.surface.x()).arg(plan.surface.y())
                .arg(surface->borderRadius().topLeft())
                .arg(blurSettings().effect);
                if (const KDecoration3::Decoration *decoration = window->decoration()) {
                    const QRectF decorationRect = decoration->rect();
                    const QRect decorationAsks = decoration->blurRegion().boundingRect();
                    report += QStringLiteral(" [decoration %1x%2, asks to blur %3,%4 %5x%6]")
                    .arg(decorationRect.width()).arg(decorationRect.height())
                    .arg(decorationAsks.x()).arg(decorationAsks.y()).arg(decorationAsks.width()).arg(decorationAsks.height());
                }
                if (!plan.note.isEmpty()) {
                    report += QStringLiteral(" title bar taken as not blurred: ") + plan.note;
                }
                if (state.maximizedReport != report) {
                    state.maximizedReport = report;
                    qWarning().noquote() << "roundedcontent:" << window->caption() << "maximized:" << report;
                }
            }

            paint.plan = plan;
            return paint;
        }

        // Called once the blur effects have painted, before the window is drawn.
        void finish(const CornerPaint &paint, const RenderTarget &renderTarget, const RenderViewport &viewport,
                    const Region &deviceRegion, const WindowPaintData &data)
        {
            m_view = paint.view;
            const auto state = m_windows.find(paint.window);
            if (state == m_windows.end() || !cornerShader()) {
                return;
            }
            if (paint.scaling != QPointF(data.xScale(), data.yScale()) || paint.translation != QPointF(data.xTranslation(), data.yTranslation())) {
                return; // moved after the background was saved
            }
            ViewCopies &copies = state->second.views[paint.view];
            copies.context.enter();
            // Before the corners, as the ones at the bottom carry on what is in the border
            for (int i = 0; i < Borders; ++i) {
                if (!paint.borders[i].isEmpty()) {
                    paintBorder(paint, copies.borders[i], paint.borders[i], renderTarget, viewport, deviceRegion, data);
                }
            }
            // bound once for all the corners, and not again and again for each of them
            ShaderBinder binder(cornerShader()->shader.get());

            for (int i = 0; i < AllCorners; ++i) {
                const Rect &square = paint.squares[i];
                if (square.isEmpty()) {
                    continue;
                }
                switch (paint.plan.corners[i]) {
                    case Corner::Leave:
                        break;

                    case Corner::Cut: {
                        // Of the decoration's blur that is what lies outside of the title
                        // bar's corner, of the content's what lies outside of its own
                        const Copy &copy = copies.background[i];
                        const bool content = i < ContentCorners;
                        replace(paint, content ? paint.box : paint.decorationBlur, content ? paint.boxRadius : paint.decorationBlurRadius,
                                !content && paint.plan.decorationPaints, square, viewport, deviceRegion, copy.texture.get(), nullptr, 1.0,
                                [&copy](const QPointF &p) {
                                    return copy.coordinate(p);
                                });
                        break;
                    }

                    case Corner::Continue: {
                        // The rows right above the content, mirrored downwards
                        const int line = paint.titleBottom;
                        const int rows = square.height() + std::max(square.y() - line, 0);
                        Copy &copy = copies.titleBar[i];
                        update(copy, Rect(square.x(), line - rows, square.width(), rows), renderTarget, viewport, deviceRegion);
                        if (!copy.valid()) {
                            break;
                        }
                        replace(paint, paint.box, paint.boxRadius, false, square, viewport, deviceRegion, copy.texture.get(), &paint.outline, 1.0,
                                [&copy, line](const QPointF &p) {
                                    return copy.coordinate(QPointF(p.x(), 2 * line - p.y()));
                                });
                        break;
                    }

                    case Corner::Blur: {
                        // The rows right below the content, mirrored upwards: the window's
                        // border, which is blurred like the title bar. The fill around the
                        // curve then comes out just like the border that it lies against.
                        // Nothing but the border is taken, and with no border below the
                        // content there is nothing to carry on.
                        const int line = int(std::round(paint.box.y() + paint.box.w()));
                        const Rect screen = viewport.scaledRenderRect();
                        const int below = std::min(int(std::floor(paint.outline.y() + paint.outline.w())), screen.y() + screen.height() - 1) - line;
                        const int rows = std::min(square.height(), below);
                        if (rows < 1) {
                            break;
                        }
                        Copy &copy = copies.bottom[i - 2];
                        update(copy, Rect(square.x(), line, square.width(), rows), renderTarget, viewport, deviceRegion);
                        if (!copy.valid()) {
                            break;
                        }
                        const qreal last = line + rows - 0.5;
                        replace(paint, paint.box, paint.boxRadius, false, square, viewport, deviceRegion, copy.texture.get(), &paint.outline, 1.0,
                                [&copy, line, last](const QPointF &p) {
                                    return copy.coordinate(QPointF(p.x(), std::min(2.0 * line - p.y(), last)));
                                });
                        break;
                    }
                }
            }
        }

        void forget(EffectWindow *window)
        {
            const auto it = m_windows.find(window);
            if (it == m_windows.end()) {
                return;
            }
            if (it->second.blursBorders && !window->isDeleted()) {
                tellDecoration(window, false);
            }
            m_windows.erase(it);
        }

        void forgetView(RenderView *view)
        {
            for (auto &[window, state] : m_windows) {
                state.views.erase(view);
            }
            m_tools.forgetView(view);
            if (m_view == view) {
                m_view = nullptr;
            }
        }

        void reloadSettings()
        {
            m_settingsAge.invalidate();
            m_settingsRead = false;
        }

        // Whether a blur effect blurs this window at all. With none loaded, or one
        // that leaves the window's class alone, nothing that has to do with blur
        // is of any use: no corner is cut and no blur region is looked at.
        bool blurActive(EffectWindow *window) const
        {
            if (!m_enabled) {
                return false;
            }
            const BlurSettings &settings = blurSettings();
            return !settings.effect.isEmpty() && !settings.skips(window);
        }

        // For finding out what costs what, see RoundedContentEffect::readParts()
        void setEnabled(bool enabled)
        {
            m_enabled = enabled;
        }

    private:
        friend class SeamlessEdge; // which places things in pixels the same way

        // A piece of the screen saved in a texture
        struct Copy {
            std::unique_ptr<GLTexture> texture;
            std::unique_ptr<GLFramebuffer> framebuffer;
            Rect area; // what it shows

            // Returns whether it had to be made anew. One that is big enough is kept: the
            // size of a corner is another one in nearly every frame while the window is
            // scaled, as it is when it is maximized or restored, and while it is moved on a
            // screen with a fractional scale. What is copied lies at the top left of it.
            bool allocate(GLenum format, const QSize &size, GLenum filter)
            {
                if (texture && texture->internalFormat() == format && texture->width() >= size.width() && texture->height() >= size.height()) {
                    return false;
                }
                // With some room to grow, so that this does not happen for every pixel more,
                // and never smaller than it was, for those that take turns with one of them
                QSize room((size.width() + 31) & ~31, (size.height() + 31) & ~31);
                if (texture && texture->internalFormat() == format) {
                    room = room.expandedTo(texture->size());
                }
                framebuffer.reset();
                texture = GLTexture::allocate(format, room);
                if (texture) {
                    texture->setFilter(filter);
                    texture->setWrapMode(GL_CLAMP_TO_EDGE);
                    framebuffer = std::make_unique<GLFramebuffer>(texture.get());
                }
                return true;
            }

            // The same without any room to grow, for what is blurred: that repeats the pixels at
            // the edges of the texture
            bool allocateExactly(GLenum format, const QSize &size, GLenum filter)
            {
                if (texture && texture->internalFormat() == format && texture->size() == size) {
                    return false;
                }
                framebuffer.reset();
                texture = GLTexture::allocate(format, size);
                if (texture) {
                    texture->setFilter(filter);
                    texture->setWrapMode(GL_CLAMP_TO_EDGE);
                    framebuffer = std::make_unique<GLFramebuffer>(texture.get());
                }
                return true;
            }

            bool valid() const
            {
                return framebuffer && framebuffer->valid();
            }

            // Where `point`, a pixel of the screen layout, lies in the texture
            QVector2D coordinate(const QPointF &point) const
            {
                return QVector2D((point.x() - area.x()) / texture->width(), 1.0 - (point.y() - area.y()) / texture->height());
            }
        };

        // A border that is blurred here
        struct BorderBlur {
            // What is behind it. Its area is in the coordinates of the framebuffer, turned
            // the way that is: a blur looks the same whichever way up it is made.
            Copy background;
            std::vector<Copy> levels; // its blur, of which the first is the one to paint
            BlurSettings blurredWith;
            bool outdated = true;
        };

        // Every screen has its own copies
        struct ViewCopies {
            ~ViewCopies()
            {
                context.makeCurrent();
            }

            InContext context;
            std::array<Copy, AllCorners> background; // under each corner, before any blur
            std::array<Copy, 2> titleBar;   // above the top corners, after the blur effect
            std::array<Copy, 2> bottom;     // below the bottom corners, after the blur effect
            std::array<BorderBlur, Borders> borders;
        };

        // The shader that replaces what is around a corner, with the places of its
        // uniforms. GLShader::setUniform() looks a name up anew on every call, which
        // was some twenty lookups for every corner of every window in every frame.
        struct CornerShader {
            std::unique_ptr<GLShader> shader;
            int box = -1;
            int boxRadius = -1;
            int painted = -1;
            int insideOutline = -1;
            int outline = -1;
            int outlineRadius = -1;
            int amount = -1;
            int blurred = -1;
            int reach = -1;
            int colorMatrix = -1;
            int noise = -1;
            int noiseScale = -1;
            int tint = -1;
            int autoTint = -1;
            int autoTintRange = -1;
            int oklabSaturation = -1;
        };

        // And every graphics card that paints has its own of these
        struct Tools {
            CornerShader cornerShader;
            std::unique_ptr<GLShader> blurShader;
            Copy scratch;
        };

        static constexpr int RepaintItems = Borders + ContentCorners;

        struct State {
            // Only for KWin's repaint logic, as blur effects use them
            std::array<std::unique_ptr<BackgroundEffectItem>, RepaintItems> items;
            bool blursBorders = false; // what the decoration was told
            std::array<Corner, AllCorners> corners{};
            std::map<RenderView *, ViewCopies> views;
            CornerPlan plan; // the last one made while the window was there
            QString report;  // what was last said about the window's corners, see begin()
            QString maximizedReport; // the same for the content of a maximized window
        };

        static void setRepaintArea(std::unique_ptr<BackgroundEffectItem> &item, EffectWindow *window, const RectF &area)
        {
            if (area.isEmpty()) {
                item.reset();
                return;
            }
            if (!item) {
                item = RunningKWin::self().createBackgroundEffectItem(window->windowItem());
                item->setPixelsToExpandRepaintsBelowOpaqueRegions(1);
            }
            RunningKWin::self().setArea(item.get(), area);
        }

        // Has Darkly's decoration ask for blur behind the borders of a maximized window, or not
        // when that is done here. One that does not know of this goes on asking for it.
        static void tellDecoration(EffectWindow *window, bool blursBorders)
        {
            if (KDecoration3::Decoration *decoration = window->decoration()) {
                decoration->setProperty("darklyBordersBlurred", blursBorders);
            }
        }

        bool isOwnItem(EffectWindow *window, const Item *item) const
        {
            const auto state = m_windows.find(window);
            return state != m_windows.end() && std::any_of(state->second.items.begin(), state->second.items.end(), [item](const auto &own) {
                return own.get() == item;
            });
        }

        // Every blur item that the window has, for the log
        QString describeBlurItems(EffectWindow *window) const
        {
            QStringList items;
            const QList<Item *> children = window->windowItem()->childItems();
            for (Item *child : children) {
                if (!qobject_cast<BackgroundEffectItem *>(child)) {
                    continue;
                }
                const bool ours = isOwnItem(window, child);
                items << QStringLiteral("%1%2,%3 %4x%5")
                .arg(ours ? QStringLiteral("(this effect's) ") : QString())
                .arg(child->position().x()).arg(child->position().y())
                .arg(child->size().width()).arg(child->size().height());
            }
            return items.isEmpty() ? QStringLiteral("no blur item at all") : items.join(QStringLiteral("; "));
        }

        // The rectangle that a blur effect has marked as something it paints
        // behind and that holds all of `area`, both relative to the window. It is
        // what the effect computes its blur from. Empty if there is none.
        RectF blurRect(EffectWindow *window, const RectF &area) const
        {
            const QList<Item *> children = window->windowItem()->childItems();
            for (Item *child : children) {
                if (!qobject_cast<BackgroundEffectItem *>(child)) {
                    continue;
                }
                if (isOwnItem(window, child)) {
                    continue;
                }
                const RectF marked(child->position(), child->size());
                if (marked.left() <= area.left() + 0.5 && marked.top() <= area.top() + 0.5
                    && marked.right() >= area.right() - 0.5 && marked.bottom() >= area.bottom() - 0.5) {
                    return marked;
                    }
            }
            return RectF();
        }

        // Whether the blur effect already blurs a corner of the content by itself,
        // the same way as the title bar
        bool contentBlurred(EffectWindow *window, const RectF &square) const
        {
            if (blurSettings().titleBarDiffers) {
                return false;
            }
            const RectF content = window->contentsRect();
            // the square without its outermost pixels, relative to the surface
            RectF inner = RectF(square.x() - content.x(), square.y() - content.y(), square.width(), square.height()).adjusted(0.5, 0.5, -0.5, -0.5);
            if (inner.isEmpty()) {
                // a corner of a pixel or less has no outermost pixels to leave out
                inner = RectF(square.x() - content.x(), square.y() - content.y(), square.width(), square.height());
            }
            SurfaceInterface *surface = window->surface();
            if (surface && !surface->blurRegion().isEmpty()) {
                // the application says what it wants blurred
                return surface->blurRegion().contains(inner);
            }
            // It says nothing: whatever gets blurred is the blur effect's choice.
            // Some leave out what the window declares opaque, so the corner is
            // only taken as blurred when that does not touch it at all. How much
            // the effect leaves of the corner is not known otherwise: what an
            // application declares opaque is seldom exact. mpv sets it from its
            // own idea of its size, rounded, and does not always set it again
            // when the window is resized, which leaves an effect that leaves it
            // out with a sliver along the edges of the window. The bounding
            // rectangle of that reaches the corners, and the corners themselves
            // are not blurred in it. Doing a corner over that was blurred after
            // all does no harm.
            return !blurRect(window, square).isEmpty() && !(surface && surface->opaque().intersects(inner));
        }

        // Whether a blur effect can have painted anything behind `area`, which is
        // relative to the window. Where it cannot there is nothing to cut out of
        // the background again: saving it and putting it back would only cost time.
        //
        // That is so with no blur effect loaded at all, and when the effect marks
        // what it blurs with the window's BackgroundEffectItems, as KWin's blur and
        // Glass do, and none of them reaches `area`. Any other effect is taken to
        // blur anywhere until one of its items has been seen on some window, which
        // shows that it marks them too. ROUNDEDCONTENT_ALWAYS_CUT=1 takes all of
        // them to blur anywhere.
        bool blurMayReach(EffectWindow *window, const RectF &area) const
        {
            static const bool always = qEnvironmentVariableIsSet("ROUNDEDCONTENT_ALWAYS_CUT");
            if (always) {
                return true;
            }
            const BlurSettings &settings = blurSettings();
            if (settings.effect.isEmpty()) {
                return false;
            }
            const RectF wide = area.adjusted(-1, -1, 1, 1);
            const QList<Item *> children = window->windowItem()->childItems();
            bool marked = false;
            for (Item *child : children) {
                if (!qobject_cast<BackgroundEffectItem *>(child)) {
                    continue;
                }
                if (isOwnItem(window, child)) {
                    continue;
                }
                marked = true;
                if (RectF(child->position(), child->size()).intersects(wide)) {
                    m_itemsSeen = true;
                    return true;
                }
            }
            if (marked) {
                m_itemsSeen = true;
            }
            return !settings.usesItems() && !m_itemsSeen;
        }

        CornerPlan planFor(EffectWindow *window, const Look &look) const
        {
            CornerPlan plan;
            WindowItem *windowItem = window->windowItem();
            SurfaceItem *surface = windowItem ? windowItem->surfaceItem() : nullptr;
            if (!surface || !blurActive(window)) {
                return plan;
            }
            planDecorationBlur(window, look, plan);
            if (surface->borderRadius().isNull() && !look.maximized) {
                return plan; // the content is not rounded, nothing to follow
            }
            QPointF position;
            for (Item *item = surface; item && item != windowItem; item = item->parentItem()) {
                position += item->position();
            }
            plan.surface = RectF(position, surface->size());
            const BorderRadius corners = surface->borderRadius();
            const std::array<qreal, 4> radius{corners.topLeft(), corners.topRight(), corners.bottomLeft(), corners.bottomRight()};
            const auto square = [&](int i, qreal y) {
                return RectF(i % 2 == 0 ? plan.surface.left() : plan.surface.right() - radius[i], y, radius[i], radius[i]);
            };

            static const bool debug = qEnvironmentVariableIsSet("ROUNDEDCONTENT_DEBUG");
            const qreal titleHeight = window->contentsRect().top();
            // An effect can be set to blur all of a window, whatever its decoration
            // asks for. Behind an opaque title bar that is not to be seen, so the
            // corners are not made to match it.
            const bool asked = decorationAsksForBlur(window);
            bool titleBlurred = look.maximized && titleHeight > 0 && asked;
            if (debug && !titleBlurred) {
                if (!look.maximized) {
                    plan.note = QStringLiteral("not maximized");
                } else if (titleHeight <= 0) {
                    plan.note = QStringLiteral("no title bar: the contents start at %1").arg(titleHeight);
                } else {
                    plan.note = QStringLiteral("the decoration is opaque and asks for no blur");
                }
            }
            for (int i = 0; i < 2 && titleBlurred; ++i) {
                const qreal height = std::min(std::max<qreal>(radius[i], 1), titleHeight);
                RectF above = square(i, titleHeight - height);
                above.setHeight(height);
                plan.blur = blurRect(window, above);
                titleBlurred = !plan.blur.isEmpty();
                if (debug && !titleBlurred) {
                    plan.note = QStringLiteral("no blur item of %1 holds the rows above the %2 corner, %3,%4 %5x%6; the window has: %7")
                    .arg(blurSettings().effect, i == 0 ? QStringLiteral("top left") : QStringLiteral("top right"))
                    .arg(above.x()).arg(above.y()).arg(above.width()).arg(above.height())
                    .arg(describeBlurItems(window));
                }
            }

            // KWin's own only: it is known what that makes of the settings, and that it takes
            // all that it blurs of a window as one rectangle
            if (titleBlurred && blurSettings().effect == QLatin1String("blur")) {
                const RectF contents = window->contentsRect();
                plan.borders = {RectF(0, contents.top(), contents.left(), contents.height()),
                                RectF(contents.right(), contents.top(), window->width() - contents.right(), contents.height()),
                                RectF(0, contents.bottom(), window->width(), window->height() - contents.bottom())};
            }

            for (int i = 0; i < 4; ++i) {
                if (radius[i] <= 0) {
                    continue;
                }
                if (!titleBlurred) {
                    if (blurMayReach(window, square(i, i < 2 ? plan.surface.top() : plan.surface.bottom() - radius[i]))) {
                        plan.corners[i] = Corner::Cut;
                    }
                } else if (!contentBlurred(window, square(i, i < 2 ? plan.surface.top() : plan.surface.bottom() - radius[i]))) {
                    plan.corners[i] = i < 2 ? Corner::Continue : Corner::Blur;
                }
            }
            return plan;
        }

        // Has the corners of what is blurred behind the decoration cut, unless the
        // window looks maximized: that is when Darkly squares its corners.
        //
        // What Darkly asks to have blurred is its title bar, and it says what shape that
        // has. An opaque one asks for nothing, and then there is nothing to cut either,
        // unless an effect is set to blur all of a window whatever is asked for: the
        // corners of the window itself are cut out of that.
        void planDecorationBlur(EffectWindow *window, const Look &look, CornerPlan &plan) const
        {
            if (look.maximized || !window->decorationHasAlpha()) {
                return;
            }
            const bool asked = decorationAsksForBlur(window);
            const RectF area = asked ? look.blurShape : RectF(QPointF(), window->frameGeometry().size());
            const qreal radius = std::min({asked ? look.blurRadius : look.radius, area.width() / 2, area.height() / 2});
            if (area.isEmpty() || radius <= 0) {
                return;
            }
            // The decoration may ask for blur that no effect paints, and what is not
            // blurred has no corners to cut, nor is it any more of the window than
            // what the decoration paints itself
            if (!blurMayReach(window, area)) {
                return;
            }
            plan.decorationBlur = area;
            plan.decorationBlurRadius = radius;
            plan.decorationPaints = asked;

            // A corner that meets the content is no corner of the window: there
            // the blur carries on into the content, a title bar above it say.
            const RectF contents = window->contentsRect();
            const RectF meeting = contents.isEmpty() ? RectF() : contents.adjusted(-1, -1, 1, 1);
            const std::array<QPointF, 4> points{area.topLeft(), area.topRight(), area.bottomLeft(), area.bottomRight()};
            // With nothing asked for, what reaches the window may be no more than the
            // blur that the application asks for in its content
            const auto reached = [&](int i) {
                return blurMayReach(window, RectF(i % 2 == 0 ? area.left() : area.right() - radius, i < 2 ? area.top() : area.bottom() - radius, radius, radius));
            };
            for (int i = 0; i < 4; ++i) {
                if (!meeting.contains(points[i]) && (asked || reached(i))) {
                    plan.corners[ContentCorners + i] = Corner::Cut;
                }
            }
        }

        // Exactly BlurEffect::shouldBlur() of KWin 6.8 and master, turned round: whether
        // KWin's own blur leaves the window alone in this frame
        static bool kwinBlurSkips(EffectWindow *window, int mask, const WindowPaintData &data)
        {
            if (window->data(WindowForceBlurRole).toBool()) {
                return false;
            }
            const bool scaled = !qFuzzyCompare(data.xScale(), 1.0) && !qFuzzyCompare(data.yScale(), 1.0);
            const bool translated = data.xTranslation() || data.yTranslation();
            return effects->activeFullScreenEffect() || scaled || translated || (mask & Effect::PAINT_WINDOW_TRANSFORMED);
        }

        // The rule KWin's blur follows for windows that are being animated
        static bool blurSkipped(EffectWindow *window, int mask, const WindowPaintData &data)
        {
            if (window->data(WindowForceBlurRole).toBool()) {
                return false;
            }
            return effects->activeFullScreenEffect() || (mask & Effect::PAINT_WINDOW_TRANSFORMED)
            || data.xScale() != 1 || data.yScale() != 1 || data.xTranslation() != 0 || data.yTranslation() != 0;
        }

        // Positions and sizes snapped to physical pixels like the renderer does
        static QPointF snapped(const QPointF &point, qreal scale)
        {
            return QPointF(std::round(point.x() * scale), std::round(point.y() * scale));
        }

        static QSizeF snappedSize(const QSizeF &size, qreal scale)
        {
            return QSizeF(std::round(size.width() * scale), std::round(size.height() * scale));
        }

        static GLenum formatOf(const RenderTarget &renderTarget)
        {
            return renderTarget.texture() ? renderTarget.texture()->internalFormat() : GL_RGBA8;
        }

        // From pixels of the screen layout to those of the render target
        static Rect toDevice(const RenderViewport &viewport, const Rect &pixels)
        {
            return pixels.translated(viewport.renderOffset() - viewport.scaledRenderRect().topLeft());
        }

        static bool touches(const Region &deviceRegion, const Rect &deviceRect)
        {
            return deviceRegion == Region::infinite() || !deviceRegion.intersected(deviceRect).isEmpty();
        }

        static bool covers(const Region &deviceRegion, const Rect &deviceRect)
        {
            return deviceRegion == Region::infinite() || Region(deviceRect).subtracted(deviceRegion).isEmpty();
        }

        // Blits are given in whole logical pixels: returns such a rectangle that
        // contains `pixels`, and the pixels it really covers
        static std::pair<Rect, Rect> blitArea(const RenderViewport &viewport, const Rect &pixels)
        {
            const Rect logical = RectF(pixels.x() - 1, pixels.y() - 1, pixels.width() + 2, pixels.height() + 2)
            .scaled(1.0 / viewport.scale())
            .roundedOut();
            const Rect covered = viewport.mapToRenderTargetTexture(logical)
            .translated(viewport.scaledRenderRect().topLeft() - viewport.renderOffset());
            return {logical, covered};
        }

        // Saves what the framebuffer shows at `pixels` right now
        static bool snapshot(Copy &copy, const Rect &pixels, const RenderTarget &renderTarget, const RenderViewport &viewport)
        {
            const auto [logical, covered] = blitArea(viewport, pixels);
            copy.allocate(formatOf(renderTarget), covered.size(), GL_NEAREST);
            if (!copy.valid()) {
                return false;
            }
            copy.area = covered;
            return copy.framebuffer->blitFromRenderTarget(renderTarget, viewport, logical, Rect(QPoint(), covered.size()));
        }

        // Like snapshot(), for a copy that lasts: only what is being repainted is
        // taken over, as elsewhere the framebuffer still holds a finished frame
        // with the window on it.
        void update(Copy &copy, const Rect &pixels, const RenderTarget &renderTarget, const RenderViewport &viewport, const Region &deviceRegion)
        {
            const auto [logical, covered] = blitArea(viewport, pixels);
            const Rect device = toDevice(viewport, covered);
            // `covered` is a little more than that, as it is in whole logical pixels. That
            // reaches into the content, and past the edge of the screen: counting it had
            // the corners copied whenever the content changed, and never in one go.
            const Rect needed = toDevice(viewport, pixels).intersected(renderTarget.transformedRect());
            const bool fresh = copy.allocate(formatOf(renderTarget), covered.size(), GL_NEAREST) || copy.area != covered;
            if (!copy.valid()) {
                return;
            }
            copy.area = covered;
            const Rect whole(QPoint(), covered.size());
            if (fresh || covers(deviceRegion, needed)) {
                copy.framebuffer->blitFromRenderTarget(renderTarget, viewport, logical, whole);
                if (!covers(deviceRegion, needed)) {
                    effects->addRepaint(logical); // take a proper one next frame
                }
                return;
            }
            if (!touches(deviceRegion, needed)) {
                return;
            }
            Copy &scratch = tools().scratch;
            scratch.allocate(formatOf(renderTarget), covered.size(), GL_NEAREST);
            if (!scratch.valid()) {
                return;
            }
            scratch.framebuffer->blitFromRenderTarget(renderTarget, viewport, logical, whole);
            GLFramebuffer::pushFramebuffer(scratch.framebuffer.get());
            for (const Rect &rect : deviceRegion.rects()) {
                if (const Rect part = rect.intersected(device); !part.isEmpty()) {
                    const Rect local = part.translated(-device.topLeft());
                    copy.framebuffer->blitFromFramebuffer(local, local, GL_NEAREST);
                }
            }
            GLFramebuffer::popFramebuffer();
        }

        // Takes over what is behind a border, as far as it is being repainted. Copied pixel by
        // pixel in the coordinates of the framebuffer, so nothing next to it gets in: what
        // is under the content need not have been painted.
        static void updateBorder(BorderBlur &border, const Rect &pixels, const RenderTarget &renderTarget, const RenderViewport &viewport, const Region &deviceRegion)
        {
            const Rect device = toDevice(viewport, pixels).intersected(renderTarget.transformedRect());
            if (device.isEmpty()) {
                return;
            }
            const auto toFramebuffer = [&renderTarget](const Rect &rect) {
                return renderTarget.transform().map(rect, renderTarget.transformedSize());
            };
            const Rect area = toFramebuffer(device);
            Copy &copy = border.background;
            const bool fresh = copy.allocateExactly(formatOf(renderTarget), area.size(), GL_LINEAR) || copy.area != area;
            if (!copy.valid()) {
                return;
            }
            copy.area = area;
            border.outdated = true;
            if (fresh || deviceRegion == Region::infinite()) {
                copy.framebuffer->blitFromFramebuffer(area, Rect(QPoint(), area.size()), GL_NEAREST);
                if (!covers(deviceRegion, device)) {
                    effects->addRepaint(RectF(pixels).scaled(1.0 / viewport.scale()).roundedOut()); // take a proper one next frame
                }
                return;
            }
            for (const Rect &rect : deviceRegion.rects()) {
                if (const Rect part = rect.intersected(device); !part.isEmpty()) {
                    const Rect from = toFramebuffer(part);
                    copy.framebuffer->blitFromFramebuffer(from, from.translated(-area.topLeft()), GL_NEAREST);
                }
            }
        }

        // Puts the blur behind a border, where that is being repainted
        void paintBorder(const CornerPaint &paint, BorderBlur &border, const Rect &pixels, const RenderTarget &renderTarget, const RenderViewport &viewport,
                         const Region &deviceRegion, const WindowPaintData &data)
        {
            if (!border.background.valid() || !touches(deviceRegion, toDevice(viewport, pixels))) {
                return;
            }
            const BlurSettings &settings = blurSettings();
            if (border.outdated || !(border.blurredWith == settings)) {
                if (!blur(border, settings, viewport.scale(), formatOf(renderTarget))) {
                    return;
                }
                border.blurredWith = settings;
                border.outdated = false;
            }
            const QPointF offset = viewport.renderOffset() - viewport.scaledRenderRect().topLeft();
            const OutputTransform transform = renderTarget.transform();
            const QSizeF bounds = renderTarget.transformedSize();
            const Rect area = border.background.area;
            const qreal opacity = paint.window->opacity() * data.opacity();
            replace(paint, paint.box, paint.boxRadius, false, pixels, viewport, deviceRegion, border.levels.front().texture.get(), nullptr, opacity * opacity,
                    [&](const QPointF &p) {
                        const QPointF at = transform.map(p + offset, bounds);
                        return QVector2D((at.x() - area.x()) / area.width(), 1.0 - (at.y() - area.y()) / area.height());
                    },
                    &border.blurredWith);
        }

        bool blur(BorderBlur &border, const BlurSettings &settings, qreal scale, GLenum format)
        {
            std::unique_ptr<GLShader> &shader = tools().blurShader;
            if (!shader) {
                shader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, kCornerVertex, kBlurFragment);
            }
            if (!shader) {
                return false;
            }
            // KWin blurs in logical pixels, and this in physical ones. Every step more reaches
            // twice as far.
            const int iterations = settings.iterations + std::max(int(std::round(std::log2(scale))), 0);
            border.levels.resize(iterations);
            for (int i = 0; i < iterations; ++i) {
                const QSize size = (border.background.texture->size() / (2 << i)).expandedTo(QSize(1, 1));
                border.levels[i].allocateExactly(format, size, GL_LINEAR);
                if (!border.levels[i].valid()) {
                    return false;
                }
            }

            glDisable(GL_BLEND);
            ShaderBinder binder(shader.get());
            const auto pass = [&](const Copy &from, const Copy &to) {
                const RectF target(QPointF(), to.texture->size());
                QMatrix4x4 projection;
                projection.ortho(QRectF(target));
                shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, projection);
                shader->setUniform("reach", QVector2D(0.5f / from.texture->width(), 0.5f / from.texture->height()) * settings.offset);
                from.texture->bind();
                GLFramebuffer::pushFramebuffer(to.framebuffer.get());
                drawRects({target}, [&target](const QPointF &p) {
                    return QVector2D(p.x() / target.width(), 1.0 - p.y() / target.height());
                });
                GLFramebuffer::popFramebuffer();
            };
            shader->setUniform("upwards", 0);
            for (int i = 0; i < iterations; ++i) {
                pass(i == 0 ? border.background : border.levels[i - 1], border.levels[i]);
            }
            // the last one upwards is done while painting, see replace()
            shader->setUniform("upwards", 1);
            for (int i = iterations - 1; i > 0; --i) {
                pass(border.levels[i], border.levels[i - 1]);
            }
            return true;
        }

        template<typename TextureCoordinate>
        static void drawRects(const QList<RectF> &rects, TextureCoordinate coordinate)
        {
            QList<GLVertex2D> vertices;
            vertices.reserve(rects.size() * 6);
            for (const RectF &rect : rects) {
                const QPointF topLeft(rect.left(), rect.top());
                const QPointF topRight(rect.right(), rect.top());
                const QPointF bottomLeft(rect.left(), rect.bottom());
                const QPointF bottomRight(rect.right(), rect.bottom());
                for (const QPointF &p : {topLeft, bottomLeft, bottomRight, topLeft, bottomRight, topRight}) {
                    vertices.append(GLVertex2D{QVector2D(p), coordinate(p)});
                }
            }
            GLVertexBuffer *vbo = GLVertexBuffer::streamingBuffer();
            vbo->reset();
            vbo->setVertices(vertices);
            vbo->render(GL_TRIANGLES);
        }

        Tools &tools()
        {
            return m_tools.get(m_view);
        }

        // Null if it cannot be made here
        const CornerShader *cornerShader()
        {
            CornerShader &corner = tools().cornerShader;
            if (!corner.shader) {
                corner.shader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, kCornerVertex, kCornerFragment);
                if (!corner.shader) {
                    return nullptr;
                }
                GLShader *shader = corner.shader.get();
                corner.box = shader->uniformLocation("box");
                corner.boxRadius = shader->uniformLocation("boxRadius");
                corner.painted = shader->uniformLocation("painted");
                corner.insideOutline = shader->uniformLocation("insideOutline");
                corner.outline = shader->uniformLocation("outline");
                corner.outlineRadius = shader->uniformLocation("outlineRadius");
                corner.amount = shader->uniformLocation("amount");
                corner.blurred = shader->uniformLocation("blurred");
                corner.reach = shader->uniformLocation("reach");
                corner.colorMatrix = shader->uniformLocation("colorMatrix");
                corner.noise = shader->uniformLocation("noise");
                corner.noiseScale = shader->uniformLocation("noiseScale");
                corner.tint = shader->uniformLocation("tint");
                corner.autoTint = shader->uniformLocation("autoTint");
                corner.autoTintRange = shader->uniformLocation("autoTintRange");
                corner.oklabSaturation = shader->uniformLocation("oklabSaturation");
            }
            return &corner;
        }

        // Paints `source` over the part of a corner square that the rounded
        // rectangle `box` does not cover: the surface, or what the decoration has
        // blurred, which is `painted` by it. `blurred` is set for the blur done here.
        template<typename TextureCoordinate>
        void replace(const CornerPaint &paint, const QVector4D &box, const QVector4D &boxRadius, bool painted, const Rect &square,
                     const RenderViewport &viewport, const Region &deviceRegion, GLTexture *source, const QVector4D *outline,
                     qreal amount, TextureCoordinate coordinate, const BlurSettings *blurred = nullptr)
        {
            QList<RectF> rects;
            if (deviceRegion == Region::infinite()) {
                rects.append(RectF(square));
            } else {
                const QPoint toLayout = viewport.scaledRenderRect().topLeft() - viewport.renderOffset();
                for (const Rect &rect : deviceRegion.rects()) {
                    if (const Rect part = rect.translated(toLayout).intersected(square); !part.isEmpty()) {
                        rects.append(RectF(part));
                    }
                }
            }
            if (rects.isEmpty() || !source) {
                return;
            }

            const CornerShader *corner = cornerShader();
            if (!corner) {
                return;
            }
            GLShader *shader = corner->shader.get();
            ShaderBinder binder(shader);
            shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
            shader->setUniform(corner->box, box);
            shader->setUniform(corner->boxRadius, boxRadius);
            shader->setUniform(corner->painted, painted ? 1 : 0);
            shader->setUniform(corner->insideOutline, outline ? 1 : 0);
            shader->setUniform(corner->outline, paint.outline);
            shader->setUniform(corner->outlineRadius, paint.outlineRadius);
            shader->setUniform(corner->amount, float(amount));
            shader->setUniform(corner->blurred, blurred ? 1 : 0);
            if (blurred) {
                shader->setUniform(corner->reach, QVector2D(0.5f / source->width(), 0.5f / source->height()) * blurred->offset);
                shader->setUniform(corner->colorMatrix, blurred->colorMatrix);
                shader->setUniform(corner->noise, float(blurred->noise));
                // KWin and Glass size the grain by the primary screen's DPI,
                // not by the scale of the screen it is on
                const QScreen *primary = QGuiApplication::primaryScreen();
                shader->setUniform(corner->noiseScale, float(primary ? std::max(primary->logicalDotsPerInch() / 96.0, 1.0) : 1.0));

                const KDecoration3::Decoration *decoration = paint.window->decoration();
                const QColor tint = blurred->paletteTint && decoration ? decoration->window()->palette().color(QPalette::Window) : blurred->tint;
                float strength = 0.0f;
                if (blurred->titleBarTinted) {
                    strength = blurred->paletteTint && blurred->autoTint ? 1.0f : float(tint.alphaF());
                }
                shader->setUniform(corner->tint, QVector4D(tint.redF(), tint.greenF(), tint.blueF(), strength));
                shader->setUniform(corner->autoTint, blurred->autoTint ? 1 : 0);
                shader->setUniform(corner->autoTintRange, blurred->autoTintRange);
                shader->setUniform(corner->oklabSaturation, blurred->oklabSaturation);
            }
            source->bind();
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
            drawRects(rects, coordinate);
            glDisable(GL_BLEND);
        }

        // The blur effect's settings. They are in kwinrc, which KWin does not say
        // this effect when it changes, and parsing that file is far too slow to be
        // done while painting: it took a few milliseconds, every other second, right
        // in the middle of a frame. So a few times a second only the file's time and
        // size are looked at, and which blur effect is loaded, and the file is read
        // when one of them is not what it was.
        const BlurSettings &blurSettings() const
        {
            if (m_settingsAge.isValid() && m_settingsAge.elapsed() <= 500) {
                return m_settings;
            }
            m_settingsAge.start();

            const QString name = blurEffectName();
            if (name.isEmpty()) {
                // no blur effect: there are no settings to keep up with
                if (m_settingsRead || !m_settings.effect.isEmpty()) {
                    m_settings = BlurSettings();
                    m_settingsRead = false;
                    m_itemsSeen = false;
                }
                return m_settings;
            }
            const QString file = effects->config()->name();
            const QFileInfo info(QDir::isAbsolutePath(file) ? file : QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + file);
            const QDateTime modified = info.lastModified();
            const qint64 size = info.size();
            if (!m_settingsRead || name != m_settings.effect || modified != m_settingsModified || size != m_settingsSize) {
                if (name != m_settings.effect) {
                    m_itemsSeen = false; // another effect: what was seen of the last one says nothing
                }
                m_settings = readBlurSettings(name);
                m_settingsModified = modified;
                m_settingsSize = size;
                m_settingsRead = true;
            }
            return m_settings;
        }

        std::map<EffectWindow *, State> m_windows;
        PerContext<Tools> m_tools;
        RenderView *m_view = nullptr; // the one that is being painted
        mutable BlurSettings m_settings;
        mutable QElapsedTimer m_settingsAge;
        mutable QDateTime m_settingsModified;
        mutable qint64 m_settingsSize = -1;
        mutable bool m_settingsRead = false;
        mutable bool m_itemsSeen = false; // some window had a blur effect's item, see blurMayReach()
        bool m_enabled = true;
    };

    // -------------------------------------------------------------------------
    // The edge of the content, where it has the same colour as the title bar
    //
    // KWin blends the antialiased edge of the content with the fill behind it on
    // the screen, in the screen's own colour depth. The content's share of a pixel
    // is rounded to one of the few levels that has, and so is what is left of the
    // fill. So with the very same colour on both sides, some of the pixels in
    // between still come out a level or two off. Which ones, if any, is up to the
    // GPU and the colour. Some bright colours are further off: KWin clips what the
    // screen cannot show, and that too only after multiplying by the alpha.
    //
    // That cannot be helped beforehand, but it can be put right afterwards. Once
    // the window is painted, the pixels on the edge are looked at again, together
    // with the fill on the one side and the content a little further in on the
    // other. If the screen shows the very same colour on both sides, the pixels in
    // between get it as well, except for one so far off that the application must
    // have drawn something there. If the two sides differ, nothing is changed.
    // -------------------------------------------------------------------------

    static const QByteArray kEdgeFragment = QByteArrayLiteral(R"glsl(
#version 140

uniform sampler2D sampler;     // a part of the edge, copied from the screen pixel by pixel
uniform sampler2D fillSampler; // a single pixel, of the fill
uniform vec2 toCopy;           // from a pixel of the screen to the same one in the copy
uniform int obscured;          // another window is on top of this part, and in the copy too
uniform vec4 box;              // the content: its centre, and half its size
uniform float radius;
uniform float level;           // from one level of the screen to the next
uniform float brightest;       // what is above it gets clipped

in vec2 texcoord0; // from the content's top left

out vec4 fragColor;

void main()
{
    // How much of the pixel the content leaves uncovered, computed the way
    // KWin's own rounded corners are
    vec2 p = texcoord0 - box.xy;
    vec2 q = abs(p) - box.zw + vec2(radius);
    float f = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
    float uncovered = 0.5 + f / fwidth(f);

    ivec2 at = ivec2(gl_FragCoord.xy) + ivec2(toCopy);
    vec4 here = texelFetch(sampler, at, 0);
    vec4 fill = texelFetch(fillSampler, ivec2(0), 0);

    // Whether the content has the fill's colour too, two and a half pixels further
    // in. Where another window may hide that, the pixel has to speak for itself.
    vec2 inwards = sign(-p) * normalize(max(q, vec2(0.001))) * 2.5;
    vec2 steps = vec2(dot(dFdx(texcoord0), inwards), dot(dFdy(texcoord0), inwards));
    ivec2 within = clamp(at + ivec2(floor(steps + 0.5)), ivec2(0), textureSize(sampler, 0) - 1);
    bool same = all(lessThan(abs(texelFetch(sampler, within, 0) - fill), vec4(0.5 * level)));

    // The content's colour is up to half a level off the one it is rounded to,
    // and its share, the fill's and the two together are each rounded again.
    float reach = 2.5 * level;
    float along = min(q.x, q.y);
    if (along > 0.0) {
        // On the curve, what the content adds can be off by more, as KWin's tone
        // mapping comes after the multiplication by alpha as well. This allows for
        // it, and is less than an application draws there for anyone to see.
        reach += same ? (1.0 - clamp(uncovered, 0.0, 1.0)) * 12.0 / 255.0 : 0.0;
    } else if (along > -1.0) {
        // The pixel next to either end of the curve is not covered entirely
        // either, and has no fill behind it: that much of it can be anything.
        reach += clamp(uncovered, 0.0, 0.1);
    }

    // A pixel that was not clipped, as it is covered only in part, counts as the
    // brightest there is
    vec4 most = vec4(vec3(brightest), 1.0);
    vec4 difference = abs(min(here, most) - min(fill, most));

    if (uncovered < -0.01 || !(same || obscured != 0) || any(greaterThan(difference, vec4(reach)))) {
        discard;
    }
    fragColor = fill;
}
    )glsl");

    class SeamlessEdge
    {
    public:
        // What the outermost pixel of a corner comes out as on the screen depends on, see
        // finish(): it is painted anew only when one of these changes
        struct FillKey {
            QColor color;      // the fill, as the decoration says
            qreal brightness = 1;
            qreal saturation = 1;
            std::shared_ptr<ColorDescription> colorDescription; // of the screen
            int radius = 0;
            qreal scale = 0;
            GLint format = 0;

            bool operator==(const FillKey &other) const
            {
                return color == other.color && brightness == other.brightness && saturation == other.saturation && radius == other.radius
                    && scale == other.scale && format == other.format && colorDescription && other.colorDescription
                    && *colorDescription == *other.colorDescription;
            }
        };

        // The parts of the edge: top left, top right, bottom left and bottom right corner,
        // then the top, bottom, left and right side
        static constexpr int Parts = 8;
        using EdgeParts = std::array<bool, Parts>;

        // Called when the window has just been painted the way it is, not moved,
        // scaled or faded, with a fill that is opaque. `draw` paints the window
        // once more, into what it is given. `wanted` are the parts where the content is
        // opaque: what is translucent shows what is behind the window, and does not have the
        // fill's colour whatever its own is, so there is nothing to put right there. A window
        // that is translucent all around is left alone altogether, as a look at the screen has
        // the graphics card finish what it was given first.
        template<typename Draw>
        void finish(RenderView *view, EffectWindow *window, const RenderTarget &renderTarget, const RenderViewport &viewport, const Region &deviceRegion,
                    const QColor &fillColor, const EdgeParts &wanted, const WindowPaintData &data, Draw draw)
        {
            if (std::none_of(wanted.begin(), wanted.end(), [](bool part) { return part; })) {
                return;
            }
            const WindowItem *windowItem = window->windowItem();
            const SurfaceItem *surface = windowItem ? windowItem->surfaceItem() : nullptr;
            if (!surface || !renderTarget.texture() || GLFramebuffer::currentFramebuffer() != renderTarget.framebuffer()) {
                return;
            }
            Tools &tools = m_tools.get(view);
            const EdgeShader *edge = edgeShader(tools);
            if (!edge) {
                return;
            }
            GLShader *shader = edge->shader.get();
            // Where the renderer puts the content, in the pixels of the screen layout
            const qreal scale = viewport.scale();
            QPointF origin;
            for (const Item *item = surface; item; item = item == windowItem ? nullptr : item->parentItem()) {
                origin += CornerBlur::snapped(item->position(), scale);
            }
            const Rect box(origin.toPoint(), CornerBlur::snappedSize(surface->size(), scale).toSize());
            const int radius = std::round(surface->borderRadius().topLeft() * scale);
            const int side = radius + 1; // with the pixel next to the end of the curve
            const int width = box.width() - 2 * side;
            const int height = box.height() - 2 * side;
            if (radius < 1 || width <= 0 || height <= 0) {
                return;
            }

            // The corners, and the outermost pixels of the straight sides between
            // them: KWin's shader takes those to be covered all but a hair, which
            // can be enough to have a whole side rounded the other way.
            const auto around = [&](int thickness) {
                return std::array<Rect, Parts>{
                    Rect(box.left(), box.top(), side, side),
                    Rect(box.right() - side, box.top(), side, side),
                    Rect(box.left(), box.bottom() - side, side, side),
                    Rect(box.right() - side, box.bottom() - side, side, side),
                    Rect(box.left() + side, box.top(), width, thickness),
                    Rect(box.left() + side, box.bottom() - thickness, width, thickness),
                    Rect(box.left(), box.top() + side, thickness, height),
                    Rect(box.right() - thickness, box.top() + side, thickness, height),
                };
            };
            const std::array<Rect, Parts> parts = around(1);
            const std::array<Rect, Parts> seen = around(4); // with the content further in

            // Copies those that are being painted. They are moved pixel by pixel in
            // the coordinates of the framebuffer, so it makes no difference if the
            // screen is turned or flipped.
            const QPoint toDevice = CornerBlur::toDevice(viewport, box).topLeft() - box.topLeft();
            std::array<Rect, Parts> copied; // where they were in the framebuffer
            bool any = false;
            for (int i = 0; i < Parts; ++i) {
                const Rect device = seen[i].translated(toDevice).intersected(renderTarget.transformedRect());
                if (!wanted[i] || device.isEmpty() || !CornerBlur::touches(deviceRegion, parts[i].translated(toDevice))) {
                    continue;
                }
                copied[i] = renderTarget.transform().map(device, renderTarget.transformedSize());
                any = true;
            }
            if (!any) {
                return; // nothing of the edge is repainted, which is most frames
            }
            const Format format = currentFormat(tools, renderTarget);
            auto &copies = tools.copies[format.internal].parts;
            for (int i = 0; i < Parts; ++i) {
                const Rect &from = copied[i];
                if (from.isEmpty()) {
                    continue;
                }
                if (!copies[i].allocate(format, from.size())) {
                    return;
                }
                copies[i].framebuffer->blitFromFramebuffer(from, Rect(QPoint(), from.size()), GL_NEAREST);
            }

            // The outermost pixel of a corner shows nothing but the fill, or, in a
            // corner too small for that, the title bar right above it does. It is
            // painted by itself, as on the screen another window may be on top.
            // That is all of the window painted once more, so it is kept for as long
            // as nothing that it depends on changes.
            Fill &fillCache = tools.fills[window];
            Copy &fill = fillCache.pixel;
            const FillKey key{
                .color = fillColor,
                .brightness = data.brightness(),
                .saturation = data.saturation(),
                .colorDescription = renderTarget.colorDescription(),
                .radius = radius,
                .scale = scale,
                .format = format.internal,
            };
            if (!(fillCache.key == key) || !fill.framebuffer) {
                if (fillCache.key.format != key.format) {
                    fill.release(); // allocate() keeps a texture of another format
                }
                if (!fill.allocate(format, QSize(1, 1))) {
                    return;
                }
                const QPoint outermost = box.topLeft() - QPoint(0, radius < 4 ? 1 : 0);
                const RenderTarget pixel(fill.framebuffer.get(), renderTarget.colorDescription());
                const RenderViewport corner(RectF(Rect(outermost, QSize(1, 1))).scaled(1.0 / scale), scale, pixel, QPoint());
                GLFramebuffer::pushFramebuffer(fill.framebuffer.get());
                glClearColor(0, 0, 0, 0);
                glClear(GL_COLOR_BUFFER_BIT);
                draw(pixel, corner, Region(Rect(0, 0, 1, 1)));
                GLFramebuffer::popFramebuffer();
                fillCache.key = key;
            }

            ShaderBinder binder(shader);
            shader->setUniform(GLShader::Mat4Uniform::ModelViewProjectionMatrix, viewport.projectionMatrix());
            shader->setUniform(edge->box, QVector4D(box.width(), box.height(), box.width(), box.height()) / 2);
            shader->setUniform(edge->radius, float(radius));
            shader->setUniform(edge->level, 1.0f / format.levels);
            const ColorDescription &from = *surface->colorDescription();
            const ColorDescription &to = *renderTarget.colorDescription();
            const double white = to.referenceLuminance() * from.maxHdrLuminance().value_or(from.referenceLuminance()) / from.referenceLuminance();
            const float most = std::min(white, to.maxHdrLuminance().value_or(white));
            shader->setUniform(edge->brightest, to.transferFunction().nitsToEncoded(QVector3D(most, most, most)).x());
            shader->setUniform(edge->fillSampler, 1);
            glActiveTexture(GL_TEXTURE1);
            fill.texture->bind();
            glActiveTexture(GL_TEXTURE0);
            glDisable(GL_BLEND);

            // What lies on top of the window, looked up once and not for each part: the
            // stacking order is a new list every time, and the geometry of every window
            // above was worked out once for every part, eight times
            std::vector<RectF> above;
            {
                const QList<EffectWindow *> windows = effects->stackingOrder();
                for (auto it = std::find(windows.begin(), windows.end(), window); it != windows.end(); ++it) {
                    if (*it != window && (*it)->isVisible()) {
                        above.push_back((*it)->expandedGeometry().scaled(scale));
                    }
                }
            }
            const auto obscured = [&above](const Rect &part) {
                return std::any_of(above.begin(), above.end(), [&part](const RectF &other) {
                    return other.intersects(RectF(part));
                });
            };
            for (int i = 0; i < Parts; ++i) {
                if (copied[i].isEmpty()) {
                    continue;
                }
                QList<RectF> rects;
                if (deviceRegion == Region::infinite()) {
                    rects.append(RectF(parts[i]));
                } else {
                    for (const Rect &rect : deviceRegion.rects()) {
                        if (const Rect part = rect.translated(-toDevice).intersected(parts[i]); !part.isEmpty()) {
                            rects.append(RectF(part));
                        }
                    }
                }
                // OpenGL counts the rows from the bottom
                const int below = renderTarget.size().height() - copied[i].y();
                shader->setUniform(edge->toCopy, QVector2D(-copied[i].x(), copies[i].texture->height() - below));
                shader->setUniform(edge->obscured, obscured(seen[i]) ? 1 : 0);
                copies[i].texture->bind();
                CornerBlur::drawRects(rects, [&box](const QPointF &p) {
                    return QVector2D(p - QPointF(box.topLeft()));
                });
                copies[i].texture->unbind();
            }
            glActiveTexture(GL_TEXTURE1);
            fill.texture->unbind();
            glActiveTexture(GL_TEXTURE0);
        }

        void forgetView(RenderView *view)
        {
            m_tools.forgetView(view);
        }

        void forget(EffectWindow *window)
        {
            m_tools.forEach([window](Tools &tools) {
                tools.fills.erase(window);
            });
        }

    private:
        struct Format {
            GLint internal = GL_RGBA8;
            GLenum type = GL_UNSIGNED_BYTE;
            float levels = 255;
        };

        // The edge shader, with the places of its uniforms, see CornerBlur::CornerShader
        struct EdgeShader {
            std::unique_ptr<GLShader> shader;
            int box = -1;
            int radius = -1;
            int level = -1;
            int brightest = -1;
            int fillSampler = -1;
            int toCopy = -1;
            int obscured = -1;
        };

        // What a framebuffer was found to hold, see currentFormat()
        struct KnownFormat {
            GLFramebuffer *framebuffer = nullptr;
            GLuint handle = 0;
            GLTexture *texture = nullptr;
            GLenum reported = 0; // what the texture says it is
            QSize size;
            Format format;
        };

        struct Tools;
        static const EdgeShader *edgeShader(Tools &tools);

        // What the current framebuffer really holds. Asking OpenGL that is a round trip to
        // the driver, which waits for all that was queued before it where it runs OpenGL in
        // a thread of its own, so it is asked once for each framebuffer that is painted on.
        static Format currentFormat(Tools &tools, const RenderTarget &renderTarget);

        // Holds pixels of the screen without rounding them once more. It is not
        // made with GLTexture::allocate(), as that of KWin 6.8 makes 8 bits per
        // colour of whatever it is asked for, and many screens have 10.
        struct Copy {
            GLuint name = 0;
            std::unique_ptr<GLTexture> texture;
            std::unique_ptr<GLFramebuffer> framebuffer;

            ~Copy()
            {
                release();
            }

            bool allocate(const Format &format, const QSize &size)
            {
                if (!texture || texture->width() < size.width() || texture->height() < size.height()) {
                    const QSize room = texture ? size.expandedTo(texture->size()) : size;
                    release();
                    glGenTextures(1, &name);
                    glBindTexture(GL_TEXTURE_2D, name);
                    glTexImage2D(GL_TEXTURE_2D, 0, format.internal, room.width(), room.height(), 0, GL_RGBA, format.type, nullptr);
                    glBindTexture(GL_TEXTURE_2D, 0);
                    texture = GLTexture::createNonOwningWrapper(name, format.internal, room);
                    texture->setFilter(GL_NEAREST);
                    framebuffer = std::make_unique<GLFramebuffer>(texture.get());
                }
                return framebuffer->valid();
            }

            void release()
            {
                framebuffer.reset();
                texture.reset();
                if (name) {
                    glDeleteTextures(1, &name);
                    name = 0;
                }
            }
        };

        // One set for each format, as screens can differ in that, and what records
        // one of them can differ from it too
        struct CopySet {
            std::array<Copy, Parts> parts;
        };

        // The outermost pixel of a window's corners, see finish()
        struct Fill {
            Copy pixel;
            FillKey key;
        };

        struct Tools {
            std::map<GLint, CopySet> copies;
            std::map<EffectWindow *, Fill> fills;
            EdgeShader shader;
            // A screen has a few framebuffers that it takes turns with, and there can be
            // more than one screen, so that remembering the last one only is no use
            std::array<KnownFormat, 8> formats;
            size_t nextFormat = 0;
        };
        PerContext<Tools> m_tools;
    };

    const SeamlessEdge::EdgeShader *SeamlessEdge::edgeShader(Tools &tools)
    {
        EdgeShader &edge = tools.shader;
        if (!edge.shader) {
            edge.shader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, kCornerVertex, kEdgeFragment);
            if (!edge.shader) {
                return nullptr;
            }
            GLShader *shader = edge.shader.get();
            edge.box = shader->uniformLocation("box");
            edge.radius = shader->uniformLocation("radius");
            edge.level = shader->uniformLocation("level");
            edge.brightest = shader->uniformLocation("brightest");
            edge.fillSampler = shader->uniformLocation("fillSampler");
            edge.toCopy = shader->uniformLocation("toCopy");
            edge.obscured = shader->uniformLocation("obscured");
        }
        return &edge;
    }

    SeamlessEdge::Format SeamlessEdge::currentFormat(Tools &tools, const RenderTarget &renderTarget)
    {
        GLFramebuffer *framebuffer = renderTarget.framebuffer();
        GLTexture *texture = renderTarget.texture();
        for (const KnownFormat &known : tools.formats) {
            if (known.framebuffer == framebuffer && known.handle == framebuffer->handle() && known.texture == texture
                && known.reported == texture->internalFormat() && known.size == texture->size()) {
                return known.format;
            }
        }
        GLint bits = 0;
        GLint type = 0;
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_RED_SIZE, &bits);
        glGetFramebufferAttachmentParameteriv(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_FRAMEBUFFER_ATTACHMENT_COMPONENT_TYPE, &type);
        Format format;
        if (type == GL_FLOAT) {
            format = Format{GL_RGBA16F, GL_HALF_FLOAT, 1023};
        } else if (bits == 16) {
            format = Format{GL_RGBA16, GL_UNSIGNED_SHORT, 1023};
        } else if (bits == 10) {
            format = Format{GL_RGB10_A2, GL_UNSIGNED_INT_2_10_10_10_REV, 1023};
        }
        tools.formats[tools.nextFormat++ % tools.formats.size()] = KnownFormat{framebuffer, framebuffer->handle(), texture, texture->internalFormat(), texture->size(), format};
        return format;
    }

    class RoundedContentEffect : public Effect
    {
        Q_OBJECT

    public:
        RoundedContentEffect()
        {
            // before anything else, so that KWin never calls it by another table
            RunningKWin::self().adopt(this, functions());

            readParts();
            connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *window) {
                // Quietly: the items that are taken out of the window can reach past it, where it
                // got smaller right before it was closed, and then it gets another bounding
                // rectangle. An animation effect listens for that. When such an effect is ended,
                // with compositing, with KWin or on its own, the windows that it still animates
                // away are deleted from within its destructor, and what it would look at in
                // response is half gone. That was a crash. Nobody needs to know: the window is
                // deleted right after this.
                const QSignalBlocker quiet(window);
                m_looks.erase(window);
                m_seamlessEdge.forget(window);
                m_cornerFills.erase(window);
                m_gapFills.erase(window);
                m_contentLines.erase(window);
                m_cornerBlur.forget(window);
                m_treated.erase(window);
            });
            connect(effects, &EffectsHandler::viewRemoved, this, [this](RenderView *view) {
                m_cornerBlur.forgetView(view);
                m_seamlessEdge.forgetView(view);
                if (m_view == view) {
                    m_view = nullptr;
                }
            });
        }

        ~RoundedContentEffect() override
        {
            if (effects) {
                while (!m_treated.empty()) {
                    release(*m_treated.begin());
                }
            }
        }

        int requestedEffectChainPosition() const override
        {
            return 99;
        }

        void reconfigure(ReconfigureFlags) override
        {
            m_cornerBlur.reloadSettings();
            readParts();
            effects->addRepaintFull();
        }

        // KWin asks this before every frame, and leaves an effect that is not
        // active out of painting it altogether. This one is active only while there
        // is a window that it is for, see lookOf(), and for the one frame more that
        // it takes to undo what was done to those that it is not for any more.
        bool isActive() const override
        {
            if (!m_treated.empty()) {
                return true;
            }
            // not from m_looks: that is only kept up to date while this effect runs
            const auto windows = effects->stackingOrder();
            return std::any_of(windows.begin(), windows.end(), [](EffectWindow *window) {
                return !window->isDeleted() && lookOf(window).has_value();
            });
        }

        void prePaintScreen(ScreenPrePaintData &data) override
        {
            m_view = data.view;
            m_looks.clear(); // what the decorations say is read anew for every frame
            // Not left to prePaintWindow(), which is not called for a window that is
            // not painted now, one that is minimized say. Those would keep what
            // they have, and this effect would stay active for them.
            for (auto it = m_treated.begin(); it != m_treated.end();) {
                EffectWindow *window = *it++; // release() takes it out
                if (!applies(window)) {
                    release(window);
                }
            }
            effects->prePaintScreen(data);
        }

        void prePaintWindow(RenderView *view, EffectWindow *window, WindowPrePaintData &data) override
        {
            // A window that is translucent hides nothing below it from being
            // painted, see CornerBlur::prepare(), so only one that has to be is.
            // ROUNDEDCONTENT_FORCE_TRANSLUCENT=1 has all of them be, as this once did.
            static const bool forceTranslucent = qEnvironmentVariableIsSet("ROUNDEDCONTENT_FORCE_TRANSLUCENT");
            if (window->isDeleted()) {
                // closing animation: the window keeps what it had
                if (applies(window) && (m_cornerBlur.prepareClosing(window) || forceTranslucent)) {
                    data.setTranslucent();
                }
            } else if (const std::optional<Look> &look = lookOfCached(window)) {
                if (m_treated.insert(window).second) {
                    followSize(window);
                }
                // Corners that are painted over need not be cut off, see updateCornerFill()
                const bool covered = updateCornerFill(window, *look);
                round(window, covered ? 0 : look->radius);
                updateGapFill(window, *look);
                updateContentLines(window, *look);
                if (m_cornerBlur.prepare(window, *look) || forceTranslucent) {
                    data.setTranslucent();
                }
            } else {
                release(window);
            }
            Effect::prePaintWindow(view, window, data);
        }

        PaintResult paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) override
        {
            // Nothing of the window is painted yet, no blur behind it either.
            CornerPaint paint;
            if (applies(window)) {
                paint = m_cornerBlur.begin(m_view, renderTarget, viewport, window, window->isDeleted() ? std::nullopt : lookOfCached(window), mask, deviceRegion, data);
            }
            // The previous value comes back afterwards, as painting can nest.
            CornerPaint previous = std::exchange(m_cornerPaint, std::move(paint));
            const auto restore = qScopeGuard([this, &previous] {
                m_cornerPaint = std::move(previous);
            });
            return effects->paintWindow(renderTarget, viewport, window, mask, deviceRegion, data);
        }

        bool blocksDirectScanout() const override
        {
            return false;
        }

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsuggest-override" // which of them do depends on the headers
#ifdef __clang__
#pragma GCC diagnostic ignored "-Winconsistent-missing-override"
#endif
        // KWin has one of these two, and calls that one, see RunningKWin
        PaintResult drawWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            return draw(nullptr, renderTarget, viewport, window, mask, deviceRegion, data);
        }

        PaintResult drawWindow(RenderDevice *device, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            return draw(device, renderTarget, viewport, window, mask, deviceRegion, data);
        }

        // This is in master only, and nothing is to be done in it. KWin calls its own
        // one. It is here as a build with the headers of master would need that from 6.8
        // too, which then could not load it.
        void prePaintView(SceneView *, OutputFrame *)
        {
        }
#pragma GCC diagnostic pop

    private:
        // What KWin is to call, see RunningKWin. A function that takes the effect as its
        // first argument is called the same way as a member function of it.
        static RunningKWin::Functions functions()
        {
            using Self = RoundedContentEffect;
            const auto address = [](auto *function) {
                return reinterpret_cast<const void *>(function);
            };
            RunningKWin::Functions functions{};
            functions[RunningKWin::Reconfigure] = address(+[](Effect *effect, ReconfigureFlags flags) {
                static_cast<Self *>(effect)->Self::reconfigure(flags);
            });
            functions[RunningKWin::PrePaintScreen] = address(+[](Effect *effect, ScreenPrePaintData &data) {
                static_cast<Self *>(effect)->Self::prePaintScreen(data);
            });
            functions[RunningKWin::PrePaintWindow] = address(+[](Effect *effect, RenderView *view, EffectWindow *window, WindowPrePaintData &data) {
                static_cast<Self *>(effect)->Self::prePaintWindow(view, window, data);
            });
            functions[RunningKWin::PaintWindow] = address(+[](Effect *effect, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) {
                return static_cast<Self *>(effect)->Self::paintWindow(renderTarget, viewport, window, mask, deviceRegion, data);
            });
            if (RunningKWin::self().drawsOnDevice()) {
                functions[RunningKWin::DrawWindow] = address(+[](Effect *effect, RenderDevice *device, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) {
                    return static_cast<Self *>(effect)->draw(device, renderTarget, viewport, window, mask, deviceRegion, data);
                });
            } else {
                functions[RunningKWin::DrawWindow] = address(+[](Effect *effect, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) {
                    return static_cast<Self *>(effect)->draw(nullptr, renderTarget, viewport, window, mask, deviceRegion, data);
                });
            }
            functions[RunningKWin::IsActive] = address(+[](const Effect *effect) {
                return static_cast<const Self *>(effect)->Self::isActive();
            });
            functions[RunningKWin::RequestedEffectChainPosition] = address(+[](const Effect *effect) {
                return static_cast<const Self *>(effect)->Self::requestedEffectChainPosition();
            });
            functions[RunningKWin::BlocksDirectScanout] = address(+[](const Effect *effect) {
                return static_cast<const Self *>(effect)->Self::blocksDirectScanout();
            });
            return functions;
        }

        PaintResult draw(RenderDevice *device, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            // The blur effects come before this one in the chain: they are done
            if (m_cornerPaint.window == window && m_cornerPaint.target == GLFramebuffer::currentFramebuffer()) {
                m_cornerBlur.finish(m_cornerPaint, renderTarget, viewport, deviceRegion, data);
            }

            // Everything else this effect does to a window is done in the window's
            // own scene items, which is also what screenshots paint. What is left
            // is to have the screen show those the way they are meant to look.
            const RunningKWin &kwin = RunningKWin::self();
            if (!renderTarget.framebuffer() || m_partsOff.rim || !applies(window)) {
                return kwin.drawWindow(this, device, renderTarget, viewport, window, mask, deviceRegion, data);
            }
            // For all of the window, not only for its content: the title bar, the
            // fill and the content have to keep matching each other.
            const RenderTarget matched(renderTarget.framebuffer(), matchBlack(renderTarget.colorDescription(), window, data.brightness()));
            const std::optional<QColor> fill = opaqueFill(window, data);
            if (!fill) {
                return kwin.drawWindow(this, device, matched, viewport, window, mask, deviceRegion, data);
            }
            const WindowPaintData original(data); // painting may change it
            // the colour is taken now: what is called to draw the window is not this
            // effect's, and at() would throw, which ends KWin, if the fill was gone after it
            const QColor fillColor = *fill;
            const SeamlessEdge::EdgeParts edges = m_cornerFills.at(window).seamless;
            return drawThen(
                [&] {
                    return kwin.drawWindow(this, device, matched, viewport, window, mask, deviceRegion, data);
                },
                [&] {
                    m_seamlessEdge.finish(m_view, window, matched, viewport, deviceRegion, fillColor, edges, original, [&](const RenderTarget &target, const RenderViewport &part, const Region &region) {
                        WindowPaintData again(original);
                        (void)kwin.drawWindow(this, device, target, part, window, mask, region, again);
                    });
                });
        }

        // Draws, and then does what comes after that if drawing worked, which KWin
        // only tells from 6.8 on
        template<typename Draw, typename Then>
        static PaintResult drawThen(Draw draw, Then then)
        {
            if constexpr (std::is_void_v<std::invoke_result_t<Draw>>) {
                draw();
                then();
            } else {
                const auto drawn = draw();
                if (drawn) {
                    then();
                }
                return drawn;
            }
        }

        // Which of the things this effect does on top of rounding the content
        // are not to be done, for finding out which of them costs time: the
        // "Disable" entry in the "Effect-roundedcontent" group of kwinrc is a
        // list of
        //   corners  everything to do with blur: the corners it is cut at
        //   fill     the colour behind the corners of maximized windows
        //   lines    the shadow lines along the top and the bottom of the content
        //   rim      what keeps the edge of the content from showing against a title
        //            bar of the same colour, see matchBlack() and SeamlessEdge
        // and is read when KWin is told to reconfigure, so with
        //   kwriteconfig6 --file kwinrc --group Effect-roundedcontent --key Disable corners,fill
        //   qdbus6 org.kde.KWin /KWin reconfigure
        // there is no need to log in again.
        void readParts()
        {
            const KConfig config(effects->config()->name());
            QStringList off = config.group(QStringLiteral("Effect-roundedcontent")).readEntry("Disable", QString()).split(QLatin1Char(','), Qt::SkipEmptyParts);
            for (QString &name : off) {
                name = name.trimmed();
            }
            const auto has = [&off](const char *name) {
                return off.contains(QLatin1String(name), Qt::CaseInsensitive);
            };
            m_partsOff.fill = has("fill");
            m_partsOff.lines = has("lines");
            m_partsOff.rim = has("rim");
            m_cornerBlur.setEnabled(!has("corners"));
        }

        // Whether this effect is for the window. A closing one is told by what was done
        // to it: the decoration may not say any more how it looks, and the closing
        // animation shows the window as it was while it was there. Nothing is done to
        // any other window, and with no such window this effect does not run at all, see
        // isActive().
        bool applies(EffectWindow *window) const
        {
            return window->isDeleted() ? m_treated.contains(window) : lookOfCached(window).has_value();
        }

        // lookOf() reads eight properties of the decoration by their names, which
        // took about 2 microseconds, and it was asked for every window up to five
        // times in a frame. The decoration changes them between frames only.
        const std::optional<Look> &lookOfCached(EffectWindow *window) const
        {
            const auto [it, inserted] = m_looks.try_emplace(window);
            if (inserted) {
                it->second = lookOf(window);
            }
            return it->second;
        }

        // Rounds the content of a window that this effect is for
        static void round(EffectWindow *window, qreal radius)
        {
            if (SurfaceItem *item = window->windowItem()->surfaceItem()) {
                item->setBorderRadius(BorderRadius(radius));
            }
        }

        // Blur effects mark what they blur of a window with an item in it, and that tells
        // this effect where they do. The item is kept within the window, whose size it
        // looks at when the window's bounding rectangle has changed. But that can be before
        // the size does, as the decoration and the content are given theirs first. Then
        // the item stays as it was for the window as big as it was before: a window that
        // was maximized is taken to be blurred only where it was until then, and is not
        // repainted in the rest. So the item has to look when the size has changed, too.
        static void followSize(EffectWindow *window)
        {
            Item *container = window->windowItem()->windowContainer();
            connect(container, &Item::sizeChanged, container, &Item::boundingRectChanged);
            Q_EMIT container->boundingRectChanged();
        }

        // Undoes everything that was done to a window, once this effect is not for
        // it any more. A window that nothing was done to is not touched: whatever
        // corners its content has then are not this effect's to take away.
        void release(EffectWindow *window)
        {
            if (m_treated.erase(window) == 0) {
                return;
            }
            const Item *container = window->windowItem()->windowContainer();
            disconnect(container, &Item::sizeChanged, container, &Item::boundingRectChanged);
            if (SurfaceItem *item = window->windowItem()->surfaceItem()) {
                item->setBorderRadius(BorderRadius());
            }
            m_cornerFills.erase(window);
            m_gapFills.erase(window);
            m_contentLines.erase(window);
            m_cornerBlur.forget(window);
            m_seamlessEdge.forget(window);
        }

        // Scene items that colour in the four corners of a maximised window. The
        // decoration cannot do that itself: KWin has it paint around the content, and
        // these are within it.
        //
        // Where the title bar and the content are opaque they lie on top of the content
        // and hide its corners, which looks just the same as cutting them off and is a lot
        // cheaper: the content is left square and opaque, so KWin does not have to run
        // its rounded corner shader and blend for all of it, and there is no edge that
        // SeamlessEdge has to look at again. Otherwise they sit behind the client surface,
        // and only show where its border radius has cut it away.
        struct CornerFill {
            std::array<std::unique_ptr<ImageItem>, 4> items;
            SurfaceItem *surface = nullptr;
            QRectF geometry;
            qreal scale = 0;
            int radius = 0;
            qreal opacity = 1; // the window's, see cornerImage()
            QColor color;      // what the decoration says, see Look
            std::array<QByteArray, 4> content; // how opaque the content is there, see ContentAlpha
            bool covers = false; // on top of the content, not behind it
            SeamlessEdge::EdgeParts seamless{}; // where SeamlessEdge has something to look at
        };

        // The same corner for on top of the content: as much of every pixel as KWin's
        // rounded corner shader would take away from the content.
        static QImage cornerCover(int radius, bool left, bool top, QRgb pixel)
        {
            QImage image(radius, radius, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < radius; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < radius; ++x) {
                    const qreal dx = x + 0.5 - (left ? radius : 0);
                    const qreal dy = y + 0.5 - (top ? radius : 0);
                    const qreal length = std::hypot(dx, dy);
                    const qreal width = (std::abs(dx) + std::abs(dy)) / length;
                    const qreal share = std::clamp(0.5 + (length - radius) / width, 0.0, 1.0);
                    line[x] = qRgba(qRound(qRed(pixel) * share), qRound(qGreen(pixel) * share), qRound(qBlue(pixel) * share), qRound(qAlpha(pixel) * share));
                }
            }
            return image;
        }

        // The fill for one corner: the pixels that the surface's border radius
        // cuts into, in the title bar's own colour and opacity.
        //
        // Opaque content hides the fill where it is over it. Translucent content does
        // not: a pixel that has both is less transparent than those around it, and that
        // is a line along the curve. There the fill gets only as much of each pixel as
        // the content leaves of it, so that the pixel is shared between the two as if
        // each was painted onto the background by itself.
        //
        // Content is translucent where the application draws it so, which `content` says
        // for every pixel if there is any such, see ContentAlpha. And all of it is when
        // `opacity`, the window's own, is reduced, which scrolling on the title bar does:
        // KWin applies that to the fill and to the content separately.
        static QImage cornerImage(int radius, bool left, bool top, QRgb pixel, qreal opacity, const QByteArray &content)
        {
            QImage image(radius, radius, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);
            for (int y = 0; y < radius; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                for (int x = 0; x < radius; ++x) {
                    const qreal dx = x + 0.5 - (left ? radius : 0);
                    const qreal dy = y + 0.5 - (top ? radius : 0);
                    const qreal length = std::hypot(dx, dy);
                    // Same test as KWin's rounded corner shader: skip pixels
                    // that the surface still covers completely, a pixel in from
                    // its edge. The renderer puts the surface on the pixel grid
                    // by itself, and where its edge lands half a pixel off from
                    // here, a pixel that it covers only in part and that has
                    // nothing behind it shows the background along the curve, a
                    // rim around the corner. Behind the content it is hidden.
                    const qreal width = (std::abs(dx) + std::abs(dy)) / length;
                    const qreal contentOpacity = content.isEmpty() ? opacity : opacity * uchar(content[y * radius + x]) / 255.0;
                    if (contentOpacity < 1) {
                        // With the content painted over it, this much of the fill
                        // makes up for what the content does not cover, and no more
                        const qreal uncovered = std::clamp(0.5 + (length - radius) / width, 0.0, 1.0);
                        const qreal share = uncovered / (1.0 - (1.0 - uncovered) * contentOpacity);
                        line[x] = qRgba(qRound(qRed(pixel) * share), qRound(qGreen(pixel) * share), qRound(qBlue(pixel) * share), qRound(qAlpha(pixel) * share));
                        continue;
                    }
                    if (0.5 + (length - (radius - 1.0)) / width <= 0.001) {
                        continue;
                    }
                    line[x] = pixel;
                }
            }
            return image;
        }

        // Returns whether they hide the corners of the content, which then has to stay square
        bool updateCornerFill(EffectWindow *window, const Look &look)
        {
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            const qreal scale = window->screen()->scale();
            const int radius = surface && look.maximized && !m_partsOff.fill ? qRound(look.radius * scale) : 0;
            if (radius <= 0) {
                m_cornerFills.erase(window);
                return false;
            }

            CornerFill &fill = m_cornerFills[window];
            const QRectF geometry(surface->position(), surface->size());
            const qreal opacity = window->opacity();

            // Snap to physical pixels the same way the renderer snaps the surface.
            const QPoint origin(qRound(geometry.x() * scale), qRound(geometry.y() * scale));
            const QSize size(qRound(geometry.width() * scale), qRound(geometry.height() * scale));
            if (size.width() < 2 * radius || size.height() < 2 * radius) {
                m_cornerFills.erase(window); // no room for them
                return false;
            }
            std::array<QRect, 4> squares; // relative to the content
            std::array<QByteArray, 4> content;
            const ContentAlpha contentAlpha(window, surface, look.fill);
            for (int i = 0; i < 4; ++i) {
                squares[i] = QRect(i % 2 == 0 ? 0 : size.width() - radius, i < 2 ? 0 : size.height() - radius, radius, radius);
                content[i] = contentAlpha.corner(squares[i], size);
            }

            const bool covers = opacity == 1 && look.fill.alpha() == 255 && std::all_of(content.begin(), content.end(), [](const QByteArray &alphas) {
                return alphas.isEmpty(); // opaque
            });
            if (!covers && look.fill.alpha() == 255) {
                // the pixels of a side can change without those of the corners
                const std::array<bool, 4> sides = contentAlpha.opaqueSides();
                for (int i = 0; i < 4; ++i) {
                    fill.seamless[i] = content[i].isEmpty();
                    fill.seamless[4 + i] = sides[i];
                }
            }
            const bool newColor = fill.color != look.fill;
            const bool newContent = fill.content != content;
            if (!newColor && !newContent && fill.surface == surface && fill.geometry == geometry && fill.scale == scale && fill.radius == radius && fill.opacity == opacity && fill.covers == covers) {
                return covers;
            }
            const bool restack = fill.surface != surface || fill.covers != covers;
            fill.covers = covers;
            fill.surface = surface;
            fill.geometry = geometry;
            fill.scale = scale;
            fill.radius = radius;
            fill.opacity = opacity;
            fill.color = look.fill;
            fill.content = content;

            static const bool debug = qEnvironmentVariableIsSet("ROUNDEDCONTENT_DEBUG");
            if (debug && (newColor || newContent)) {
                // Said when it changes only, so the fade of an active window
                // shows as a run of lines. The alpha of the content is that of the
                // pixel in the middle of each curve.
                QStringList alphas;
                const int in = int(radius * (1 - M_SQRT1_2));
                for (int i = 0; i < 4; ++i) {
                    const int x = i % 2 == 0 ? in : radius - 1 - in;
                    const int y = i < 2 ? in : radius - 1 - in;
                    alphas << (content[i].isEmpty() ? QStringLiteral("opaque") : QString::number(uchar(content[i][y * radius + x])));
                }
                qWarning().noquote() << "roundedcontent:" << window->caption() << "corner fill is" << look.fill.name(QColor::HexArgb) << "(#aarrggbb), the content over it has alpha"
                                     << alphas.join(QStringLiteral(", "));
            }

            const QRgb pixel = paintedPixel(look.fill);
            for (int i = 0; i < 4; ++i) {
                const bool left = i % 2 == 0;
                const bool top = i < 2;
                const QPoint corner = origin + squares[i].topLeft();
                const QImage image = covers ? cornerCover(radius, left, top, pixel) : cornerImage(radius, left, top, pixel, opacity, content[i]);
                const QPointF position = QPointF(corner) / scale;
                const QSizeF itemSize = QSizeF(radius, radius) / scale;

                // A sibling of the surface item, never its child: KWin assumes
                // that all children of a surface item are surface items.
                std::unique_ptr<ImageItem> &item = fill.items[i];
                if (!item || restack) {
                    if (!item) {
                        item = std::make_unique<ImageItem>(surface->parentItem());
                    }
                    if (covers) {
                        item->stackAfter(surface);
                    } else {
                        item->stackBefore(surface);
                    }
                }
                if (item->position() != position || item->size() != itemSize || item->image() != image) {
                    item->setPosition(position);
                    item->setSize(itemSize);
                    item->setImage(image);
                }
            }
            return covers;
        }

        // The opaque fill that the content is rounded against, on a window that is
        // painted the way it is: not moved, scaled or faded by anything. Nothing otherwise,
        // nor where it covers the content, which is not rounded then.
        std::optional<QColor> opaqueFill(EffectWindow *window, const WindowPaintData &data) const
        {
            const auto fill = m_cornerFills.find(window);
            if (fill != m_cornerFills.end() && !fill->second.covers && fill->second.color.alpha() == 255
                && window->opacity() == 1 && data.opacity() == 1 && data.rotationAngle() == 0
                && data.xScale() == 1 && data.yScale() == 1 && data.xTranslation() == 0 && data.yTranslation() == 0) {
                return fill->second.color;
            }
            return std::nullopt;
        }

        // Items behind the content that fill what the content leaves of the
        // contents rect, in the colour of the decoration around it.
        //
        // The decoration paints its borders around the contents rect and nothing
        // in it, and the content is what the application last drew. They do not
        // always agree: Darkly's borders are other ones for a maximized window,
        // and they change when KWin applies the maximized state, while the
        // application still has the buffer it drew for the borders before. Until
        // it has drawn one for the new borders, a frame or two, the content is
        // smaller than the room it has, and there was a gap between it and the
        // decoration that showed what is behind the window. An application that
        // keeps to sizes of its own, a terminal that sizes to its character cells
        // say, leaves one for good. Here the gap looks like the decoration.
        struct GapFill {
            std::array<std::unique_ptr<ImageItem>, 4> items; // top, bottom, left, right
            SurfaceItem *surface = nullptr;
            QColor color;  // what `image` was made for
            QImage image;  // a single pixel of it, as QPainter paints it
        };

        void updateGapFill(EffectWindow *window, const Look &look)
        {
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            if (!surface || m_partsOff.fill) {
                m_gapFills.erase(window);
                return;
            }
            const qreal scale = window->screen()->scale();
            // Both relative to the frame: the surface item is placed in the window
            // container, which lies at the frame's top left.
            QPointF offset;
            for (Item *item = surface->parentItem(); item && item != window->windowItem()->windowContainer(); item = item->parentItem()) {
                offset += item->position();
            }
            const RectF content(surface->position() + offset, surface->size());
            const RectF room = window->contentsRect();

            // What the content leaves of the room, in physical pixels and out to
            // whole ones, reaching a pixel under the content so that nothing is
            // left between them however the renderer rounds. The content is
            // painted over it.
            const auto device = [scale](qreal logical) {
                return logical * scale;
            };
            qreal roomLeft = device(room.left()), roomTop = device(room.top()), roomRight = device(room.right()), roomBottom = device(room.bottom());
            qreal left = device(content.left()), top = device(content.top()), right = device(content.right()), bottom = device(content.bottom());
            qreal under = 1;
            if (!look.maximized || window->opacity() < 1 || look.fill.alpha() < 255 || ContentAlpha(window, surface, look.fill).seeThroughAtEdges()) {
                // There that pixel would show: through content that is translucent, or that
                // of a window that is faded, see cornerImage(), and where a corner of the
                // content is cut off, as a line with nothing around it, or twice as dark as
                // the corner's own fill if that is translucent. So here they only meet, on
                // the pixels that the renderer rounds to.
                under = 0;
                roomLeft = std::round(roomLeft);
                roomTop = std::round(roomTop);
                roomRight = std::round(roomRight);
                roomBottom = std::round(roomBottom);
                left = std::round(left);
                top = std::round(top);
                // not the size of `content`, which is worked out from its edges: that can be
                // a hair too small, and then it is rounded to the pixel before
                right = left + std::round(device(surface->size().width()));
                bottom = top + std::round(device(surface->size().height()));
            }
            constexpr qreal slack = 0.25; // what the content may be off by and leave nothing to see
            std::array<QRectF, 4> gaps;
            if (top - roomTop > slack) {
                gaps[0] = QRectF(QPointF(std::floor(roomLeft), std::floor(roomTop)), QPointF(std::ceil(roomRight), std::ceil(top) + under));
            }
            if (roomBottom - bottom > slack) {
                gaps[1] = QRectF(QPointF(std::floor(roomLeft), std::floor(bottom) - under), QPointF(std::ceil(roomRight), std::ceil(roomBottom)));
            }
            const qreal middleTop = std::floor(std::max(top, roomTop)), middleBottom = std::ceil(std::min(bottom, roomBottom));
            if (left - roomLeft > slack && middleBottom > middleTop) {
                gaps[2] = QRectF(QPointF(std::floor(roomLeft), middleTop), QPointF(std::ceil(left) + under, middleBottom));
            }
            if (roomRight - right > slack && middleBottom > middleTop) {
                gaps[3] = QRectF(QPointF(std::floor(right) - under, middleTop), QPointF(std::ceil(roomRight), middleBottom));
            }
            const bool any = std::any_of(gaps.begin(), gaps.end(), [](const QRectF &gap) {
                return !gap.isEmpty();
            });

            const auto it = m_gapFills.find(window);
            if (!any) {
                if (it != m_gapFills.end()) {
                    for (std::unique_ptr<ImageItem> &item : it->second.items) {
                        if (item) {
                            item->setVisible(false);
                        }
                    }
                }
                return;
            }

            GapFill &fill = m_gapFills[window];
            // Made only when the colour changes: QPainter was set up for it in every frame,
            // for as long as the content leaves a gap, which a terminal can do for good
            if (fill.image.isNull() || fill.color != look.fill) {
                fill.image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
                *reinterpret_cast<QRgb *>(fill.image.scanLine(0)) = paintedPixel(look.fill);
                fill.color = look.fill;
            }
            const QImage &image = fill.image;

            const bool newSurface = fill.surface != surface;
            fill.surface = surface;
            for (int i = 0; i < 4; ++i) {
                std::unique_ptr<ImageItem> &item = fill.items[i];
                if (gaps[i].isEmpty()) {
                    if (item) {
                        item->setVisible(false);
                    }
                    continue;
                }
                // A sibling of the surface item, as the corner fill's are
                if (!item || newSurface) {
                    if (!item) {
                        item = std::make_unique<ImageItem>(surface->parentItem());
                    }
                    item->stackBefore(surface);
                }
                const QPointF position = gaps[i].topLeft() / scale - offset;
                const QSizeF size = gaps[i].size() / scale;
                if (item->position() != position || item->size() != size) {
                    item->setPosition(position);
                    item->setSize(size);
                }
                if (item->image() != image) {
                    item->setImage(image);
                }
                item->setVisible(true);
            }
        }

        // Lines along the top and the bottom edge of the content, like the one that
        // Darkly has along the bottom edge of its floating title bar: just inside
        // the edge, following the rounded corners until they run out at the sides,
        // in the colours that it says, as it does whether there are any. The one at the
        // top looks like the title bar's highlight if that has one.
        //
        // Darkly cannot paint them itself. KWin only has a decoration paint the
        // borders around the content, and puts them behind it. So these are items
        // in front of the content, which screenshots have as well.
        struct ContentLines {
            // Of the line at the top its left end, its right end and what is
            // between them, then the same of the one at the bottom
            std::array<std::unique_ptr<ImageItem>, 6> items;
            SurfaceItem *surface = nullptr;
            QRectF geometry;
            int radius = 0;
            qreal scale = 0;
            QColor color;
            QColor topColor;
        };

        // One end of a line: a corner of the content, in physical pixels. Made the
        // way Darkly makes its own line, as what is left of a rounded rectangle
        // once the same one, moved by the thickness of the line, is taken out.
        static QImage contentLineEnd(int radius, int thickness, bool left, bool top, const QColor &color)
        {
            const QSize size(radius, radius + thickness);
            QImage image(size, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::transparent);

            // a content twice as big as the image, which shows a quarter of it
            const QRectF content(left ? 0 : -size.width(), top ? 0 : -size.height(), 2 * size.width(), 2 * size.height());
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(color);
            painter.drawRoundedRect(content, radius, radius);
            painter.setBrush(Qt::black);
            painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            painter.drawRoundedRect(content.translated(0, top ? thickness : -thickness), radius, radius);
            painter.end();
            return image;
        }

        void updateContentLines(EffectWindow *window, const Look &look)
        {
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            if (!surface || m_partsOff.lines || !look.line.isValid()) {
                m_contentLines.erase(window);
                return;
            }

            // Snapped to physical pixels the same way the renderer snaps the surface
            const qreal scale = window->screen()->scale();
            const QRectF geometry(surface->position(), surface->size());
            const QPoint origin(qRound(geometry.x() * scale), qRound(geometry.y() * scale));
            const QSize size(qRound(geometry.width() * scale), qRound(geometry.height() * scale));
            const int radius = qRound(surface->borderRadius().topLeft() * scale);
            const int thickness = std::max(qRound(scale), 1); // a logical pixel, but never a blurred one
            if (size.width() <= 2 * radius || size.height() < 2 * (radius + thickness)) {
                m_contentLines.erase(window); // no room for them
                return;
            }

            ContentLines &lines = m_contentLines[window];
            const bool newSurface = lines.surface != surface;
            const bool newShape = !lines.items[2] || lines.radius != radius || lines.scale != scale || lines.color != look.line || lines.topColor != look.topLine;
            if (!newSurface && !newShape && lines.geometry == geometry) {
                return;
            }
            lines.surface = surface;
            lines.geometry = geometry;
            lines.radius = radius;
            lines.scale = scale;
            lines.color = look.line;
            lines.topColor = look.topLine;

            for (int i = 0; i < 6; ++i) {
                const bool top = i < 3;
                const int part = i % 3; // left end, right end, between them
                const QColor &color = top ? look.topLine : look.line;
                std::unique_ptr<ImageItem> &item = lines.items[i];
                if (part < 2 && radius == 0) {
                    // the corners are square, the line goes all the way
                    item.reset();
                    continue;
                }
                const QSize partSize = part < 2 ? QSize(radius, radius + thickness) : QSize(size.width() - 2 * radius, thickness);
                const int x = part == 0 ? 0 : part == 1 ? size.width() - radius : radius;
                const int y = top ? 0 : size.height() - partSize.height();

                // A sibling of the surface item, as the corner fill's are, but in
                // front of it
                const bool created = !item;
                if (created) {
                    item = std::make_unique<ImageItem>(surface->parentItem());
                }
                if (created || newSurface) {
                    item->stackAfter(surface);
                }
                item->setPosition(QPointF(origin + QPoint(x, y)) / scale);
                item->setSize(QSizeF(partSize) / scale);
                if (created || newShape) {
                    if (part < 2) {
                        item->setImage(contentLineEnd(radius, thickness, part == 0, top, color));
                    } else {
                        QImage image(1, 1, QImage::Format_ARGB32_Premultiplied);
                        image.fill(color);
                        item->setImage(image);
                    }
                }
            }
        }

        // The windows that something was done to and not undone yet, see release()
        std::set<EffectWindow *> m_treated;
        mutable std::map<EffectWindow *, std::optional<Look>> m_looks; // see lookOfCached()
        struct {
            bool fill = false;
            bool lines = false;
            bool rim = false;
        } m_partsOff;
        std::map<EffectWindow *, CornerFill> m_cornerFills;
        std::map<EffectWindow *, GapFill> m_gapFills;
        std::map<EffectWindow *, ContentLines> m_contentLines;
        CornerBlur m_cornerBlur;
        SeamlessEdge m_seamlessEdge;
        CornerPaint m_cornerPaint;
        RenderView *m_view = nullptr;
    };

    // Not if KWin has changed too much for it, see RunningKWin
    static bool isSupported()
    {
        const QByteArray &problem = RunningKWin::self().problem();
        if (!problem.isEmpty()) {
            qWarning() << "roundedcontent: this version of KWin is not one that it can work with, it differs in" << problem.constData();
        }
        return problem.isEmpty();
    }

    KWIN_EFFECT_FACTORY_SUPPORTED(RoundedContentEffect, "metadata.json", return KWin::isSupported();)

}

#include "floatingTitlebar.moc"
