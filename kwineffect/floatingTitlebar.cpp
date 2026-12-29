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
#include <scene/surfaceitem.h>
#include <scene/windowitem.h>
#include <wayland/surface.h>
#include <window.h>

#include <KConfig>
#include <KConfigGroup>

#include <QColor>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QMatrix4x4>
#include <QMetaMethod>
#include <QPainter>
#include <QPalette>
#include <QPointer>
#include <QScopeGuard>
#include <QScopedValueRollback>
#include <QScreen>
#include <QSignalBlocker>
#include <QStandardPaths>
#include <QTimer>
#include <QVarLengthArray>
#include <QVector2D>
#include <QVector4D>

#include <algorithm>
#include <array>
#include <cmath>
#include <compare>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <span>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include <dlfcn.h>
#include <epoxy/gl.h>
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
    //  - EglContext is a QObject from 6.8.4 on, which comes first in it and moves all else.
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
    // EffectLoader there.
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

        // EglContext::shared_from_this(), which is inline: it goes by where that part of an
        // EglContext was in the headers. One built with 6.8.3 took what QObject keeps about
        // the context for it in 6.8.4, counted up the pointer in there, and used what it had got
        // when a window was closed, which could end KWin.
        std::shared_ptr<EglContext> share(EglContext *context) const
        {
            using Shared = std::enable_shared_from_this<EglContext>;
            void *shared = reinterpret_cast<char *>(context) + (m_contextIsObject ? sizeof(QObject) : 0);
            return static_cast<Shared *>(shared)->shared_from_this();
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
            m_contextIsObject = dlsym(RTLD_DEFAULT, "_ZN4KWin10EglContext16staticMetaObjectE");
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
        bool m_contextIsObject = false; // see share()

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
                m_context = RunningKWin::self().share(EglContext::currentContext());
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
    // and its context must not be held on to then. What was made ahead of the first view is
    // kept for that.
    template<typename Tools>
    class PerContext
    {
    public:
        // Those of the current context, while `view` is painted, or before any is
        Tools &get(RenderView *view)
        {
            EglContext *context = EglContext::currentContext();
            if (!m_last || m_lastContext != context || m_lastView != view) {
                m_last = &m_entries[context];
                m_lastContext = context;
                m_lastView = view;
                m_last->context.enter();
                if (view) {
                    m_last->views.insert(view);
                }
            }
            return m_last->tools;
        }

        // Calls `function` with those of every context, each time with that context made the
        // current one
        template<typename Function>
        void forEach(Function function)
        {
            EglContext *previous = EglContext::currentContext();
            bool changed = false;
            for (auto &[context, entry] : m_entries) {
                // also if it was: a context of Qt's own can be in its place, which KWin only finds
                // out then
                if (context->makeCurrent()) {
                    function(entry.tools);
                }
                changed = changed || context != previous;
            }
            if (previous && changed) {
                (void)previous->makeCurrent();
            }
        }

        void forgetView(RenderView *view)
        {
            m_last = nullptr;
            for (auto it = m_entries.begin(); it != m_entries.end();) {
                const bool painted = it->second.views.erase(view) > 0;
                it = painted && it->second.views.empty() ? m_entries.erase(it) : std::next(it);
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
        Entry *m_last = nullptr; // the one asked for last, which is nearly always the next one too
        EglContext *m_lastContext = nullptr;
        RenderView *m_lastView = nullptr;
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
    // other decoration, or with Darkly's title bar when it is not floating. A window that is
    // fullscreen has no decoration. Whether it is fullscreen is not asked for, as KWin says that
    // it is not any more only after the decoration is back and everything has its new place.
    static std::optional<Look> lookOf(EffectWindow *window)
    {
        const KDecoration3::Decoration *decoration = window->decoration();
        if (!decoration || !(window->isNormalWindow() || window->isDialog()) || !window->screen()) {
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
        // corners are opaque too.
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
    static std::shared_ptr<ColorDescription> matchBlack(const std::shared_ptr<ColorDescription> &screen, const SurfaceItem *content, qreal brightness)
    {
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

    // What matchBlack() comes to for a window. That takes a few microseconds to work out, and nearly
    // always it is what it was in the last frame.
    class MatchedBlack
    {
    public:
        // `lookAgain` if the content may have changed since the last time
        const std::shared_ptr<ColorDescription> &get(const std::shared_ptr<ColorDescription> &screen, EffectWindow *window, qreal brightness, bool lookAgain)
        {
            if (lookAgain || !m_content) {
                SurfaceItem *content = window->windowItem()->surfaceItem();
                if (!content) {
                    return screen;
                }
                const qreal radius = content->borderRadius().topLeft();
                const SurfaceItem *seen = opaqueSurfaceAt(content, QPointF(radius, radius));
                m_content = seen ? seen : content;
            }
            if (m_screen != screen || m_colors != m_content->colorDescription() || m_intent != m_content->renderingIntent() || m_brightness != brightness) {
                m_screen = screen;
                m_colors = m_content->colorDescription();
                m_intent = m_content->renderingIntent();
                m_brightness = brightness;
                m_matched = matchBlack(screen, m_content, brightness);
            }
            return m_matched;
        }

    private:
        QPointer<const SurfaceItem> m_content; // what the corners are cut off
        // What `m_matched` was worked out from. These are never changed, only replaced.
        std::shared_ptr<ColorDescription> m_screen;
        std::shared_ptr<ColorDescription> m_colors;
        RenderingIntent m_intent = RenderingIntent::Perceptual;
        qreal m_brightness = 1;
        std::shared_ptr<ColorDescription> m_matched;
    };

    // -------------------------------------------------------------------------
    // Knowing when something has changed
    //
    // Everything that this effect adds to a window is worked out from its decoration, its content
    // and what a blur effect does with it, and hardly any of that changes from one frame to
    // the next. To ask for all of it anew for every window in every frame took ten times as long as
    // to paint: a decoration alone is asked for eight properties, by their names. So for what
    // takes long to ask for there is a Watch, which hears of it, and what is at hand is
    // compared with what it was, see Basis.
    // -------------------------------------------------------------------------

    // What all of them tell the effect: that there is a stale one, and to see to it soon
    struct Changes {
        bool any = false;
        QTimer soon; // is up as soon as KWin has nothing else to do, see RoundedContentEffect::catchUp()

        void tell()
        {
            any = true;
            if (!soon.isActive() || soon.interval() > 0) {
                soon.start(0);
            }
        }
    };

    // Listens to a signal of one of KWin's objects, by its name alone, and returns whether there is
    // one. With the address of the function in here instead, a KWin in which it has changed in any
    // way, as in what it says along with it, could not even load this effect.
    static bool listen(const QObject *sender, QByteArrayView signal, const QObject *receiver, const char *slot)
    {
        const QMetaObject *type = sender->metaObject();
        for (int i = type->methodCount() - 1; i >= 0; --i) {
            const QMetaMethod method = type->method(i);
            if (method.methodType() == QMetaMethod::Signal && method.nameView() == signal) {
                const QMetaObject *own = receiver->metaObject();
                QObject::connect(sender, method, receiver, own->method(own->indexOfSlot(slot)), Qt::UniqueConnection);
                return true;
            }
        }
        return false;
    }

    // What is at hand of the things that all else is worked out from. Where the window is
    // makes no difference: everything is placed within it.
    struct Basis {
        const KDecoration3::Decoration *decoration = nullptr;
        const SurfaceItem *surface = nullptr;
        QPointF position; // of the surface
        QSizeF size;
        QSizeF frame;
        RectF contents;
        qreal scale = 0;
        qreal opacity = 1;

        static Basis of(EffectWindow *window)
        {
            Basis basis;
            basis.decoration = window->decoration();
            basis.surface = window->windowItem()->surfaceItem();
            if (basis.surface) {
                basis.position = basis.surface->position();
                basis.size = basis.surface->size();
            }
            basis.frame = window->frameGeometry().size();
            basis.contents = window->contentsRect();
            const LogicalOutput *screen = window->screen();
            basis.scale = screen ? screen->scale() : 0;
            basis.opacity = window->opacity();
            return basis;
        }

        bool operator==(const Basis &other) const = default;
    };

    class Watch : public QObject
    {
        Q_OBJECT

    public:
        Watch(EffectWindow *window, Changes &changes)
            : m_window(window)
            , m_changes(changes)
        {
            hear(window, "windowOpacityChanged", "changed()");
            hear(window, "windowFrameGeometryChanged", "moved()");
            hear(window, "windowDamaged", "damaged()");
            hear(window->windowItem(), "childAdded", "changed()");
            hear(window->windowItem(), "childRemoved", "changed()");
            changed();
        }

        bool stale = false;  // the window may have to look other than it does
        bool painted = true; // something in the window has been painted anew
        bool quiet = false;  // while this effect changes something itself
        bool deaf = false;   // KWin does not say all of it, so it has to be looked at in every frame
        Basis basis;         // what it was when this effect last saw to the window

        // Listens to the decoration and to the surface that the window has now
        void follow()
        {
            if (KDecoration3::Decoration *decoration = m_window->decoration(); m_decoration != decoration) {
                if (m_decoration) {
                    m_decoration->removeEventFilter(this);
                    disconnect(m_decoration, nullptr, this, nullptr);
                }
                // anew, so that this is told after the new decoration, which then has it all in its
                // properties
                disconnect(m_window->window(), nullptr, this, nullptr);
                hear(m_window->window(), "clientGeometryChanged", "reshaped()");
                m_decoration = decoration;
                if (decoration) {
                    decoration->installEventFilter(this); // for its properties, see lookOf()
                    connect(decoration, &KDecoration3::Decoration::blurRegionChanged, this, &Watch::changed);
                    connect(decoration, &KDecoration3::Decoration::opaqueChanged, this, &Watch::changed);
                }
            }
            if (SurfaceInterface *surface = m_window->surface(); m_surface != surface) {
                if (m_surface) {
                    disconnect(m_surface, nullptr, this, nullptr);
                }
                m_surface = surface;
                if (surface) {
                    hear(surface, "opaqueChanged", "changed()");
                    hear(surface, "blurChanged", "changed()");
                }
            }
            if (SurfaceItem *content = m_window->windowItem()->surfaceItem(); m_content != content) {
                if (m_content) {
                    disconnect(m_content, nullptr, this, nullptr);
                }
                m_content = content;
                if (content) {
                    follow(content);
                }
            }
        }

        // The same for something in the window that is placed there
        void follow(const Item *item)
        {
            hear(item, "positionChanged", "changed()");
            hear(item, "sizeChanged", "changed()");
        }

        bool eventFilter(QObject *, QEvent *event) override
        {
            // but for the one that this effect sets itself, see CornerBlur::tellDecoration()
            if (event->type() == QEvent::DynamicPropertyChange && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() != "darklyBordersBlurred") {
                changed();
            }
            return false;
        }

    public Q_SLOTS:
        void changed()
        {
            if (!quiet) {
                stale = true;
                m_changes.tell();
            }
        }

        void damaged()
        {
            painted = true;
        }

        void moved()
        {
            if (!(basis == Basis::of(m_window))) {
                changed();
            }
        }

        // The content has another size or another place in the window. That does not wait, unless
        // it still is what an X11 application had painted for a bigger window: then there is more
        // to come.
        void reshaped()
        {
            const Basis now = Basis::of(m_window);
            if (!(basis == now)) {
                changed();
                if (now.size.width() <= now.contents.width() + 1 && now.size.height() <= now.contents.height() + 1) {
                    Q_EMIT urgent();
                }
            }
        }

    Q_SIGNALS:
        void urgent();

    private:
        void hear(const QObject *sender, const char *signal, const char *slot)
        {
            deaf = !listen(sender, signal, this, slot) || deaf;
        }

        EffectWindow *const m_window;
        Changes &m_changes;
        QPointer<KDecoration3::Decoration> m_decoration;
        QPointer<SurfaceInterface> m_surface;
        QPointer<SurfaceItem> m_content;
    };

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
    //    their title bar coloured fill matches what is next to it. They carry on the
    //    pixels the blur effect made there: in the title bar right above them or in the
    //    bottom border right below them, and in the border at the side. That needs
    //    nothing of what is behind the window but what can be seen anyway, so the window
    //    is never taken as translucent for it. That would give up occlusion culling: every
    //    window below it would be painted, and blurred, whether it can be seen or not.
    //    Corners that the effect blurs anyway are left alone: those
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
    // from what is behind that. That gives them different colours where they meet, so those at
    // the sides go smoothly into the title bar, and into the border below. Other blur effects
    // are left to do the borders on their own, in one with the title bar, and so is KWin's
    // where the application has it blur the content as well.
    //
    // What is made for a maximized window is kept, see Kept: the blur is made anew only when
    // something changes behind it, and all other frames just put it onto the screen again.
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
    // KWin gives shaders to drivers that know no more than OpenGL ES 2.0 as well, and rewrites them
    // for that. So these keep to what its own shaders are made of: "in" and "out" come first in
    // their line, which is where KWin looks for them, and there is nothing that came later, such as
    // textureSize(), "flat" or gl_VertexID.
    //
    // Both of them take a rectangle as points of eight numbers, as much as KWin's vertex buffer has
    // room for. The first two say where the point goes, in OpenGL's own coordinates, and the second
    // half of each shader knows what the other six are.
    static const QByteArray kVertex = QByteArrayLiteral(R"glsl(
#version 140

in vec4 position;
in vec4 texcoord;

out vec4 position0;
out vec4 texcoord0;

void main()
{
    position0 = position;
    texcoord0 = texcoord;
    gl_Position = vec4(position.xy, 0.0, 1.0);
}
    )glsl");

    // Paints a part of one texture into another, see Steps: as it is, or as one of the two halves
    // of the dual Kawase blur, with the sample pattern of KWin's and with what KWin does to the
    // colours at the very end. It takes all of the samples in any case, and there is nothing to
    // decide: that is half as much to compile, and as nothing but thin borders is painted with it,
    // a few samples make no difference.
    static const QByteArray kStepFragment = QByteArrayLiteral(R"glsl(
#version 140

uniform sampler2D sampler;
uniform vec2 reach; // how far, in both directions
uniform vec4 weights; // of the middle, of each of the corners around it, and of the sides, which are twice as far out
uniform mat4 colorMatrix;
uniform vec2 grain; // how strong it is, and how big

in vec4 position0; // where in the texture, in the last two
in vec4 texcoord0; // the part of the texture that is not to be left

out vec4 fragColor;

// What GL_CLAMP_TO_EDGE does, for that part of the texture
vec4 at(float x, float y)
{
    return texture(sampler, clamp(position0.zw + reach * vec2(x, y), texcoord0.xy, texcoord0.zw));
}

void main()
{
    vec4 color = at(0.0, 0.0) * weights.x;
    color += (at(-1.0, -1.0) + at(1.0, -1.0) + at(-1.0, 1.0) + at(1.0, 1.0)) * weights.y;
    color += (at(-2.0, 0.0) + at(2.0, 0.0) + at(0.0, -2.0) + at(0.0, 2.0)) * weights.z;
    color = color * colorMatrix;
    float random = fract(sin(dot(floor(gl_FragCoord.xy / grain.y), vec2(12.9898, 78.233))) * 43758.5453);
    fragColor = vec4(color.rgb + floor(random * grain.x) / 255.0, color.a);
}
    )glsl");

    // Paints parts of a texture onto the screen, outside of a curve, see Patches.
    static const QByteArray kPatchFragment = QByteArrayLiteral(R"glsl(
#version 140

uniform sampler2D sampler;
uniform vec4 meeting; // how strong the blur is, how far from its end a border at the side turns into what it meets there, and see below

in vec4 position0; // how far out from the centre of the curve, in pixels, in the last two
in vec4 texcoord0; // where in the texture, the radius of the curve, and twice the Patches::Way plus how much is seen through the content

out vec4 fragColor;

void main()
{
    vec2 q = position0.zw;
    float radius = texcoord0.z;

    // How much of the pixel is outside of it, computed like KWin's own rounded corners
    float f = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - radius;
    float uncovered = clamp(0.5 + f / fwidth(f), 0.0, 1.0);

    // The same for what the decoration paints. That is QPainter's work, which does not
    // go by the distance to the edge, as KWin does, but by the area within it, and on a
    // curve the two are up to an eighth of a pixel apart. In a single pixel the curve is
    // as good as straight, so this is how much of a square lies on one side of a line.
    vec2 outwards = min(q.x, q.y) > 0.0 ? normalize(q) : q.x > q.y ? vec2(1.0, 0.0) : vec2(0.0, 1.0);
    float a = max(outwards.x, outwards.y);
    float b = max(min(outwards.x, outwards.y), 0.0001);
    float depth = clamp(0.5 * (a + b) - radius + dot(q, outwards), 0.0, a + b);
    float rest = a + b - depth;
    float unpainted = depth < b ? depth * depth / (2.0 * a * b) : depth <= a ? (depth - 0.5 * b) / a : 1.0 - rest * rest / (2.0 * a * b);

    // Where the background is put back, a pixel that the surface covers only in
    // part is shared with it as the surface covers it.
    // Where something is put behind the surface instead, the surface and the fill already share
    // the pixel between them, and what is seen through it is seen through one or the other. This
    // belongs behind the fill, so it gets as much as is seen through that of all that is.
    //
    // Nothing is seen through an opaque surface, and then such a pixel needs all of it. Anything
    // less lets the sharp background through along the curve, and the fill is translucent like
    // the title bar: that is a rim of another colour and opacity than the title bar has. Through
    // one that is translucent, as when the opacity of the window is reduced, anything more shows
    // as a jagged band within the curve. While the window is scaled its edges cut through pixels:
    // there is nothing of the surface in one that has its middle outside of them.
    float way = floor(texcoord0.w * 0.5);
    float seen = texcoord0.w - 2.0 * way;
    float behind = max(q.x, q.y) > radius ? 1.0 : uncovered / max(mix(uncovered, 1.0, seen), 0.001);

    // What is put there comes from two sides, from the border at the side and from the title bar or
    // the border below, see Patches::Way. Next to either of them it is just that one, and in
    // between it goes smoothly from one to the other: as x to y here, for the second one. The
    // first one is painted first, and gets what makes it come out right under the other.
    float alone = step(5.5, way);
    float side = step(3.5, way - 4.0 * alone);
    float plain = way - 2.0 - 4.0 * alone - 2.0 * side;
    vec2 inwards = max(radius - q, 0.0) + 0.5;
    vec2 share = alone > 0.5 ? vec2(1.0 - side, side) : vec2(max(meeting.y - inwards.y, 0.0) + inwards.x, inwards.y);
    share /= share.x + share.y;
    share *= share;
    behind *= meeting.x;
    behind *= side > 0.5 ? share.y / (share.y + share.x * (1.0 - behind)) : share.x / (share.x + share.y);

    // Where that is copied from the screen and the blur is not at its full strength, what was right
    // behind it shows through. That is not what is behind the corner, so it is taken out again,
    // which leaves the blur alone. It is next to it in the texture, meeting.z further to the right.
    vec3 color = texture(sampler, texcoord0.xy).rgb;
    vec3 sharp = texture(sampler, texcoord0.xy + vec2(meeting.z, 0.0)).rgb;
    if (way > 1.5 && plain < 0.5) {
        color = max(color - (1.0 - meeting.x) * sharp, 0.0) / meeting.x;
    }
    float k = way < 0.5 ? uncovered : way < 1.5 ? unpainted : behind;
    fragColor = vec4(color * k, k);
}
    )glsl");

    // How the blur effect in use is set up, as far as it can be told from outside.
    struct BlurSettings {
        QString effect;               // the blur effect that these were read for
        bool kwin = false;            // that is KWin's own
        int iterations = 4;
        float offset = 8.0f;
        int noise = 5;
        bool glass = false;           // blurs the way Glass does
        bool blursAnimated = false;   // goes on behind a maximized window that is moved or scaled
        bool titleBarDiffers = false; // title bars are blurred unlike contents
        QMatrix4x4 colorMatrix;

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

        // How far the blur reaches, in logical pixels, more or less
        qreal reach() const
        {
            return offset * (1 << iterations);
        }

        // Whether the effect marks what it blurs behind a window with the
        // window's BackgroundEffectItems, as KWin's own does and Glass does
        bool usesItems() const
        {
            return glass || kwin;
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
        // Without kdeglobals, which has nothing of them and is the bigger part of the work.
        const KConfig config(effects->config()->name(), KConfig::NoGlobals);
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

        // The colour adjustment of KWin's blur
        const float r = (1.0 - saturation) * 0.2126;
        const float g = (1.0 - saturation) * 0.7152;
        const float b = (1.0 - saturation) * 0.0722;
        const QMatrix4x4 saturationMatrix(r + saturation, r, r, 0,
                                          g, g + saturation, g, 0,
                                          b, b, b + saturation, 0,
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
        settings.kwin = name == QLatin1String("blur");
        settings.iterations = iterations;
        settings.offset = offset * spread;
        settings.noise = std::max(noise, 0);
        settings.glass = glass;
        settings.blursAnimated = name == QLatin1String("better_blur_dx");
        settings.titleBarDiffers = titleBarDiffers;
        settings.colorMatrix = contrastMatrix * saturationMatrix * brightnessMatrix;
        if (glass) {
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

    // The borders that are blurred here. The one next to a corner of the content is what is left of
    // the number of the corner, divided by two.
    constexpr int Left = 0;
    constexpr int Right = 1;
    constexpr int Bottom = 2;
    constexpr int Borders = 3;

    struct CornerPlan {
        std::array<Corner, AllCorners> corners{};
        RectF surface; // the rounded surface, relative to the window
        RectF blur;    // what the title bar is blurred from, relative to the window
        std::array<RectF, Borders> borders; // blurred here, relative to the window, empty if not
        qreal reach = 0; // how much of those at the sides turns into what they meet at either end
        RectF decorationBlur; // what the decoration has blurred, relative to the window
        qreal decorationBlurRadius = 0;
        bool decorationPaints = false; // that is what it paints, not all of the window
        QString note;         // why the title bar was taken as not blurred, for the log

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

    class CornerBlur
    {
        // A piece of the screen saved in a texture
        struct Copy {
            std::unique_ptr<GLTexture> texture;
            std::unique_ptr<GLFramebuffer> framebuffer;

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

            bool valid() const
            {
                return framebuffer && framebuffer->valid();
            }

            QVector2D coordinate(const QPointF &point) const
            {
                return CornerBlur::coordinate(texture->size(), point);
            }
        };

        // A part of the framebuffer, and where it goes in a texture
        struct Part {
            Rect from;
            QPoint to;
        };

        // Region can tell these two itself, but the fewer functions of KWin's there are in here,
        // the less can be missing in a later one, and then the effect would not load. See
        // RunningKWin.
        static bool touches(const Region &region, const Rect &rect)
        {
            const auto rects = region.rects();
            return std::any_of(rects.begin(), rects.end(), [&rect](const Rect &one) {
                return one.intersects(rect);
            });
        }

        // The same for some of the pixels of the screen layout
        template<typename Place>
        static bool repainted(const Place &place, const Region &deviceRegion, const Rect &pixels)
        {
            const Rect device = pixels.isEmpty() ? Rect() : place.onDevice(pixels);
            return !device.isEmpty() && touches(deviceRegion, device);
        }

        static bool holds(const Region &region, const Rect &rect)
        {
            // none of a region's rectangles lies over another one
            qint64 left = qint64(rect.width()) * rect.height();
            for (const Rect &one : region.rects()) {
                const Rect shared = one.intersected(rect);
                left -= qint64(shared.width()) * shared.height();
            }
            return left == 0;
        }

        // Where `point` lies in a texture of `size`, in its pixels and from the top left
        static QVector2D coordinate(const QSize &size, const QPointF &point)
        {
            return QVector2D(point.x() / size.width(), 1.0 - point.y() / size.height());
        }

        // What the shader is not to look beyond, to keep to `part` of a texture of `size`: half a
        // pixel in from the edge, where a smooth filter takes in nothing of what is next to it
        static QVector4D within(const QSize &size, const RectF &part)
        {
            const QVector2D from = coordinate(size, QPointF(part.left() + 0.5, part.bottom() - 0.5));
            const QVector2D to = coordinate(size, QPointF(part.right() - 0.5, part.top() + 0.5));
            return QVector4D(from.x(), from.y(), to.x(), to.y());
        }

        // Where everything of a window is on a screen, in the physical pixels of the whole screen
        // layout, as the renderer places things. It holds for as long as what it was worked out for
        // does.
        struct Layout {
            uint64_t plan = 0; // see State::version
            QPointF position;
            qreal scale = 0;
            QPointF scaling; // the transformation of the window
            QPointF translation;

            std::array<Rect, AllCorners> squares;
            std::array<Rect, Borders> borders;
            RectF box; // the content
            std::array<qreal, ContentCorners> boxRadius{};
            RectF decorationBlur; // rounded with decorationBlurRadius, for the last four corners
            qreal decorationBlurRadius = 0;

            // Where the border at a side meets the title bar or the border below, at a corner of
            // the content that carries them on
            struct Meeting {
                Rect corner; // of the content, up to both of them
                // What there is of them to go by, where that has to be copied from the screen: the
                // rows of the title bar or of the border below, and the columns of the one at the
                // side. What is blurred here is at hand.
                Rect rows;
                Rect columns;
            };
            std::array<Meeting, ContentCorners> meetings;
            int skip = 0;    // what is left between the corner and what is copied
            qreal reach = 0; // how much of a border at the side turns into what it meets
        };

        // What is painted behind a maximized window, just as it is to be seen: its borders,
        // blurred, and what is next to those corners of the content that carry it on. All of it
        // shares a texture. In most frames it is all there, and then painting it is a single call,
        // without a look at the screen.
        struct Kept {
            Copy copy;

            // The borders, one below the other. Those at the sides lie down in it, as that would be as
            // big as the screen otherwise: the blur is the same in both directions.
            std::array<Rect, Borders> strips;
            std::array<Rect, Borders> areas; // which part of the screen each is for
            std::array<bool, Borders> blurred{}; // what is in there

            // And below them the pieces next to the corners, side by side, and further to the right
            // what was behind them if the blur is not at its full strength
            QSize room; // that each of them has
            int below = 0;
            // What they show of the framebuffer, turned the way that is. Empty if nothing yet.
            std::array<Rect, ContentCorners> shows;
            qreal strength = 1; // of the blur in them

            static bool liesDown(const Rect &area)
            {
                return area.height() > area.width();
            }

            // Makes room for the borders `borders`, and for pieces of up to `piece`. Returns whether
            // nothing is in there any more.
            bool allocate(GLenum format, const std::array<Rect, Borders> &borders, const QSize &piece)
            {
                std::array<Rect, Borders> cells;
                QSize size(0, 0);
                for (int i = 0; i < Borders; ++i) {
                    if (!borders[i].isEmpty()) {
                        const QSize area = liesDown(borders[i]) ? borders[i].size().transposed() : borders[i].size();
                        cells[i] = Rect(QPoint(0, size.height()), area);
                        size = QSize(std::max(size.width(), area.width()), size.height() + area.height());
                    }
                }
                const QSize wanted = room.expandedTo(QSize((piece.width() + 15) & ~15, (piece.height() + 15) & ~15));
                const bool anew = copy.allocate(format, QSize(std::max(size.width(), 2 * ContentCorners * wanted.width()), size.height() + wanted.height()), GL_LINEAR);
                if (!anew && cells == strips && room == wanted) {
                    return false;
                }
                strips = cells;
                room = wanted;
                below = size.height();
                invalidate();
                return true;
            }

            // Has everything made anew when it is used next, and keeps the texture
            void invalidate()
            {
                blurred = {};
                shows = {};
            }

            QPoint place(int piece) const
            {
                return QPoint(piece * room.width(), below);
            }

            // From a piece to what was behind it
            QPoint toBehind() const
            {
                return QPoint(ContentCorners * room.width(), 0);
            }
        };

        // Every screen has its own of these
        struct ViewState {
            ~ViewState()
            {
                context.makeCurrent();
            }

            InContext context;
            Layout layout;
            Kept kept;
        };

        static constexpr int RepaintItems = Borders + 2 * ContentCorners;

    public:
        explicit CornerBlur(Changes &changes)
            : m_changes(changes)
        {
        }

        // What is known of a window
        struct State {
            bool active = false; // whether there is anything to do for it
            CornerPlan plan;     // what that is, the last one made while the window was there
            uint64_t version = 0; // another one for every plan that is made
            bool blursBorders = false;
            // Only for KWin's repaint logic, as blur effects use them
            std::array<std::unique_ptr<BackgroundEffectItem>, RepaintItems> items;
            QPointer<KDecoration3::Decoration> told; // that this effect does the borders, see tellDecoration()
            std::vector<std::pair<RenderView *, std::unique_ptr<ViewState>>> views;
            // How opaque the content is in each corner, and what fills them, see seenThrough()
            std::array<qreal, ContentCorners> contentOpacity{1, 1, 1, 1};
            qreal fillOpacity = 1;
            QString report;  // what was last said about the window's corners, see report()
            QString maximizedReport; // the same for the content of a maximized window

            ViewState *of(RenderView *view) const
            {
                for (const auto &[other, own] : views) {
                    if (other == view) {
                        return own.get();
                    }
                }
                return nullptr;
            }
        };

        // What begin() has found to be repainted, for finish() to go on with
        struct Paint {
            EffectWindow *window = nullptr;
            GLFramebuffer *target = nullptr;
            uint64_t plan = 0;
            // What was behind the corners that are cut, in the framebuffer, empty where there is
            // nothing to put back, and which row of the shelf it is on
            std::array<Rect, AllCorners> behind;
            int row = -1;
            uint64_t shelf = 0;
            // What is still to be copied once it is blurred, and what is there after that, see Kept
            QVarLengthArray<Part, 2 * ContentCorners> next;
            std::array<Rect, ContentCorners> shows;
            bool carries = false; // something of what is behind a maximized window is repainted
        };

        // Decides what each corner needs and has KWin repaint enough for it when something changes
        // behind the window. That is before a frame, and only if something that it goes by has
        // changed.
        void prepare(State &state, Watch &watch, EffectWindow *window, const Look &look)
        {
            findMarks(state, watch, window);
            CornerPlan plan = planFor(window, look);
            if (plan.isEmpty()) {
                forget(state, watch, window);
                return;
            }
            if (state.plan.corners != plan.corners) {
                // What was saved may be long out of date. The textures are kept: making them again
                // was most of what a maximize or a restore cost.
                for (auto &[view, own] : state.views) {
                    own->kept.invalidate();
                }
            }
            state.blursBorders = plan.blursBorders();
            state.plan = std::move(plan);
            state.active = true;
            state.version = ++m_version;
            {
                const QScopedValueRollback quiet(watch.quiet, true); // these are not news
                const std::array<RectF, RepaintItems> areas = repaintAreas(window, state.plan);
                // KWin goes through them in the order that they were made
                const bool more = !std::ranges::equal(areas, state.items, [](const RectF &area, const auto &item) {
                    return area.isEmpty() || item;
                });
                if (more) {
                    state.items = {};
                }
                for (int i = 0; i < RepaintItems; ++i) {
                    setRepaintArea(state.items[i], window, areas[i]);
                }
            }
            // The decoration only goes by this while the window is maximized, so it hears it before.
            // It asked for blur behind all of the window first otherwise, whenever that was maximized,
            // and not to do so made KWin paint and blur the whole screen once more in the next frame.
            // This comes last, as it can answer at once with something else to have blurred.
            tellDecoration(window, state, state.blursBorders || (!look.maximized && m_settings.kwin && !blursContent(window)));
        }

        // Undoes it, and lets go of all that was made for the window
        void forget(State &state, Watch &watch, EffectWindow *window)
        {
            state.active = false;
            state.blursBorders = false;
            state.plan = CornerPlan();
            state.views.clear();
            {
                const QScopedValueRollback quiet(watch.quiet, true);
                state.items = {};
            }
            if (!window->isDeleted()) {
                tellDecoration(window, state, false);
            }
        }

        // Called before anything paints the window: saves what is behind the corners that are cut,
        // and blurs what is behind the borders if that has changed. Returns whether there is
        // something to finish. In most frames nothing is repainted of what is looked after here, so
        // that is found out first of all.
        bool begin(Paint &paint, State &state, RenderView *view, const RenderTarget &renderTarget, const RenderViewport &viewport,
                   EffectWindow *window, bool maximized, int mask, const Region &deviceRegion, const WindowPaintData &data)
        {
            if (!state.active || data.rotationAngle() != 0) {
                return false;
            }
            // KWin's own blur paints nothing behind a window that is moved, scaled or
            // otherwise transformed: in every frame of a desktop switch, of a minimize, of
            // an open or close animation. Then there is no blur to cut out of the corners
            // either, and saving the background and putting it back would only cost a copy
            // and a draw for every corner of every window in every frame of it. Another blur
            // effect may blur during animations, so for those the corners are still cut.
            const bool blurred = !blurSkipped(window, maximized, mask, data);
            if (!blurred && m_settings.kwin && kwinBlurSkips(window, mask, data)) {
                return false;
            }
            ViewState *own = state.of(view);
            if (!own) {
                own = state.views.emplace_back(view, std::make_unique<ViewState>()).second.get();
            }
            Layout &layout = own->layout;
            arrange(layout, state, window, viewport.scale(), data);

            const Placement place(renderTarget, viewport);
            bool cuts = false;
            for (int i = 0; i < AllCorners; ++i) {
                const Corner corner = state.plan.corners[i];
                if (corner == Corner::Cut) {
                    if (const Rect device = place.onDevice(layout.squares[i]); touches(deviceRegion, device)) {
                        paint.behind[i] = place.inFramebuffer(device);
                        cuts = true;
                    }
                } else if (blurred && i < ContentCorners) {
                    // and what a corner carries on, for the next time that it is painted without that
                    const auto &[square, rows, columns] = layout.meetings[i];
                    paint.carries = paint.carries || repainted(place, deviceRegion, square) || repainted(place, deviceRegion, rows) || repainted(place, deviceRegion, columns);
                }
            }
            if (m_reports) {
                report(state, layout, place, window, maximized, deviceRegion);
            }
            const bool borders = state.blursBorders && blurred;
            if (!cuts && !paint.carries && !borders) {
                return false;
            }
            // All that is painted on can be read, as KWin only ever paints on textures. When it
            // notices in the middle of a frame that the graphics card was reset, though, it can go on
            // with the rest of it in a new context, where no framebuffer is bound yet.
            GLFramebuffer *target = GLFramebuffer::currentFramebuffer();
            if (!target || target != renderTarget.framebuffer() || !renderTarget.texture()) {
                return false;
            }
            Tools &tools = m_tools.get(view);
            if (!tools.ready) {
                if (!tools.tried) {
                    m_missed = true;
                    m_changes.tell(); // it is a matter of a frame or two, see prepareSome()
                }
                return false;
            }
            if (borders && blurBorders(tools, *own, layout, place, renderTarget, viewport.scale(), deviceRegion)) {
                paint.carries = true;
            }
            if (paint.carries) {
                findNextToCorners(paint, tools, *own, place, renderTarget, viewport.scale(), deviceRegion, strengthOf(window, data));
            }
            if (cuts) {
                Shelf &shelf = tools.on(renderTarget).shelf;
                paint.row = saveBackground(tools, shelf, paint.behind, renderTarget);
                paint.shelf = shelf.version;
            }
            paint.window = window;
            paint.target = target;
            paint.plan = state.version;
            return paint.row >= 0 || paint.carries;
        }

        // How strong the blur behind a maximized window is painted. KWin's blur effect goes by the
        // opacity of the window, and so does this for what it blurs in its place. Others do not.
        qreal strengthOf(EffectWindow *window, const WindowPaintData &data) const
        {
            const qreal opacity = window->opacity() * data.opacity();
            return m_settings.kwin ? opacity * opacity : 1;
        }

        // Called once the blur effects have painted, before the window is drawn.
        void finish(const Paint &paint, const State &state, RenderView *view, const RenderTarget &renderTarget, const RenderViewport &viewport,
                    const Region &deviceRegion, const WindowPaintData &data)
        {
            ViewState *own = state.of(view);
            if (!own || paint.plan != state.version) {
                return;
            }
            const Layout &layout = own->layout;
            if (layout.scaling != QPointF(data.xScale(), data.yScale()) || layout.translation != QPointF(data.xTranslation(), data.yTranslation())) {
                return; // moved after the background was saved
            }
            Tools &tools = m_tools.get(view);
            const Placement place(renderTarget, viewport);

            // What is read from the screen comes before what is painted on it, for the graphics
            // card not to have to go back and forth
            Kept &kept = own->kept;
            if (!paint.next.isEmpty() && copyParts(tools, renderTarget, *kept.copy.framebuffer, paint.next)) {
                for (int i = 0; i < ContentCorners; ++i) {
                    if (!paint.shows[i].isEmpty()) {
                        kept.shows[i] = paint.shows[i];
                    }
                }
            }

            // Of the decoration's blur that is what lies outside of the title bar's corner, of
            // the content's what lies outside of its own
            const Shelf &shelf = tools.on(renderTarget).shelf;
            if (paint.row >= 0 && paint.shelf == shelf.version) {
                Patches patches(tools.patch, *shelf.copy.texture, viewport.projectionMatrix());
                for (int i = 0; i < AllCorners; ++i) {
                    if (paint.behind[i].isEmpty()) {
                        continue;
                    }
                    const bool ofContent = i < ContentCorners;
                    const Curve curve = ofContent ? Curve::corner(layout.box, i, layout.boxRadius[i]) : Curve::corner(layout.decorationBlur, i - ContentCorners, layout.decorationBlurRadius);
                    const Patches::Way way = !ofContent && state.plan.decorationPaints ? Patches::AroundPainted : Patches::Around;
                    const QPointF offset = QPointF(shelf.place(paint.row, i)) - QPointF(paint.behind[i].topLeft());
                    place.forEachPart(deviceRegion, layout.squares[i], [&](const Rect &part) {
                        const RectF to(part);
                        patches.add(part, curve, way, 0, place.turned, shelf.copy.coordinate(place.inFramebuffer(to.topLeft()) + offset), shelf.copy.coordinate(place.inFramebuffer(to.bottomRight()) + offset));
                    });
                }
                patches.paint();
            }

            if (const qreal strength = strengthOf(paint.window, data); paint.carries && kept.copy.valid() && strength > 0.001) {
                Patches patches(tools.patch, *kept.copy.texture, viewport.projectionMatrix(), QVector4D(strength, layout.reach, qreal(kept.toBehind().x()) / kept.copy.texture->width(), 0));
                addMeetings(patches, kept, layout, place, deviceRegion, seenThrough(state, paint.window->opacity() * data.opacity()));
                patches.paint();
            }
        }

        void forgetView(State &state, RenderView *view)
        {
            std::erase_if(state.views, [view](const auto &entry) {
                return entry.first == view;
            });
        }

        void forgetView(RenderView *view)
        {
            m_tools.forgetView(view);
        }

        // Reads the blur effect's settings anew, whether they look changed or not
        void reloadSettings()
        {
            m_settingsRead = false;
            refreshSettings();
        }

        // Whether to look at them again. That is not for the middle of a frame, but for right
        // after one: nobody has to know while nothing is painted.
        bool settingsDue() const
        {
            return !m_settingsAge.isValid() || m_settingsAge.elapsed() > 500;
        }

        // They are in kwinrc, which KWin does not say this effect when it changes, and
        // parsing that file takes far longer than a frame can wait. So a few times a second
        // only the file's time and size are looked at, and which blur effect is loaded, and
        // the file is read when one of them is not what it was. Returns whether the
        // settings are other ones than before.
        bool refreshSettings()
        {
            m_settingsAge.start();
            const QString name = blurEffectName();
            if (name != m_settings.effect) {
                m_marksSeen = false; // another effect: what was seen of the last one says nothing
                m_settingsRead = false;
            }
            BlurSettings settings;
            if (!name.isEmpty()) { // with no blur effect there are no settings to keep up with
                const QString file = effects->config()->name();
                const QFileInfo info(QDir::isAbsolutePath(file) ? file : QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + file);
                const QDateTime modified = info.lastModified();
                const qint64 size = info.size();
                if (m_settingsRead && modified == m_settingsModified && size == m_settingsSize) {
                    return false;
                }
                settings = readBlurSettings(name);
                m_settingsModified = modified;
                m_settingsSize = size;
                m_settingsRead = true;
            }
            return !(std::exchange(m_settings, settings) == settings);
        }

        // Makes some of what painting needs, in every context that is known. Returns after how many
        // milliseconds to go on, or nothing if all is there. A shader can take many frames' time to
        // compile, so it is done in between two frames, and one thing at a time. Until all is there
        // blur is left as the blur effect has it, and without such an effect nothing is made.
        std::optional<int> prepareSome()
        {
            if (m_settings.effect.isEmpty()) {
                m_missed = false;
                return std::nullopt;
            }
            if (EglContext::currentContext()) {
                m_tools.get(nullptr); // where nothing has been painted yet
            }
            std::optional<int> next;
            bool ready = false;
            m_tools.forEach([&](Tools &tools) {
                if (!next && !tools.tried) {
                    next = prepare(tools);
                    ready = tools.ready;
                }
                if (tools.ready) {
                    for (const std::unique_ptr<Workbench> &bench : tools.benches) {
                        stock(*bench);
                    }
                }
            });
            if (ready && std::exchange(m_missed, false)) {
                effects->addRepaintFull(); // something was painted without
            }
            return next;
        }

        // Whether something was just found out that can make a difference for windows that were
        // looked at before
        bool takeNews()
        {
            return std::exchange(m_news, false);
        }

        // For finding out what costs what, see RoundedContentEffect::readParts()
        void setEnabled(bool enabled)
        {
            m_enabled = enabled;
        }

    private:
        // Where what is behind the corners that are cut is saved while the blur effect paints. All
        // windows share it, and each takes the next row, as painting one can have another one
        // painted.
        struct Shelf {
            static constexpr int Rows = 8;

            Copy copy;
            int room = 32; // of each piece, in both directions
            int row = 0;
            uint64_t version = 0; // another one whenever all is lost

            // Another row, with room for pieces of `size`, or -1 if there is none
            int take(GLenum format, const QSize &size)
            {
                const int needed = std::max({room, (size.width() + 15) & ~15, (size.height() + 15) & ~15});
                if (copy.allocate(format, QSize(AllCorners * needed, Rows * needed), GL_NEAREST) || room != needed) {
                    room = needed;
                    ++version;
                }
                row = (row + 1) % Rows;
                return copy.valid() ? row : -1;
            }

            QPoint place(int row, int piece) const
            {
                return QPoint(piece * room, row * room);
            }
        };

        // Where the borders are blurred, step by step, for all windows too: the two take turns, as
        // nothing can be read from a texture while it is painted on
        struct Atlas {
            std::array<Copy, 2> copies;

            bool allocate(GLenum format, const QSize &size)
            {
                for (Copy &copy : copies) {
                    copy.allocate(format, size, GL_LINEAR);
                }
                return copies[0].valid() && copies[1].valid();
            }
        };

        // Screens can differ in their format, and take turns with these
        struct Workbench {
            GLenum format = 0;
            Shelf shelf;
            Atlas atlas;
            Copy spare; // for the next window that is maximized, see Kept
        };

        // See kStepFragment
        struct StepShader {
            std::unique_ptr<GLShader> shader;
            int reach = -1;
            int weights = -1;
            int colorMatrix = -1;
            int grain = -1;
        };

        // See kPatchFragment
        struct PatchShader {
            std::unique_ptr<GLShader> shader;
            int meeting = -1;
        };

        // And every graphics card that paints has its own of all that
        struct Tools {
            StepShader step;
            PatchShader patch;
            std::vector<std::unique_ptr<Workbench>> benches;
            bool blits = false; // whether it can copy a part of a framebuffer without painting it
            int prepared = 0;   // how much of it is made, see prepare()
            QElapsedTimer age;  // of what is made
            bool tried = false; // there is no more to make
            bool ready = false; // and it can be used

            Workbench &on(GLenum format)
            {
                for (const std::unique_ptr<Workbench> &bench : benches) {
                    if (bench->format == format) {
                        return *bench;
                    }
                }
                benches.push_back(std::make_unique<Workbench>());
                benches.back()->format = format;
                return *benches.back();
            }

            Workbench &on(const RenderTarget &renderTarget)
            {
                return on(formatOf(renderTarget));
            }
        };

        // Makes the next one of the things that are needed in the current context, and returns
        // after how many milliseconds to go on. If a shader does not compile it never will, and
        // then all blur is left to the blur effect.
        std::optional<int> prepare(Tools &tools)
        {
            bool done = true;
            switch (tools.prepared++) {
                case 0:
                    tools.blits = epoxy_gl_version() >= 30;
                    tools.step.shader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, kVertex, kStepFragment);
                    if (GLShader *shader = tools.step.shader.get()) {
                        tools.step.reach = shader->uniformLocation("reach");
                        tools.step.weights = shader->uniformLocation("weights");
                        tools.step.colorMatrix = shader->uniformLocation("colorMatrix");
                        tools.step.grain = shader->uniformLocation("grain");
                    }
                    done = tools.step.shader != nullptr;
                    break;
                case 1:
                    tools.patch.shader = ShaderManager::instance()->generateCustomShader(ShaderTrait::MapTexture, kVertex, kPatchFragment);
                    if (GLShader *shader = tools.patch.shader.get()) {
                        tools.patch.meeting = shader->uniformLocation("meeting");
                    }
                    done = tools.patch.shader != nullptr;
                    break;
                case 2:
                    makeRoom();
                    for (const GLenum format : {GL_RGBA8, GL_RGB10_A2}) { // the usual ones
                        Workbench &bench = tools.on(format);
                        bench.shelf.take(format, QSize(1, 1));
                        stock(bench);
                    }
                    tools.age.start();
                    break;
                case 3:
                    // Many drivers have other threads do most of the work, and here is where they
                    // would be waited for
                    if (const qint64 left = 200 - tools.age.elapsed(); left > 0) {
                        tools.prepared = 3;
                        return left;
                    }
                    tryOut(tools);
                    tools.tried = true;
                    tools.ready = true;
                    return std::nullopt;
            }
            if (!done) {
                qWarning() << "roundedcontent: a shader does not compile here, so the blur at rounded corners stays as the blur effect has it";
                tools.tried = true;
                m_failed = true;
                m_news = true;
                return std::nullopt;
            }
            return 0;
        }

        // KWin has one buffer for the points of everything that is painted once. When it is full it
        // starts over from its beginning, and that has the graphics card's driver send off all of
        // the frame so far, which takes several times as long as all that is done here for a
        // window. It is made as big as KWin needs it, and what is painted here comes on top of
        // that. So it is asked for more than it has room for, once, while nothing is painted. It is
        // made bigger then, and to start over is a rare thing.
        static void makeRoom()
        {
            GLVertexBuffer *buffer = GLVertexBuffer::streamingBuffer();
            if (buffer->map<char>(512 * 1024)) {
                buffer->unmap();
            }
        }

        // Paints a little with everything, out of sight. Drivers put a lot off until something is
        // painted for the first time, and that would be in the middle of a frame otherwise.
        void tryOut(Tools &tools)
        {
            Copy target;
            target.allocate(GL_RGBA8, QSize(32, 32), GL_LINEAR);
            const Copy &source = tools.on(GL_RGBA8).shelf.copy;
            if (!target.valid() || !source.valid()) {
                return;
            }
            const Rect part(0, 0, 32, 32);
            Steps steps;
            for (const Steps::Way way : {Steps::Copy, Steps::Down, Steps::Up, Steps::Last}) {
                steps.next(way, *source.texture, *target.framebuffer);
                steps.add(part, part);
            }
            steps.run(tools.step, m_settings);
            GLFramebuffer::pushFramebuffer(target.framebuffer.get());
            if (tools.blits) {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, source.framebuffer->handle());
                glBlitFramebuffer(0, 0, 32, 32, 0, 0, 32, 32, GL_COLOR_BUFFER_BIT, GL_NEAREST);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.framebuffer->handle());
            }
            Patches patches(tools.patch, *source.texture, QMatrix4x4());
            patches.add(part, Curve(), Patches::Around, 0, false, QVector2D(), QVector2D());
            patches.paint();
            GLFramebuffer::popFramebuffer();
        }

        // Makes the textures that the borders of the next maximized window take, big enough for
        // those of Darkly on any screen. A graphics card's driver can take long to find room for
        // one, and that is no different for a small one.
        void stock(Workbench &bench) const
        {
            if (!m_settings.kwin || bench.spare.texture) {
                return;
            }
            QSize room(0, 0);
            const QList<QScreen *> screens = QGuiApplication::screens();
            for (const QScreen *screen : screens) {
                const qreal scale = screen->devicePixelRatio();
                const QSizeF size = QSizeF(screen->size()) * scale;
                room = room.expandedTo(QSize(std::ceil(std::max(size.width(), size.height())), std::ceil(48 * scale)));
            }
            bench.spare.allocate(bench.format, room, GL_LINEAR);
            bench.atlas.allocate(bench.format, room / 2);
        }

        // Where things are in the framebuffer that is painted on, which is turned or flipped the
        // way the screen is
        struct Placement {
            Placement(const RenderTarget &renderTarget, const RenderViewport &viewport)
                : toDevice(viewport.renderOffset() - viewport.scaledRenderRect().topLeft())
                , transform(renderTarget.transform())
                , bounds(renderTarget.transformedSize())
                , turned(transform.map(QSizeF(1, 2)).width() > 1)
            {
            }

            // `pixels` of the screen layout in the render target, as far as they are in it
            Rect onDevice(const Rect &pixels) const
            {
                return pixels.translated(toDevice).intersected(Rect(QPoint(), bounds));
            }
            Rect inFramebuffer(const Rect &device) const
            {
                return transform.map(device, bounds);
            }
            QPointF inFramebuffer(const QPointF &pixel) const
            {
                return transform.map(pixel + QPointF(toDevice), QSizeF(bounds));
            }
            // Calls `function` with every part of `pixels` that is being repainted
            template<typename Function>
            void forEachPart(const Region &deviceRegion, const Rect &pixels, Function function) const
            {
                const Rect device = pixels.isEmpty() ? Rect() : onDevice(pixels);
                if (device.isEmpty()) {
                    return;
                }
                if (holds(deviceRegion, device)) {
                    function(device.translated(-toDevice));
                } else {
                    for (const Rect &rect : deviceRegion.rects()) {
                        if (const Rect part = rect.intersected(device); !part.isEmpty()) {
                            function(part.translated(-toDevice));
                        }
                    }
                }
            }

            QPoint toDevice; // from the pixels of the screen layout
            OutputTransform transform;
            QSize bounds;
            bool turned; // what is a row on the screen is a column there
        };

        // Rectangles to be painted. They go to the graphics card all at once, through the buffer
        // that KWin has for everything that is painted once.
        class Rectangles
        {
        public:
            // A point of one, see kVertex
            struct Point {
                QVector4D position;
                QVector4D texcoord;
            };

            // Top left, bottom left, bottom right, top right
            void add(const std::array<Point, 4> &points)
            {
                for (const int i : {0, 1, 2, 0, 2, 3}) {
                    m_points.append(points[i]);
                }
            }

            int count() const
            {
                return m_points.size();
            }

            void clear()
            {
                m_points.clear();
            }

            // Whether draw() can be called now, and then unbind()
            bool bind()
            {
                static constexpr std::array layout{
                    GLVertexAttrib{.attributeIndex = VA_Position, .componentCount = 4, .type = GL_FLOAT, .relativeOffset = offsetof(Point, position)},
                    GLVertexAttrib{.attributeIndex = VA_TexCoord, .componentCount = 4, .type = GL_FLOAT, .relativeOffset = offsetof(Point, texcoord)},
                };
                if (m_points.isEmpty()) {
                    return false;
                }
                m_buffer = GLVertexBuffer::streamingBuffer();
                m_buffer->reset();
                m_buffer->setAttribLayout(std::span(layout), sizeof(Point));
                m_buffer->setData(m_points.constData(), m_points.size() * sizeof(Point));
                m_buffer->bindArrays();
                return true;
            }

            void draw(int first, int count)
            {
                glDrawArrays(GL_TRIANGLES, first, count);
            }

            void unbind()
            {
                m_buffer->unbindArrays();
            }

        private:
            QVarLengthArray<Point, 6 * 32> m_points;
            GLVertexBuffer *m_buffer = nullptr;
        };

        // The curve that a part of the screen is painted outside of: a corner of something rounded, or
        // just an edge of it
        struct Curve {
            QPointF center;
            QPointF outwards; // 1 to the right and down, -1 to the left and up, 0 where there is no end to it
            qreal radius = 0;

            // One of the four corners of `rect`
            static Curve corner(const RectF &rect, int corner, qreal radius)
            {
                const bool left = corner % 2 == 0, top = corner < 2;
                return {QPointF(left ? rect.left() + radius : rect.right() - radius, top ? rect.top() + radius : rect.bottom() - radius), QPointF(left ? -1 : 1, top ? -1 : 1), radius};
            }

            // How far out `point` is from the centre, in both directions
            QPointF distance(const QPointF &point) const
            {
                constexpr qreal within = -1e4;
                return QPointF(outwards.x() == 0 ? within : (point.x() - center.x()) * outwards.x(), outwards.y() == 0 ? within : (point.y() - center.y()) * outwards.y());
            }
        };

        // Rectangles that are painted onto the screen in one call, each with a part of the same
        // texture
        class Patches
        {
        public:
            enum Way { // see kPatchFragment
                Around = 0,        // outside of a curve, as KWin cuts it
                AroundPainted = 1, // the same, as the decoration paints it
                Behind = 2,        // what fills the outside is painted on top of it. This is the
                                   // title bar carried on, or the border below, with any of these
                                   // added to it:
                Plain = 1,         //  - it is just the blur, not copied from the screen
                AtSide = 2,        //  - this is the border at the side instead, under that
                Alone = 4,         //  - there is only the one of them
            };

            // `matrix` takes the pixels of the screen layout to where they are painted. For `meeting`
            // see kPatchFragment.
            Patches(const PatchShader &shader, GLTexture &source, const QMatrix4x4 &matrix, const QVector4D &meeting = QVector4D(1, 0, 0, 0))
                : m_shader(shader)
                , m_source(source)
                , m_origin(matrix.map(QPointF(0, 0)))
                , m_right(matrix.map(QPointF(1, 0)) - m_origin)
                , m_down(matrix.map(QPointF(0, 1)) - m_origin)
                , m_meeting(meeting)
            {
            }

            // `from` and `until` are where in the texture the top left and the bottom right of `part`
            // are taken from. If it is `turned`, a row of the screen is a column there. For `through`
            // see seenThrough().
            void add(const Rect &part, const Curve &curve, int way, qreal through, bool turned, const QVector2D &from, const QVector2D &until)
            {
                const RectF to(part);
                const float what = 2 * way + std::clamp(through, 0.001, 1.0);
                const auto point = [&](const QPointF &pixel, float x, float y) {
                    const QPointF clip = m_origin + pixel.x() * m_right + pixel.y() * m_down;
                    const QPointF distance = curve.distance(pixel);
                    return Rectangles::Point{QVector4D(clip.x(), clip.y(), distance.x(), distance.y()), QVector4D(x, y, curve.radius, what)};
                };
                m_rectangles.add({
                    point(to.topLeft(), from.x(), from.y()),
                    turned ? point(to.bottomLeft(), until.x(), from.y()) : point(to.bottomLeft(), from.x(), until.y()),
                    point(to.bottomRight(), until.x(), until.y()),
                    turned ? point(to.topRight(), from.x(), until.y()) : point(to.topRight(), until.x(), from.y()),
                });
            }

            void paint()
            {
                if (!m_rectangles.bind()) {
                    return;
                }
                ShaderBinder binder(m_shader.shader.get());
                m_shader.shader->setUniform(m_shader.meeting, m_meeting);
                m_source.bind();
                glEnable(GL_BLEND);
                glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
                m_rectangles.draw(0, m_rectangles.count());
                glDisable(GL_BLEND);
                m_source.unbind();
                m_rectangles.unbind();
            }

        private:
            const PatchShader &m_shader;
            GLTexture &m_source;
            const QPointF m_origin; // where the pixels of the screen layout go: this is the first one,
            const QPointF m_right;  // and these are the ways from there to the next ones
            const QPointF m_down;
            const QVector4D m_meeting;
            Rectangles m_rectangles;
        };

        // Paints parts of textures into others, one step after the other
        class Steps
        {
        public:
            enum Way { // see kStepFragment
                Copy, // as it is
                Down, // the first half of the blur, to half the size
                Up,   // the second one, to twice the size
                Last, // that too, with what KWin does to the colours
            };
            static constexpr int MostLevels = 8; // down and up again

            // What is added from now on is painted from `source` into `target`, and can need all
            // that was added before
            void next(Way way, GLTexture &source, const GLFramebuffer &target)
            {
                m_steps.append({way, &source, &target, m_rectangles.count()});
            }

            // Paints a part of the source over `to`, in pixels from the top left. The part is given
            // by two of its corners, in the source's pixels, for what is at the top left and at the
            // bottom right of `to`. If it is `turned`, a row of one is a column of the other.
            // Nothing outside of `within` is read.
            void add(const Rect &to, const QPointF &from, const QPointF &until, bool turned, const RectF &within)
            {
                const Step &step = m_steps.last();
                const QSize size = step.target->size(), source = step.source->size();
                const float left = 2.0 * to.left() / size.width() - 1, right = 2.0 * to.right() / size.width() - 1;
                const float top = 1 - 2.0 * to.top() / size.height(), bottom = 1 - 2.0 * to.bottom() / size.height();
                const QVector2D first = coordinate(source, from), last = coordinate(source, until);
                const QVector4D bounds = CornerBlur::within(source, within);
                m_rectangles.add({{
                    {QVector4D(left, top, first.x(), first.y()), bounds},
                    {turned ? QVector4D(left, bottom, last.x(), first.y()) : QVector4D(left, bottom, first.x(), last.y()), bounds},
                    {QVector4D(right, bottom, last.x(), last.y()), bounds},
                    {turned ? QVector4D(right, top, first.x(), last.y()) : QVector4D(right, top, last.x(), first.y()), bounds},
                }});
            }

            void add(const Rect &to, const Rect &from)
            {
                const RectF part(from);
                add(to, part.topLeft(), part.bottomRight(), false, part);
            }

            // What is painted on now is painted on again afterwards. Returns whether anything was
            // painted.
            bool run(const StepShader &shader, const BlurSettings &settings)
            {
                if (!m_rectangles.bind()) {
                    return false;
                }
                GLShader *program = shader.shader.get();
                ShaderBinder binder(program);
                program->setUniform(shader.colorMatrix, QMatrix4x4());
                program->setUniform(shader.grain, QVector2D(0, 1));
                const GLTexture *source = nullptr;
                const GLFramebuffer *target = nullptr;
                for (int i = 0; i < m_steps.size(); ++i) {
                    const Step &step = m_steps[i];
                    if (!target) {
                        GLFramebuffer::pushFramebuffer(const_cast<GLFramebuffer *>(step.target));
                    } else if (target != step.target) {
                        // right on to this one, without a way back to the screen
                        glBindFramebuffer(GL_FRAMEBUFFER, step.target->handle());
                        glViewport(0, 0, step.target->size().width(), step.target->size().height());
                    }
                    target = step.target;
                    if (source != step.source) {
                        step.source->bind();
                        source = step.source;
                    }
                    if (step.way == Last) {
                        // KWin sizes the grain by the primary screen's DPI, not by the scale of the
                        // screen it is on
                        const QScreen *primary = QGuiApplication::primaryScreen();
                        program->setUniform(shader.grain, QVector2D(settings.noise, primary ? std::max(primary->logicalDotsPerInch() / 96.0, 1.0) : 1.0));
                        program->setUniform(shader.colorMatrix, settings.colorMatrix);
                    }
                    const float reach = 0.5f * settings.offset;
                    program->setUniform(shader.reach, QVector2D(reach / source->width(), reach / source->height()));
                    program->setUniform(shader.weights, step.way == Copy ? QVector4D(1, 0, 0, 0) : step.way == Down ? QVector4D(4, 1, 0, 0) / 8 : QVector4D(0, 2, 1, 0) / 12);
                    const int end = i + 1 < m_steps.size() ? m_steps[i + 1].first : m_rectangles.count();
                    m_rectangles.draw(step.first, end - step.first);
                }
                const_cast<GLTexture *>(source)->unbind();
                GLFramebuffer::popFramebuffer();
                m_rectangles.unbind();
                return true;
            }

        private:
            struct Step {
                Way way;
                GLTexture *source;
                const GLFramebuffer *target;
                int first; // of the points
            };
            QVarLengthArray<Step, 2 * MostLevels> m_steps;
            Rectangles m_rectangles;
        };

        // While a texture of KWin's is read with another filter than it has
        class Filtered
        {
        public:
            Filtered(GLTexture &texture, GLenum filter)
                : m_texture(texture)
                , m_filter(texture.filter())
            {
                m_texture.setFilter(filter);
            }

            ~Filtered()
            {
                m_texture.setFilter(m_filter);
            }

        private:
            GLTexture &m_texture;
            const GLenum m_filter;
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

        // What KWin is to paint again as a whole when something changes behind any of it, relative
        // to the window. KWin goes through these one after the other, and what one of them has
        // painted again counts for those that come after it.
        static std::array<RectF, RepaintItems> repaintAreas(EffectWindow *window, const CornerPlan &plan)
        {
            std::array<RectF, RepaintItems> areas;
            const BorderRadius radius = window->windowItem()->surfaceItem()->borderRadius();
            const RectF contents = window->contentsRect();
            if (plan.blursBorders()) {
                // A border is blurred from all that is behind it, so all of it is painted again
                // when some of that changes. Then come the ends of those at the sides, which are when
                // what they turn into there is: that is what the logical pixel that they are made to
                // reach into that is for. And then the corners, the same way when an end is. Nothing
                // here is any bigger than it has to be: the contents of a hidden window change all the
                // time right next to these.
                std::copy(plan.borders.begin(), plan.borders.end(), areas.begin());
                const std::array<qreal, 4> size{radius.topLeft(), radius.topRight(), radius.bottomLeft(), radius.bottomRight()};
                for (int i = 0; i < ContentCorners; ++i) {
                    const RectF &side = plan.borders[i % 2];
                    const bool meets = i < 2 || !plan.borders[Bottom].isEmpty();
                    if (!side.isEmpty() && meets) {
                        areas[Borders + i] = RectF(side.x(), i < 2 ? side.top() - 1 : side.bottom() - plan.reach, side.width(), plan.reach + 1);
                    }
                    if (plan.corners[i] != Corner::Continue && plan.corners[i] != Corner::Blur) {
                        continue;
                    }
                    const qreal x = i % 2 == 0 ? plan.surface.left() : plan.surface.right() - size[i];
                    const qreal from = i < 2 ? contents.top() : plan.surface.bottom() - size[i];
                    const RectF corner(x, from, size[i], (i < 2 ? plan.surface.top() + size[i] : contents.bottom()) - from);
                    if (side.isEmpty()) {
                        areas[Borders + ContentCorners + i] = corner.adjusted(0, i < 2 ? -1 : 0, 0, i >= 2 && meets ? 1 : 0);
                    } else {
                        areas[Borders + ContentCorners + i] = corner.united(RectF(i % 2 == 0 ? side.right() - 1 : side.left(), from, 1, corner.height()));
                    }
                }
                return areas;
            }
            if (plan.corners[0] == Corner::Continue || plan.corners[1] == Corner::Continue) {
                areas[0] = RectF(0, 0, window->width(), contents.top() + std::max(radius.topLeft(), radius.topRight()));
            }
            // the same for the bottom corners and the border below them, which they carry on
            if (plan.corners[2] == Corner::Blur || plan.corners[3] == Corner::Blur) {
                const qreal from = plan.surface.bottom() - std::max(radius.bottomLeft(), radius.bottomRight());
                areas[1] = RectF(0, from, window->width(), window->height() - from);
            }
            return areas;
        }

        // Has Darkly's decoration ask for blur behind the borders of a maximized window, or not
        // when that is done here. One that does not know of this goes on asking for it.
        static void tellDecoration(EffectWindow *window, State &state, bool blursBorders)
        {
            KDecoration3::Decoration *decoration = window->decoration(); // which can be another one by now
            if (decoration && (state.told == decoration) != blursBorders) {
                state.told = blursBorders ? decoration : nullptr;
                decoration->setProperty("darklyBordersBlurred", blursBorders);
            }
        }

        // Finds out where blur effects have marked that they paint behind the window
        void findMarks(const State &state, Watch &watch, EffectWindow *window)
        {
            m_marks.clear();
            const QList<Item *> children = window->windowItem()->childItems();
            for (Item *child : children) {
                auto *mark = qobject_cast<BackgroundEffectItem *>(child);
                const bool own = std::any_of(state.items.begin(), state.items.end(), [child](const auto &item) {
                    return item.get() == child;
                });
                if (mark && !own) {
                    m_marks.push_back(RectF(mark->position(), mark->size()));
                    watch.follow(mark);
                }
            }
        }

        // All of them, for the log
        QString describeMarks() const
        {
            QStringList marks;
            for (const RectF &mark : m_marks) {
                marks << QStringLiteral("%1,%2 %3x%4").arg(mark.x()).arg(mark.y()).arg(mark.width()).arg(mark.height());
            }
            return marks.isEmpty() ? QStringLiteral("no blur item at all") : marks.join(QStringLiteral("; "));
        }

        // The rectangle that a blur effect has marked as something it paints
        // behind and that holds all of `area`, both relative to the window. It is
        // what the effect computes its blur from. Empty if there is none.
        RectF blurRect(const RectF &area) const
        {
            for (const RectF &marked : m_marks) {
                if (marked.left() <= area.left() + 0.5 && marked.top() <= area.top() + 0.5
                    && marked.right() >= area.right() - 0.5 && marked.bottom() >= area.bottom() - 0.5) {
                    return marked;
                }
            }
            return RectF();
        }

        // Whether a blur effect blurs this window at all. With none loaded, or one
        // that leaves the window's class alone, nothing that has to do with blur
        // is of any use: no corner is cut and no blur region is looked at.
        bool blurActive(EffectWindow *window) const
        {
            return m_enabled && !m_failed && !m_settings.effect.isEmpty() && !m_settings.skips(window);
        }

        // Whether the application asks for blur behind one of the bottom corners of its content. With
        // the title bar that makes it all of the window to KWin's blur effect, see tellDecoration().
        static bool blursContent(EffectWindow *window)
        {
            const SurfaceInterface *surface = window->surface();
            if (!surface || surface->blurRegion().isEmpty()) {
                return false;
            }
            const RectF content(QPointF(), window->contentsRect().size());
            const RectF pixel(0, content.bottom() - 1, 1, 1);
            return surface->blurRegion().contains(pixel) || surface->blurRegion().contains(pixel.translated(content.width() - 1, 0));
        }

        // Whether the blur effect already blurs a corner of the content by itself,
        // the same way as the title bar
        bool contentBlurred(EffectWindow *window, const RectF &square) const
        {
            if (m_settings.titleBarDiffers) {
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
            return !blurRect(square).isEmpty() && !(surface && surface->opaque().intersects(inner));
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
        bool blurMayReach(const RectF &area)
        {
            static const bool always = qEnvironmentVariableIsSet("ROUNDEDCONTENT_ALWAYS_CUT");
            if (always) {
                return true;
            }
            if (m_settings.effect.isEmpty()) {
                return false;
            }
            if (!m_marks.empty() && !m_marksSeen) {
                m_marksSeen = true;
                m_news = m_news || !m_settings.usesItems();
            }
            const RectF wide = area.adjusted(-1, -1, 1, 1);
            const bool reached = std::any_of(m_marks.begin(), m_marks.end(), [&wide](const RectF &mark) {
                return mark.intersects(wide);
            });
            return reached || (!m_settings.usesItems() && !m_marksSeen);
        }

        CornerPlan planFor(EffectWindow *window, const Look &look)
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

            const qreal titleHeight = window->contentsRect().top();
            // An effect can be set to blur all of a window, whatever its decoration
            // asks for. Behind an opaque title bar that is not to be seen, so the
            // corners are not made to match it.
            const bool asked = decorationAsksForBlur(window);
            bool titleBlurred = look.maximized && titleHeight > 0 && asked;
            if (m_reports && !titleBlurred) {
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
                plan.blur = blurRect(above);
                titleBlurred = !plan.blur.isEmpty();
                if (m_reports && !titleBlurred) {
                    plan.note = QStringLiteral("no blur item of %1 holds the rows above the %2 corner, %3,%4 %5x%6; the window has: %7")
                    .arg(m_settings.effect, i == 0 ? QStringLiteral("top left") : QStringLiteral("top right"))
                    .arg(above.x()).arg(above.y()).arg(above.width()).arg(above.height())
                    .arg(describeMarks());
                }
            }

            // KWin's own only: it is known what that makes of the settings, and that it takes
            // all that it blurs of a window as one rectangle. If that is all of the window anyway, it
            // can just as well have the borders in it.
            if (titleBlurred && m_settings.kwin && !blursContent(window)) {
                const RectF contents = window->contentsRect();
                plan.reach = std::min<qreal>(m_settings.reach(), contents.height() / 2);
                plan.borders = {RectF(0, contents.top(), contents.left(), contents.height()),
                                RectF(contents.right(), contents.top(), window->width() - contents.right(), contents.height()),
                                RectF(0, contents.bottom(), window->width(), window->height() - contents.bottom())};
            }

            for (int i = 0; i < 4; ++i) {
                if (radius[i] <= 0) {
                    continue;
                }
                if (!titleBlurred) {
                    if (blurMayReach(square(i, i < 2 ? plan.surface.top() : plan.surface.bottom() - radius[i]))) {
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
        void planDecorationBlur(EffectWindow *window, const Look &look, CornerPlan &plan)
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
            if (!blurMayReach(area)) {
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
                return blurMayReach(RectF(i % 2 == 0 ? area.left() : area.right() - radius, i < 2 ? area.top() : area.bottom() - radius, radius, radius));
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
            const bool scaled = !qFuzzyCompare(data.xScale(), 1.0) && !qFuzzyCompare(data.yScale(), 1.0);
            const bool translated = data.xTranslation() || data.yTranslation();
            return (scaled || translated || (mask & Effect::PAINT_WINDOW_TRANSFORMED) || effects->activeFullScreenEffect()) && !window->data(WindowForceBlurRole).toBool();
        }

        // The rule KWin's blur follows for windows that are being animated, and others with it
        bool blurSkipped(EffectWindow *window, bool maximized, int mask, const WindowPaintData &data) const
        {
            if (window->data(WindowForceBlurRole).toBool()) {
                return false;
            }
            const bool transformed = (mask & Effect::PAINT_WINDOW_TRANSFORMED) || data.xScale() != 1 || data.yScale() != 1 || data.xTranslation() != 0 || data.yTranslation() != 0;
            return effects->activeFullScreenEffect() || (transformed && !(m_settings.blursAnimated && maximized && !window->property("minimized").toBool()));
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

        // Works out where everything is on a screen, if any of it has changed
        void arrange(Layout &layout, const State &state, EffectWindow *window, qreal scale, const WindowPaintData &data) const
        {
            const CornerPlan &plan = state.plan;
            WindowItem *windowItem = window->windowItem();
            const QPointF position = windowItem->position();
            const QPointF scaling(data.xScale(), data.yScale());
            const QPointF translation(data.xTranslation(), data.yTranslation());
            if (layout.plan == state.version && layout.position == position && layout.scale == scale && layout.scaling == scaling && layout.translation == translation) {
                return;
            }
            layout = Layout();
            layout.plan = state.version;
            layout.position = position;
            layout.scale = scale;
            layout.scaling = scaling;
            layout.translation = translation;

            SurfaceItem *surface = windowItem->surfaceItem();
            if (!surface) {
                return;
            }
            const QPointF origin = snapped(position, scale);
            // A rectangle in physical pixels relative to the window, placed on screen
            const auto onScreen = [&](const RectF &rect) {
                return RectF(origin.x() + translation.x() * scale + rect.x() * scaling.x(),
                             origin.y() + translation.y() * scale + rect.y() * scaling.y(),
                             rect.width() * scaling.x(), rect.height() * scaling.y());
            };
            QPointF offset;
            for (Item *item = surface; item && item != windowItem; item = item->parentItem()) {
                offset += snapped(item->position(), scale);
            }
            const RectF box = onScreen(RectF(offset, snappedSize(surface->size(), scale)));
            const RectF outline = onScreen(RectF(QPointF(), snappedSize(window->frameGeometry().size(), scale)));
            const qreal radiusScale = std::min(scaling.x(), scaling.y());
            const BorderRadius boxRadius = surface->borderRadius().scaled(scale).rounded().scaled(radiusScale);

            // The squares at the four corners of a rounded rectangle
            const auto cornerSquares = [&layout](int first, const RectF &rect, const std::array<qreal, 4> &radius) {
                for (int i = 0; i < 4; ++i) {
                    const qreal x = i % 2 == 0 ? rect.left() : rect.right() - radius[i];
                    const qreal y = i < 2 ? rect.top() : rect.bottom() - radius[i];
                    layout.squares[first + i] = RectF(x, y, radius[i], radius[i]).roundedOut();
                }
            };
            const std::array<qreal, 4> radius{boxRadius.topLeft(), boxRadius.topRight(), boxRadius.bottomLeft(), boxRadius.bottomRight()};
            cornerSquares(0, box, radius);
            layout.box = box;
            layout.boxRadius = radius;

            if (!plan.decorationBlur.isEmpty()) {
                // Just where the decoration paints it, which need not be on whole pixels.
                // All of a window is on them, and so is the radius that KWin rounds it with.
                RectF unplaced = plan.decorationBlur.scaled(scale);
                qreal unscaledRadius = plan.decorationBlurRadius * scale;
                if (!plan.decorationPaints) {
                    unplaced = RectF(unplaced.rounded());
                    unscaledRadius = std::round(unscaledRadius);
                }
                const RectF blurred = onScreen(unplaced);
                const qreal r = std::min({unscaledRadius * radiusScale, blurred.width() / 2, blurred.height() / 2});
                cornerSquares(ContentCorners, blurred, {r, r, r, r});
                layout.decorationBlur = blurred;
                layout.decorationBlurRadius = r;
            }
            // Blur effects scale the title bar's rectangle as a whole, which at
            // fractional scales can round differently than the surface does.
            const qreal blurEnd = (window->y() + translation.y() + window->contentsRect().top() * scaling.y()) * scale;
            const int titleBottom = int(std::min(std::round(blurEnd), std::floor(box.top())));

            for (int i = 0; i < Borders; ++i) {
                if (!plan.borders[i].isEmpty()) {
                    layout.borders[i] = onScreen(RectF(plan.borders[i].scaled(scale).rounded())).rounded();
                }
            }
            // With the window scaled, the edges of the content cover only a part of a pixel
            const Rect inside(QPoint(std::ceil(box.left() - 0.01), 0), QPoint(std::floor(box.right() + 0.01), std::floor(box.bottom() + 0.01)));
            if (Rect &border = layout.borders[Left]; !border.isEmpty() && border.right() < inside.left()) {
                border.setRight(inside.left());
            }
            if (Rect &border = layout.borders[Right]; !border.isEmpty() && border.left() > inside.right()) {
                border.setLeft(inside.right());
            }
            if (Rect &border = layout.borders[Bottom]; !border.isEmpty() && border.top() > inside.bottom()) {
                border.setTop(inside.bottom());
            }
            layout.reach = plan.reach * scale * scaling.y();

            const Rect frame = outline.rounded();
            // Some effects go by whole logical pixels, and leave out a row right next to the content
            // where that is not on whole ones, or two of them while the window is scaled
            const int skip = plan.blursBorders() ? 0 : scaling != QPointF(1, 1) ? 2 : scale != std::round(scale) ? 1 : 0;
            layout.skip = skip;
            for (int i = 0; i < ContentCorners; ++i) {
                const bool left = i % 2 == 0, top = i < 2;
                const Rect &border = layout.borders[i % 2], &below = layout.borders[Bottom];
                const bool carries = plan.corners[i] == Corner::Continue || plan.corners[i] == Corner::Blur;
                if (!carries && border.isEmpty()) {
                    continue;
                }
                // where they meet
                const int x = !border.isEmpty() ? (left ? border.right() : border.left()) : int(std::round(left ? box.left() : box.right()));
                const int y = top ? titleBottom : !below.isEmpty() ? below.top() : int(std::round(box.bottom()));
                const Rect &square = layout.squares[i];
                Layout::Meeting &at = layout.meetings[i];
                at.corner = !carries || square.isEmpty() ? Rect(x, y, 0, 0)
                                                         : Rect(QPoint(left ? x : square.left(), top ? y : square.top()), QPoint(left ? square.right() : x, top ? square.bottom() : y));

                // What there is next to it. Of a border that another effect has blurred only two rows are
                // of use: some of them light up the edge of the window, and that light is not to be seen
                // again in the corner.
                const bool others = !plan.blursBorders();
                const auto near = [skip](int size) {
                    return std::clamp(size - skip, 0, 2);
                };
                if (top) {
                    const int rows = std::min(std::max(at.corner.height(), 1), y - skip - frame.top());
                    const int from = border.isEmpty() ? at.corner.left() : std::min(border.left(), at.corner.left());
                    const int to = border.isEmpty() ? at.corner.right() : std::max(border.right(), at.corner.right());
                    at.rows = Rect(from, y - skip - rows, to - from, std::max(rows, 0));
                } else if (others) {
                    at.rows = Rect(at.corner.left(), y + skip, at.corner.width(), near(frame.bottom() - y));
                }
                if (others) {
                    const int columns = near(left ? x - frame.left() : frame.right() - x);
                    at.columns = Rect(left ? x - skip - columns : x + skip, at.corner.top(), columns, at.corner.height());
                }
            }
        }

        // How big what is copied for a corner is at most, in a framebuffer that is `turned` or not
        static QSize sizeNextTo(const Layout &layout, bool turned)
        {
            QSize size(0, 0);
            for (const auto &[corner, rows, columns] : layout.meetings) {
                size = size.expandedTo(around(rows, columns).size());
            }
            return turned ? size.transposed() : size;
        }

        // Both of them, and what is between them
        static Rect around(const Rect &one, const Rect &other)
        {
            return one.isEmpty() ? other : other.isEmpty() ? one : one.united(other);
        }

        // Copies parts of the framebuffer that is painted on, pixel by pixel, all of them at once:
        // KWin's own blitFromFramebuffer() changes the framebuffer and back for each. Like that
        // one, this paints them where OpenGL ES is too old to copy. Returns whether it could be
        // done.
        bool copyParts(const Tools &tools, const RenderTarget &renderTarget, const GLFramebuffer &target, std::span<const Part> parts) const
        {
            if (!tools.blits) {
                const Filtered screen(*renderTarget.texture(), GL_NEAREST);
                Steps steps;
                steps.next(Steps::Copy, *renderTarget.texture(), target);
                for (const auto &[from, to] : parts) {
                    steps.add(Rect(to, from.size()), from);
                }
                return steps.run(tools.step, m_settings);
            }
            const GLFramebuffer *screen = GLFramebuffer::currentFramebuffer();
            // OpenGL counts the rows from the bottom
            const int height = screen->size().height();
            const int targetHeight = target.size().height();
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.handle());
            for (const auto &[from, to] : parts) {
                glBlitFramebuffer(from.left(), height - from.bottom(), from.right(), height - from.top(),
                                  to.x(), targetHeight - to.y() - from.height(), to.x() + from.width(), targetHeight - to.y(),
                                  GL_COLOR_BUFFER_BIT, GL_NEAREST);
            }
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, screen->handle());
            return true;
        }

        // Saves what the framebuffer shows right now at each of `behind` that is not empty. Returns
        // which row of the shelf it is on, or -1 if that could not be done.
        int saveBackground(const Tools &tools, Shelf &shelf, const std::array<Rect, AllCorners> &behind, const RenderTarget &renderTarget) const
        {
            QSize size(0, 0);
            for (const Rect &rect : behind) {
                size = size.expandedTo(rect.size());
            }
            const int row = shelf.take(formatOf(renderTarget), size);
            if (row < 0) {
                return -1;
            }
            QVarLengthArray<Part, AllCorners> parts;
            for (int i = 0; i < AllCorners; ++i) {
                if (!behind[i].isEmpty()) {
                    parts.append({behind[i], shelf.place(row, i)});
                }
            }
            return copyParts(tools, renderTarget, *shelf.copy.framebuffer, parts) ? row : -1;
        }

        // Blurs what is behind the borders, where that is not done yet or has changed. That is before
        // anything of the window is painted over it, and all of them are done at once. Returns whether
        // any of them is repainted now.
        bool blurBorders(Tools &tools, ViewState &own, const Layout &layout, const Placement &place, const RenderTarget &renderTarget, qreal scale, const Region &deviceRegion)
        {
            Kept &kept = own.kept;
            std::array<Rect, Borders> device;
            std::array<bool, Borders> repainted{};
            const auto repaintNext = [&](int i) {
                effects->addRepaint(RectF(layout.borders[i]).scaled(1.0 / scale).roundedOut());
            };
            // What was blurred is not for where the border is now. One that is not repainted now
            // is next, and only once: one that is hidden never is.
            const auto drop = [&](int i) {
                kept.blurred[i] = false;
                if (!repainted[i] && !device[i].isEmpty()) {
                    repaintNext(i);
                }
            };
            for (int i = 0; i < Borders; ++i) {
                device[i] = place.onDevice(layout.borders[i]);
                repainted[i] = touches(deviceRegion, device[i]);
                if (kept.areas[i] != device[i]) {
                    kept.areas[i] = device[i];
                    drop(i);
                }
            }
            if (std::ranges::none_of(repainted, std::identity())) {
                return false;
            }
            const GLenum format = formatOf(renderTarget);
            own.context.enter();
            Workbench &bench = tools.on(renderTarget);
            if (!kept.copy.texture && bench.spare.texture) {
                std::swap(kept.copy, bench.spare);
                m_changes.tell(); // for another one, see stock()
            }
            if (kept.allocate(format, device, sizeNextTo(layout, place.turned))) {
                for (int i = 0; i < Borders; ++i) {
                    drop(i);
                }
            }
            if (!kept.copy.valid()) {
                return true;
            }

            // KWin repaints all of a border when something changes behind it, see prepare(). With
            // less than that, something changed on top, or in a corner that reaches into it, and
            // what was blurred before is still right. If there is none, it is made from what is
            // there for now: around what is repainted, that is a finished frame with the window on it.
            std::array<bool, Borders> due{};
            // All of it but for a pixel, that is, should KWin round it another way than this does.
            for (int i = 0; i < Borders; ++i) {
                const Rect inner = device[i].adjusted(1, 1, -1, -1);
                const bool all = holds(deviceRegion, inner.isEmpty() ? device[i] : inner);
                due[i] = repainted[i] && (all || !kept.blurred[i]);
                if (due[i] && !all) {
                    repaintNext(i);
                }
            }
            if (std::ranges::none_of(due, std::identity())) {
                return true;
            }

            // KWin blurs in logical pixels, and this in physical ones. Every step more reaches
            // twice as far. Each step is half as big as the one before, and all of them are below
            // each other.
            const int levels = std::clamp(m_settings.iterations + std::max(int(std::round(std::log2(scale))), 0), 1, Steps::MostLevels);
            std::array<std::array<Rect, Borders>, Steps::MostLevels> cells;
            QSize size(0, 0);
            for (int level = 0; level < levels; ++level) {
                for (int i = 0; i < Borders; ++i) {
                    if (due[i]) {
                        const QSize half = (kept.strips[i].size() / (2 << level)).expandedTo(QSize(1, 1));
                        cells[level][i] = Rect(QPoint(0, size.height()), half);
                        size = QSize(std::max(size.width(), half.width()), size.height() + half.height());
                    }
                }
            }
            Atlas &atlas = bench.atlas;
            if (!atlas.allocate(format, size)) {
                return true;
            }

            const Filtered screen(*renderTarget.texture(), GL_LINEAR);
            Steps steps;
            int turn = 0; // whose it is of the two that take turns
            const auto forEachDue = [&](Steps::Way way, auto function) {
                GLTexture &source = turn == 0 ? *renderTarget.texture() : *atlas.copies[(turn - 1) % 2].texture;
                steps.next(way, source, way == Steps::Last ? *kept.copy.framebuffer : *atlas.copies[turn % 2].framebuffer);
                ++turn;
                for (int i = 0; i < Borders; ++i) {
                    if (due[i]) {
                        function(i);
                    }
                }
            };
            forEachDue(Steps::Down, [&](int i) {
                // which are upright on the screen, if they are at the side, but not in here
                const RectF area(device[i].translated(-place.toDevice));
                steps.add(cells[0][i], place.inFramebuffer(area.topLeft()), place.inFramebuffer(area.bottomRight()), Kept::liesDown(device[i]) != place.turned, RectF(place.inFramebuffer(device[i])));
            });
            for (int level = 1; level < levels; ++level) {
                forEachDue(Steps::Down, [&](int i) {
                    steps.add(cells[level][i], cells[level - 1][i]);
                });
            }
            for (int level = levels - 1; level > 0; --level) {
                forEachDue(Steps::Up, [&](int i) {
                    steps.add(cells[level - 1][i], cells[level][i]);
                });
            }
            forEachDue(Steps::Last, [&](int i) {
                steps.add(kept.strips[i], cells[0][i]);
            });
            if (steps.run(tools.step, m_settings)) {
                for (int i = 0; i < Borders; ++i) {
                    kept.blurred[i] = kept.blurred[i] || due[i];
                }
            }
            return true;
        }

        // Finds out what has to be copied of what the corners of the content carry on, which the blur
        // effect is about to make next to them. Only what is being repainted is taken, as elsewhere
        // the framebuffer still holds a finished frame with the window on it. In most frames that is
        // nothing. If the blur is `strength` strong only, this keeps what is there now as well, see
        // kPatchFragment.
        void findNextToCorners(Paint &paint, const Tools &tools, ViewState &own, const Placement &place, const RenderTarget &renderTarget, qreal scale, const Region &deviceRegion, qreal strength) const
        {
            Kept &kept = own.kept;
            if (std::exchange(kept.strength, strength) != strength) {
                kept.shows = {};
            }
            std::array<std::array<Rect, 2>, ContentCorners> next;
            std::array<Rect, ContentCorners> all;
            bool any = false;
            for (int i = 0; i < ContentCorners; ++i) {
                const Layout::Meeting &at = own.layout.meetings[i];
                next[i] = {place.onDevice(at.rows), place.onDevice(at.columns)};
                all[i] = around(next[i][0], next[i][1]);
                if (!all[i].isEmpty()) {
                    all[i] = place.inFramebuffer(all[i]);
                    any = any || kept.shows[i] != all[i] || repainted(place, deviceRegion, at.rows) || repainted(place, deviceRegion, at.columns);
                }
            }
            if (!any) {
                return;
            }
            own.context.enter();
            kept.allocate(formatOf(renderTarget), kept.areas, sizeNextTo(own.layout, place.turned));
            if (!kept.copy.valid()) {
                return;
            }
            for (int i = 0; i < ContentCorners; ++i) {
                if (all[i].isEmpty()) {
                    continue;
                }
                const QPoint at = kept.place(i);
                const bool covered = std::ranges::all_of(next[i], [&deviceRegion](const Rect &one) {
                    return one.isEmpty() || holds(deviceRegion, one);
                });
                if (covered || kept.shows[i] != all[i]) {
                    paint.next.append({all[i], at});
                    if (!covered) {
                        // take a proper one next frame
                        effects->addRepaint(RectF(around(next[i][0], next[i][1]).translated(-place.toDevice)).scaled(1.0 / scale).roundedOut());
                    }
                } else {
                    for (const Rect &one : next[i]) {
                        for (const Rect &rect : deviceRegion.rects()) {
                            if (const Rect part = rect.intersected(one); !part.isEmpty()) {
                                const Rect from = place.inFramebuffer(part);
                                paint.next.append({from, at + from.topLeft() - all[i].topLeft()});
                            }
                        }
                    }
                }
                // Until it is copied there is nothing
                paint.shows[i] = all[i];
                kept.shows[i] = Rect();
            }
            if (strength < 1) {
                auto behind = paint.next;
                for (Part &part : behind) {
                    part.to += kept.toBehind();
                }
                copyParts(tools, renderTarget, *kept.copy.framebuffer, behind);
            }
        }

        // How much of what is behind the window is seen through each corner of the content, compared
        // with how much is seen through what fills the rest of the corner. The window's opacity
        // comes on top of what either of them has. For what it is good for see kPatchFragment.
        static std::array<qreal, ContentCorners> seenThrough(const State &state, qreal opacity)
        {
            std::array<qreal, ContentCorners> through{};
            if (const qreal fill = 1 - opacity * state.fillOpacity; fill > 0.001) {
                for (int i = 0; i < ContentCorners; ++i) {
                    through[i] = (1 - opacity * state.contentOpacity[i]) / fill;
                }
            }
            return through;
        }

        // Where what is painted at some place is taken from, in one of the two directions
        struct From {
            qreal offset = 0;
            qreal factor = 1;

            qreal operator()(qreal at) const
            {
                return offset + factor * at;
            }

            // What a border shows is laid out over what is next to it, mirrored, so that the two come
            // out the same where they meet. That is at `edge`, and `outwards` is the way from there
            // into the border: 1 to the right or down, -1 to the left or up. It can have fewer rows
            // than the `length` of what is next to it. Then they are stretched, from the middle of
            // the first one to the middle of the last. And `skip` of them are left out.
            static From mirrored(int edge, int outwards, int size, int length, int skip)
            {
                const qreal stretch = length > size && length > 1 ? (size - 1.0) / (length - 1.0) : 1.0;
                return {edge * (1 + stretch) + outwards * (0.5 * (1 - stretch) + skip), -stretch};
            }

            // The same for the `more` rows after those. They go back from the last one to the first.
            static From back(int edge, int outwards, int size, int length, int more)
            {
                const int last = std::max(std::min(size, length), 1) - 1;
                const qreal stretch = qreal(last) / more;
                return {edge * (1 - stretch) + outwards * (0.5 + last + (length - 0.5) * stretch), stretch};
            }
        };

        // Adds what is behind the borders that are blurred here, and behind the corners of the content
        // that carry on what is next to them, so that the fill around the curve comes out just like
        // what it lies against. That is the title bar or the border below on one side, and the border
        // at the side on the other, which are not blurred as one: it goes smoothly from one to the
        // other. And so does a border at the side that is blurred here, towards both of its ends.
        static void addMeetings(Patches &patches, const Kept &kept, const Layout &layout, const Placement &place, const Region &deviceRegion, const std::array<qreal, ContentCorners> &through)
        {
            const auto add = [&](const Rect &area, const Curve &curve, int way, qreal through, int source, const From &x, const From &y) {
                place.forEachPart(deviceRegion, area, [&](const Rect &part) {
                    const bool turned = source < Borders ? Kept::liesDown(kept.areas[source]) : place.turned;
                    patches.add(part, curve, way, through, turned, inKept(kept, source, place, QPointF(x(part.left()), y(part.top()))), inKept(kept, source, place, QPointF(x(part.right()), y(part.bottom()))));
                });
            };
            for (int i = 0; i < ContentCorners; ++i) {
                const bool left = i % 2 == 0, top = i < 2;
                const auto &[corner, rows, columns] = layout.meetings[i];
                const Rect &border = layout.borders[i % 2];
                if (!repainted(place, deviceRegion, around(corner, border))) {
                    continue;
                }
                // Each of the two is there, or was blurred here or copied, as far as it is on the screen
                const bool stripAtSide = kept.blurred[i % 2], stripBelow = !top && kept.blurred[Bottom];
                const bool copied = !kept.shows[i].isEmpty();
                const int width = (stripAtSide ? kept.areas[i % 2] : copied ? place.onDevice(columns) : Rect()).width();
                const int height = (stripBelow ? kept.areas[Bottom] : copied ? place.onDevice(rows) : Rect()).height();

                // Behind an opaque surface it goes a pixel further in than the edge as computed here:
                // the renderer places the surface on the pixel grid on its own, and a pixel it covers
                // less than all of that got nothing here would be a rim of the sharp background along
                // the curve.
                const Curve curve = through[i] > 0.01 ? Curve::corner(layout.box, i, layout.boxRadius[i])
                                                      : Curve::corner(layout.box.adjusted(1, 1, -1, -1), i, std::max(layout.boxRadius[i] - 1, 0.0));

                // With a strong blur there is next to nothing of the border at the side in the corner:
                // it goes on for a lot longer until it has turned into that
                const bool both = width > 0 && (height <= 0 || layout.reach < 8 * corner.height());
                if (width > 0) {
                    const int way = Patches::Behind + Patches::AtSide + (stripAtSide ? Patches::Plain : 0) + (height <= 0 ? Patches::Alone : 0);
                    const int source = stripAtSide ? i % 2 : Borders + i;
                    if (stripAtSide) {
                        // this half of the border itself
                        const int half = border.height() / 2;
                        add(Rect(border.left(), top ? border.top() : border.top() + half, border.width(), top ? half : border.height() - half), curve, way, through[i], source, From(), From());
                    }
                    if (both) {
                        add(corner, curve, way, through[i], source, From::mirrored(left ? corner.left() : corner.right(), left ? -1 : 1, width, corner.width(), layout.skip), From());
                    }
                }
                if (height > 0) {
                    const int way = Patches::Behind + (stripBelow ? Patches::Plain : 0);
                    const int source = stripBelow ? Bottom : Borders + i;
                    const int edge = top ? corner.top() : corner.bottom(), outwards = top ? -1 : 1;
                    const From mirrored = From::mirrored(edge, outwards, height, corner.height(), layout.skip);
                    add(corner, curve, way + (both ? 0 : Patches::Alone), through[i], source, From(), mirrored);
                    if (stripAtSide && width > 0) {
                        // and the end of the border
                        add(Rect(border.left(), corner.top(), border.width(), corner.height()), curve, way, through[i], source, From(), mirrored);
                        if (const int more = int(std::ceil(layout.reach)) - corner.height(); more > 0) {
                            add(Rect(border.left(), top ? corner.bottom() : corner.top() - more, border.width(), more), curve, way, through[i], source, From(), From::back(edge, outwards, height, corner.height(), more));
                        }
                    }
                }
            }
            if (kept.blurred[Bottom]) {
                add(layout.borders[Bottom], Curve{QPointF(0, layout.box.bottom() - 1), QPointF(0, 1)}, Patches::Behind + Patches::Plain + Patches::Alone, 0, Bottom, From(), From());
            }
        }

        // Where `point` of the screen layout lies in the texture: in the strip of a border, or, with
        // Borders added to its number, in what is copied for a corner
        static QVector2D inKept(const Kept &kept, int source, const Placement &place, const QPointF &point)
        {
            if (source < Borders) {
                const QPointF within = point + QPointF(place.toDevice) - QPointF(kept.areas[source].topLeft());
                return kept.copy.coordinate(QPointF(kept.strips[source].topLeft()) + (Kept::liesDown(kept.areas[source]) ? within.transposed() : within));
            }
            const RectF shown(kept.shows[source - Borders]);
            const QPointF at = place.inFramebuffer(point);
            // It can reach past the edge of the screen, where there was nothing to copy
            const QPointF within(std::clamp(at.x(), shown.left(), shown.right()) - shown.left(), std::clamp(at.y(), shown.top(), shown.bottom()) - shown.top());
            return kept.copy.coordinate(QPointF(kept.place(source - Borders)) + within);
        }

        // ROUNDEDCONTENT_DEBUG=1 says, when it changes, what is done at the corners, and why
        static void report(State &state, const Layout &layout, const Placement &place, EffectWindow *window, bool maximized, const Region &deviceRegion)
        {
            static const char *const names[4] = {"top left", "top right", "bottom left", "bottom right"};
            const CornerPlan &plan = state.plan;

            // Which corners of the decoration's blur are cut and why the others are not
            if (!plan.decorationBlur.isEmpty()) {
                QString report;
                for (int i = 0; i < 4; ++i) {
                    const int corner = ContentCorners + i;
                    const char *why = nullptr;
                    if (plan.corners[corner] != Corner::Cut) {
                        why = "meets the content, or no blur reaches it";
                    } else if (layout.squares[corner].isEmpty()) {
                        why = "no square";
                    } else if (!touches(deviceRegion, place.onDevice(layout.squares[corner]))) {
                        why = "not repainted now";
                    }
                    report += QStringLiteral(" %1: %2;").arg(QString::fromLatin1(names[i]), why ? QStringLiteral("NOT cut (%1)").arg(QString::fromLatin1(why)) : QStringLiteral("cut"));
                }
                report += QStringLiteral(" [%1 %2,%3 %4x%5, radius %6, content top %7, scale %8, region %9]")
                .arg(plan.decorationPaints ? QStringLiteral("title bar") : QStringLiteral("window"))
                .arg(plan.decorationBlur.x()).arg(plan.decorationBlur.y())
                .arg(plan.decorationBlur.width()).arg(plan.decorationBlur.height())
                .arg(plan.decorationBlurRadius)
                .arg(window->contentsRect().top()).arg(layout.scale)
                .arg(deviceRegion == Region::infinite() ? QStringLiteral("all") : QStringLiteral("part"));
                if (state.report != report) {
                    state.report = report;
                    qWarning().noquote() << "roundedcontent:" << window->caption() << report;
                }
            }

            // The same for the corners of the content of a maximized window: what
            // was decided for each, and what it was decided from
            if (maximized && !plan.surface.isEmpty()) {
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
                QString report;
                for (int i = 0; i < 4; ++i) {
                    report += QStringLiteral(" %1: %2;").arg(QString::fromLatin1(names[i]), QString::fromLatin1(verdict(plan.corners[i])));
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
                report += QStringLiteral(" [frame %1x%2, contents %3,%4 %5x%6, surface at %7,%8, radius %9]")
                .arg(window->width()).arg(window->height())
                .arg(contents.x()).arg(contents.y()).arg(contents.width()).arg(contents.height())
                .arg(plan.surface.x()).arg(plan.surface.y())
                .arg(layout.boxRadius[0] / layout.scale);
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
        }

        Changes &m_changes;
        PerContext<Tools> m_tools;
        BlurSettings m_settings; // as refreshSettings() last found them
        QElapsedTimer m_settingsAge;
        QDateTime m_settingsModified;
        qint64 m_settingsSize = -1;
        bool m_settingsRead = false;
        std::vector<RectF> m_marks; // of the window that is being looked at, see findMarks()
        bool m_marksSeen = false;   // some window had one, see blurMayReach()
        bool m_news = false;        // see takeNews()
        bool m_enabled = true;
        bool m_failed = false; // see prepare()
        bool m_missed = false; // something was painted before there was all that it takes, see prepareSome()
        uint64_t m_version = 0; // counts the plans
        const bool m_reports = qEnvironmentVariableIsSet("ROUNDEDCONTENT_DEBUG"); // see report()
    };

    class RoundedContentEffect : public Effect
    {
        Q_OBJECT

    public:
        RoundedContentEffect()
        {
            // before anything else, so that KWin never calls it by another table
            RunningKWin::self().adopt(this, functions());

            readParts();
            // The rest comes right after this, once KWin has loaded all of its effects: the one
            // that blurs can be a later one
            m_changes.soon.setSingleShot(true);
            connect(&m_changes.soon, &QTimer::timeout, this, &RoundedContentEffect::catchUp);
            m_changes.tell();
            connect(effects, &EffectsHandler::windowAdded, this, &RoundedContentEffect::follow);
            const QList<EffectWindow *> windows = effects->stackingOrder();
            for (EffectWindow *window : windows) {
                follow(window);
            }
            listen(effects, "desktopChanged", this, "desktopChanged(KWin::VirtualDesktop*,KWin::VirtualDesktop*,KWin::EffectWindow*,KWin::LogicalOutput*)");
            listen(effects, "desktopChanging", this, "desktopChanging(KWin::VirtualDesktop*,QPointF,KWin::EffectWindow*,KWin::LogicalOutput*)");
            connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *window) {
                std::erase_if(m_takenAlong, [window](const auto &one) {
                    return one.second == window;
                });
                // Quietly: the items that are taken out of the window can reach past it, where it
                // got smaller right before it was closed, and then it gets another bounding
                // rectangle. An animation effect listens for that. When such an effect is ended,
                // with compositing, with KWin or on its own, the windows that it still animates
                // away are deleted from within its destructor, and what it would look at in
                // response is half gone. That was a crash. Nobody needs to know: the window is
                // deleted right after this.
                const QSignalBlocker quiet(window);
                if (const auto it = m_known.find(window); it != m_known.end()) {
                    m_treated -= it->second->treated;
                    m_last = {};
                    m_known.erase(it);
                }
            });
            connect(effects, &EffectsHandler::viewRemoved, this, [this](RenderView *view) {
                for (const auto &[window, known] : m_known) {
                    m_cornerBlur.forgetView(known->blur, view);
                }
                m_cornerBlur.forgetView(view);
                if (m_view == view) {
                    m_view = nullptr;
                }
            });
        }

        ~RoundedContentEffect() override
        {
            if (effects) {
                for (const auto &[window, known] : m_known) {
                    release(*known);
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
            allChanged();
            catchUp();
            effects->addRepaintFull();
        }

        // KWin asks this before every frame, and leaves an effect that is not
        // active out of painting it altogether. This one is active only while there
        // is a window that it is for, see lookOf(), and for the one frame more that
        // it takes to undo what was done to those that it is not for any more.
        bool isActive() const override
        {
            if (m_treated == 0 && std::exchange(m_changes.any, false)) {
                m_wanted = false;
                for (const auto &[window, known] : m_known) {
                    if (known->watch.stale && !window->isDeleted()) {
                        known->watch.follow();
                        known->watch.stale = lookOf(window).has_value();
                        m_wanted = m_wanted || known->watch.stale;
                    }
                }
            }
            return m_treated > 0 || m_wanted;
        }

        void prePaintScreen(ScreenPrePaintData &data) override
        {
            m_view = data.view;
            m_standing = {};
            if (effects->activeFullScreenEffect()) { // KWin counts what slides the desktops as one
                findStanding(data.screen);
            }
            if (m_cornerBlur.settingsDue()) {
                m_changes.tell(); // for once this frame is painted
            }
            effects->prePaintScreen(data);
        }

        void prePaintWindow(RenderView *view, EffectWindow *window, WindowPrePaintData &data) override
        {
            // A window that is closing keeps what it had: the decoration may not say any more how it
            // looks, and the closing animation shows the window as it was while it was there.
            if (Known *known = find(window)) {
                if (!window->isDeleted()) {
                    const bool painted = std::exchange(known->watch.painted, false);
                    known->repainted = known->repainted || painted;
                    if (known->watch.stale || known->watch.deaf || !(known->watch.basis == Basis::of(window))) {
                        refresh(*known);
                    } else if (painted && known->seesContent) {
                        updateCornerFill(*known);
                        updateGapFill(*known);
                    }
                }
                // A window that is translucent hides nothing below it from being painted, so none
                // is made to be. ROUNDEDCONTENT_FORCE_TRANSLUCENT=1 has all of them be, as this
                // once did.
                static const bool forceTranslucent = qEnvironmentVariableIsSet("ROUNDEDCONTENT_FORCE_TRANSLUCENT");
                if (forceTranslucent && known->treated) {
                    data.setTranslucent();
                }
            }
            Effect::prePaintWindow(view, window, data);
        }

        PaintResult paintWindow(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data) override
        {
            if (m_standing.window == window) {
                m_standing.window = nullptr; // what is painted from here on is in front of it
                // KWin has set this for all windows, to have them blurred while the desktops slide.
                // An animation that was not over yet when they began to, that of maximizing the
                // window say, takes it back at its end.
                if (m_standing.wallpaper && !window->data(WindowForceBlurRole).toBool()) {
                    window->setData(WindowForceBlurRole, true);
                }
            } else if (m_standing.window && (data.xTranslation() != 0 || data.yTranslation() != 0) && data.xScale() == 1 && data.yScale() == 1) {
                return paintBehind(renderTarget, viewport, window, mask, deviceRegion, data);
            }
            return paintIt(renderTarget, viewport, window, mask, deviceRegion, data);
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

        // Scene items that colour in the four corners of a maximised window. The
        // decoration cannot do that itself: KWin has it paint around the content, and
        // these are within it.
        //
        // Where the title bar is opaque they lie on top of the content and hide its corners, by as
        // much of every pixel as they would be cut off. That looks just the same, whatever the
        // content is like, and is a lot cheaper: the content is left square, and opaque if it is,
        // so KWin does not have to run its rounded corner shader and blend for all of it. Nor is
        // there an edge between two things of the same colour that each cover a part of a pixel,
        // which came out a level or two off, and took another look at the screen in every frame to
        // put right. Otherwise they sit behind the client surface, and only show where its border
        // radius has cut it away, as what is behind the window has to show through them.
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
            bool shown = false;  // only while the window is maximized, see hide()
        };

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
        struct PlainFill {
            std::array<std::unique_ptr<ImageItem>, 4> items; // top, bottom, left, right
            SurfaceItem *surface = nullptr;
            QColor color;  // what `image` was made for
            QImage image;  // a single pixel of it, as QPainter paints it
            bool shown = false;
        };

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
            // The one at the top and the one at the bottom, each in a single item: every
            // item takes KWin time in every frame, no matter how little there is in it
            std::array<std::unique_ptr<ImageItem>, 2> items;
            SurfaceItem *surface = nullptr;
            QRectF geometry;
            int width = 0; // of the content, in physical pixels
            int radius = 0;
            qreal scale = 0;
            QColor color;
            QColor topColor;
            bool shown = false; // see hide()
        };

        // All that there is to know of a window with a decoration
        struct Known {
            Known(EffectWindow *window, Changes &changes)
                : window(window)
                , watch(window, changes)
            {
            }

            EffectWindow *const window;
            Watch watch;
            std::optional<Look> look; // nothing if the window is not for this effect
            bool treated = false;     // something was done to it that is not undone yet, see release()
            bool repainted = true;    // its content is another one than when `matched` was last asked for
            bool seesContent = false; // some of this depends on what the application paints
            CornerFill cornerFill;
            PlainFill gapFill;  // see gapsOf()
            PlainFill seamFill; // see updateSeams()
            bool scaled = false; // an animation makes it larger or smaller than it is
            RectF covers; // where it was last painted, if no animation did anything to it
            ContentLines contentLines;
            CornerBlur::State blur;
            MatchedBlack matched;
        };

        // Null for a window that has no decoration
        Known *find(EffectWindow *window) const
        {
            // It is asked for one window several times in a row
            if (m_last.first != window) {
                const auto it = m_known.find(window);
                m_last = {window, it == m_known.end() ? nullptr : it->second.get()};
            }
            return m_last.second;
        }

        void follow(EffectWindow *window)
        {
            listen(window, "windowDecorationChanged", this, "decorationChanged()");
            if (window->decoration() && !window->isDeleted() && !find(window)) {
                m_last = {};
                Known &known = *m_known.emplace(window, std::make_unique<Known>(window, m_changes)).first->second;
                connect(&known.watch, &Watch::urgent, this, [this, &known] {
                    if (!known.window->isDeleted()) {
                        refresh(known);
                    }
                });
            }
        }

        // The window that says so has another decoration than before, or has one now, or none any
        // more.
        //
        // What is left of the one before goes at once, and what is there for the new one is seen to
        // as soon as KWin has given everything its new place, see Watch::reshaped(). When a window
        // goes to fullscreen or comes back, KWin takes a picture of it right after that, and fades
        // from there to how the window looks from then on. With the corners of the maximized window
        // still in that picture, they were there until the end of the animation.
        Q_SLOT void decorationChanged()
        {
            if (auto *window = qobject_cast<EffectWindow *>(sender())) {
                follow(window);
                if (Known *known = find(window); known && !window->isDeleted()) {
                    if (window->decoration()) {
                        known->watch.follow();
                        known->watch.changed();
                    } else {
                        refresh(*known);
                    }
                }
            }
        }

        void allChanged()
        {
            for (const auto &[window, known] : m_known) {
                known->watch.changed();
            }
        }

        // Does what does not have to be done in the middle of a frame, as soon as KWin has nothing
        // else to do. That is right after something has changed, and so nearly always before it is
        // painted. What a frame finds not done yet it does itself, see prePaintWindow().
        void catchUp()
        {
            QElapsedTimer time;
            time.start();
            bool all = false; // at once, as KWin takes a lot longer for its own part of it
            if (m_cornerBlur.settingsDue() && m_cornerBlur.refreshSettings()) {
                all = true;
                allChanged();
                effects->addRepaintFull();
            }
            m_changes.any = false; // first, as something of this can have it be so again
            for (const auto &[window, known] : m_known) {
                if (known->watch.stale && !window->isDeleted()) {
                    if (!all && time.nsecsElapsed() > 200'000) {
                        m_changes.tell(); // on from here, if it is not time for a frame now
                        return;
                    }
                    refresh(*known);
                }
            }
            if (const std::optional<int> wait = m_cornerBlur.prepareSome(); wait && !m_changes.soon.isActive()) {
                m_changes.soon.start(*wait);
            }
            if (m_cornerBlur.takeNews()) {
                allChanged();
            }
        }

        // Works out anew what is done to a window, and does it
        void refresh(Known &known)
        {
            EffectWindow *window = known.window;
            known.watch.stale = false; // first, as something of this can have it be so again
            known.watch.follow();
            known.watch.basis = Basis::of(window);
            known.look = lookOf(window);
            if (!known.look) {
                release(known);
                return;
            }
            known.repainted = true;
            if (!known.treated) {
                known.treated = true;
                ++m_treated;
                followSize(window);
            }
            // Corners that are painted over need not be cut off, see CornerFill
            const bool covered = updateCornerFill(known);
            round(window, covered ? 0 : known.look->radius);
            updateGapFill(known);
            updateContentLines(known);
            if (known.scaled) {
                updateSeams(known, true);
            }
            m_cornerBlur.prepare(known.blur, known.watch, window, *known.look);
            if (m_cornerBlur.takeNews()) {
                allChanged();
            }
        }

        PaintResult paintIt(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            // Nothing of the window is painted yet, no blur behind it either.
            Known *known = find(window);
            if (known) {
                const bool asItIs = data.xTranslation() == 0 && data.yTranslation() == 0 && data.xScale() == 1 && data.yScale() == 1 && data.opacity() == 1;
                known->covers = asItIs ? window->frameGeometry() : RectF();
            }
            CornerBlur::Paint paint;
            const bool any = known && known->treated
                && m_cornerBlur.begin(paint, known->blur, m_view, renderTarget, viewport, window, known->look && known->look->maximized, mask, deviceRegion, data);
            // The previous one comes back afterwards, as painting can nest.
            const QScopedValueRollback previous(m_painting, any ? &paint : nullptr);
            return effects->paintWindow(renderTarget, viewport, window, mask, deviceRegion, data);
        }

        PaintResult draw(RenderDevice *device, const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            const RunningKWin &kwin = RunningKWin::self();
            Known *known = find(window);
            if (!known || !known->treated) {
                return kwin.drawWindow(this, device, renderTarget, viewport, window, mask, deviceRegion, data);
            }
            // The blur effects come before this one in the chain: they are done
            if (m_painting && m_painting->window == window && m_painting->target == GLFramebuffer::currentFramebuffer()) {
                m_cornerBlur.finish(*m_painting, known->blur, m_view, renderTarget, viewport, deviceRegion, data);
            }

            const bool scaled = window->opacity() * data.opacity() == 1 && (data.xScale() != 1 || data.yScale() != 1);
            if (known->scaled != scaled) {
                updateSeams(*known, scaled);
            }

            // Everything else this effect does to a window is done in the window's
            // own scene items, which is also what screenshots paint. What is left
            // is to have the screen show those the way they are meant to look. That is for
            // all of the window, not only for its content: the title bar, the
            // fill and the content have to keep matching each other.
            if (renderTarget.framebuffer() && !m_partsOff.rim) {
                const std::shared_ptr<ColorDescription> &screen = renderTarget.colorDescription();
                const std::shared_ptr<ColorDescription> &matched = known->matched.get(screen, window, data.brightness(), std::exchange(known->repainted, false));
                if (matched != screen) {
                    return kwin.drawWindow(this, device, RenderTarget(renderTarget.framebuffer(), matched), viewport, window, mask, deviceRegion, data);
                }
            }
            return kwin.drawWindow(this, device, renderTarget, viewport, window, mask, deviceRegion, data);
        }

        // The window that is taken along when another desktop is switched to, on each screen, as
        // those can have desktops of their own
        Q_SLOT void desktopChanged(KWin::VirtualDesktop *, KWin::VirtualDesktop *, KWin::EffectWindow *with, KWin::LogicalOutput *screen)
        {
            m_takenAlong[screen] = with;
        }

        // The same, while the fingers are still on the touchpad
        Q_SLOT void desktopChanging(KWin::VirtualDesktop *, QPointF, KWin::EffectWindow *with, KWin::LogicalOutput *screen)
        {
            m_takenAlong[screen] = with;
        }

        // Looks for a maximized window that stays where it is while the desktops slide, see
        // paintBehind(). Of several it is the topmost one.
        void findStanding(const LogicalOutput *screen)
        {
            const auto along = m_takenAlong.find(screen);
            const QList<EffectWindow *> windows = effects->stackingOrder();
            for (auto it = windows.crbegin(); it != windows.crend(); ++it) {
                EffectWindow *window = *it;
                if (window->screen() != screen || !(window->isOnAllDesktops() || (along != m_takenAlong.end() && along->second == window))) {
                    continue;
                }
                const Known *known = find(window);
                if (!known || !known->treated || !known->look || window->isDeleted() || !window->decoration() || !window->decoration()->window()->isMaximized() || !window->windowItem()->isVisible()) {
                    continue;
                }
                const bool opaque = window->opacity() == 1;
                if (opaque && known->look->fill.alpha() == 255) {
                    continue; // nothing is to be seen through its title bar
                }
                m_standing.window = window;
                m_standing.screen = screen;
                // Its content hides what is behind it, if that is opaque. The blur around it, and
                // that of the windows behind it, takes in some of this all the same, but nothing
                // from as far away as this.
                if (const SurfaceItem *surface = window->windowItem()->surfaceItem(); surface && opaque && known->covers == window->frameGeometry()) {
                    constexpr qreal far = 256;
                    const RectF inside = surface->rect().adjusted(far, far, -far, -far);
                    if (!inside.isEmpty() && surface->opaque().contains(inside)) {
                        m_standing.hidden = surface->mapToScene(inside);
                    }
                }
                return;
            }
        }

        // When another desktop is switched to, KWin slides everything that is on it into view, the
        // wallpaper as well, with a black gap in between. Only a window that is taken along stays in
        // its place, and one that is on all desktops. If that is maximized, its title bar and its
        // borders are all that the rest can be seen through, and they took on the colours of
        // whatever went by behind them. The last of that is the gap. It is about as high as the title
        // bar, and slows down to a stop right behind it, which made that a lot darker for a moment.
        //
        // So nothing slides behind such a window. What is on the one desktop fades into what is on
        // the other, all of it in its place. The wallpaper, which is the same for all of them, just
        // stays.
        PaintResult paintBehind(const RenderTarget &renderTarget, const RenderViewport &viewport, EffectWindow *window, int mask, const Region &deviceRegion, WindowPaintData &data)
        {
            if (m_standing.wallpaper == window // KWin has it painted once for each of the desktops
                || !deviceRegion.intersects(viewport.deviceRect())) { // nothing of that one is in sight
                return PaintResult(true);
            }
            const QPointF moved(data.xTranslation(), data.yTranslation());
            const qreal opacity = data.opacity();
            const auto putBack = qScopeGuard([&] {
                data.setXTranslation(moved.x());
                data.setYTranslation(moved.y());
                data.setOpacity(opacity);
            });
            data.setXTranslation(0);
            data.setYTranslation(0);

            const Region region = Region(viewport.deviceRect()).subtracted(Region(viewport.mapToDeviceCoordinates(m_standing.hidden).rounded()));
            if (window->isDesktop() && window->isOnAllDesktops()) {
                m_standing.wallpaper = window;
            } else {
                // The windows of the one desktop are there in full until those of the other are, so
                // that nothing changes in between where both look the same. KWin takes half of the
                // time for the last tenth of the way, and by then this is over.
                const QSizeF screen = m_standing.screen->geometry().size();
                const qreal away = std::abs(moved.x()) / screen.width() + std::abs(moved.y()) / screen.height();
                data.setOpacity(opacity * std::clamp((0.9 - away) / 0.4, 0.0, 1.0));
                if (data.opacity() == 0 || !region.intersects(viewport.mapToDeviceCoordinatesAligned(window->expandedGeometry()))) {
                    return PaintResult(true);
                }
            }
            return paintIt(renderTarget, viewport, window, mask, region, data);
        }

        // Which of the things this effect does on top of rounding the content
        // are not to be done, for finding out which of them costs time: the
        // "Disable" entry in the "Effect-roundedcontent" group of kwinrc is a
        // list of
        //   corners  everything to do with blur: the corners it is cut at
        //   fill     the colour behind the corners of maximized windows
        //   lines    the shadow lines along the top and the bottom of the content
        //   rim      what keeps the edge of the content from showing against a title
        //            bar of the same colour, see matchBlack()
        // and is read when KWin is told to reconfigure, so with
        //   kwriteconfig6 --file kwinrc --group Effect-roundedcontent --key Disable corners,fill
        //   qdbus6 org.kde.KWin /KWin reconfigure
        // there is no need to log in again.
        void readParts()
        {
            const KConfig config(effects->config()->name(), KConfig::NoGlobals);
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
        void release(Known &known)
        {
            if (!known.treated) {
                return;
            }
            known.treated = false;
            --m_treated;
            const Item *container = known.window->windowItem()->windowContainer();
            disconnect(container, &Item::sizeChanged, container, &Item::boundingRectChanged);
            if (SurfaceItem *item = known.window->windowItem()->surfaceItem()) {
                item->setBorderRadius(BorderRadius());
            }
            known.cornerFill = CornerFill();
            known.gapFill = PlainFill();
            known.seamFill = PlainFill();
            known.contentLines = ContentLines();
            known.seesContent = false;
            m_cornerBlur.forget(known.blur, known.watch, known.window);
        }

        // Takes items out of sight. They are kept, as a window that was maximized or
        // restored is likely to be so again: making them anew and uploading their images made
        // such a frame longer.
        //
        // They get no size, too. To KWin a window is as big as everything in it together, and that
        // goes for what is not shown as well. An animation fits the picture that it fades from to
        // that: a window that was restored trailed the title bar and the border that it had when it
        // was maximized.
        static void hide(ImageItem *item)
        {
            if (item) {
                item->setVisible(false);
                item->setSize(QSizeF(0, 0));
            }
        }

        template<typename Items>
        static void hide(Items &own)
        {
            if (std::exchange(own.shown, false)) {
                for (const std::unique_ptr<ImageItem> &item : own.items) {
                    hide(item.get());
                }
            }
        }

        // To be called once they have their size and their place
        template<typename Items>
        static void show(Items &own)
        {
            if (!std::exchange(own.shown, true)) {
                for (const std::unique_ptr<ImageItem> &item : own.items) {
                    if (item) {
                        item->setVisible(true);
                    }
                }
            }
        }

        // How much of each pixel in the top left corner is outside of the curve, as KWin's rounded
        // corner shader has it. The other corners are the same, mirrored.
        const std::vector<qreal> &cornerShares(int radius)
        {
            if (int(m_cornerShares.size()) != radius * radius) {
                m_cornerShares.resize(radius * radius);
                for (int y = 0; y < radius; ++y) {
                    for (int x = 0; x < radius; ++x) {
                        const qreal dx = x + 0.5 - radius;
                        const qreal dy = y + 0.5 - radius;
                        const qreal length = std::hypot(dx, dy);
                        const qreal width = (std::abs(dx) + std::abs(dy)) / length;
                        m_cornerShares[y * radius + x] = 0.5 + (length - radius) / width;
                    }
                }
            }
            return m_cornerShares;
        }

        // The fill for one corner, in the title bar's own colour and opacity.
        //
        // On top of the content it is as much of every pixel as is outside of the curve.
        //
        // Behind it, opaque content hides the fill where it is over it. Translucent content does
        // not: a pixel that has both is less transparent than those around it, and that
        // is a line along the curve. There the fill gets only as much of each pixel as
        // the content leaves of it, so that the pixel is shared between the two as if
        // each was painted onto the background by itself.
        //
        // Content is translucent where the application draws it so, which `content` says
        // for every pixel if there is any such, see ContentAlpha. And all of it is when
        // `opacity`, the window's own, is reduced, which scrolling on the title bar does:
        // KWin applies that to the fill and to the content separately.
        QImage cornerImage(int radius, bool left, bool top, QRgb pixel, bool covers, qreal opacity, const QByteArray &content)
        {
            const std::vector<qreal> &shares = cornerShares(radius);
            QImage image(radius, radius, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < radius; ++y) {
                QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
                const qreal *row = &shares[(top ? y : radius - 1 - y) * radius];
                for (int x = 0; x < radius; ++x) {
                    const qreal uncut = row[left ? x : radius - 1 - x];
                    const qreal contentOpacity = content.isEmpty() ? opacity : opacity * uchar(content[y * radius + x]) / 255.0;
                    qreal share = std::clamp(uncut, 0.0, 1.0);
                    if (!covers && contentOpacity < 1) {
                        // With the content painted over it, this much of the fill
                        // makes up for what the content does not cover, and no more
                        share = share / (1.0 - (1.0 - share) * contentOpacity);
                    } else if (!covers) {
                        // Same test as KWin's rounded corner shader: skip pixels
                        // that the surface still covers completely, a pixel in from
                        // its edge. The renderer puts the surface on the pixel grid
                        // by itself, and where its edge lands half a pixel off from
                        // here, a pixel that it covers only in part and that has
                        // nothing behind it shows the background along the curve, a
                        // rim around the corner. Behind the content it is hidden.
                        const qreal dx = std::abs((left ? x : radius - 1 - x) + 0.5 - radius);
                        const qreal dy = std::abs((top ? y : radius - 1 - y) + 0.5 - radius);
                        share = uncut + std::hypot(dx, dy) / (dx + dy) <= 0.001 ? 0 : 1;
                    }
                    line[x] = share == 0 ? 0 : share == 1 ? pixel : qRgba(qRound(qRed(pixel) * share), qRound(qGreen(pixel) * share), qRound(qBlue(pixel) * share), qRound(qAlpha(pixel) * share));
                }
            }
            return image;
        }

        // See paintedPixel(). Most windows have the same colour.
        QRgb pixelOf(const QColor &color)
        {
            if (m_painted.first != color) {
                m_painted = {color, paintedPixel(color)};
            }
            return m_painted.second;
        }

        // Returns whether they hide the corners of the content, which then has to stay square
        bool updateCornerFill(Known &known)
        {
            EffectWindow *window = known.window;
            const Look &look = *known.look;
            CornerFill &fill = known.cornerFill;
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            const qreal scale = window->screen()->scale();
            const int radius = surface && look.maximized && !m_partsOff.fill ? qRound(look.radius * scale) : 0;
            known.seesContent = false;
            if (radius <= 0) {
                hide(fill);
                return false;
            }

            const QRectF geometry(surface->position(), surface->size());
            const qreal opacity = window->opacity();

            // Snap to physical pixels the same way the renderer snaps the surface.
            const QPoint origin(qRound(geometry.x() * scale), qRound(geometry.y() * scale));
            const QSize size(qRound(geometry.width() * scale), qRound(geometry.height() * scale));
            if (size.width() < 2 * radius || size.height() < 2 * radius) {
                fill = CornerFill(); // no room for them
                return false;
            }
            const bool covers = opacity == 1 && look.fill.alpha() == 255;
            std::array<QRect, 4> squares; // relative to the content
            for (int i = 0; i < 4; ++i) {
                squares[i] = QRect(i % 2 == 0 ? 0 : size.width() - radius, i < 2 ? 0 : size.height() - radius, radius, radius);
            }
            std::array<QByteArray, 4> content;
            if (!covers) {
                known.seesContent = true;
                const ContentAlpha contentAlpha(window, surface, look.fill);
                for (int i = 0; i < 4; ++i) {
                    content[i] = contentAlpha.corner(squares[i], size);
                }
            }
            // the alpha of the content in the middle of each curve
            std::array<int, 4> alphas;
            for (int i = 0; i < 4; ++i) {
                const int in = int(radius * (1 - M_SQRT1_2));
                const int x = i % 2 == 0 ? in : radius - 1 - in;
                const int y = i < 2 ? in : radius - 1 - in;
                alphas[i] = content[i].isEmpty() ? 255 : uchar(content[i][y * radius + x]);
                known.blur.contentOpacity[i] = alphas[i] / 255.0;
            }
            known.blur.fillOpacity = look.fill.alphaF();
            const bool newColor = fill.color != look.fill;
            const bool newContent = fill.content != content;
            if (fill.shown && !newColor && !newContent && fill.surface == surface && fill.geometry == geometry && fill.scale == scale && fill.radius == radius && fill.opacity == opacity && fill.covers == covers) {
                return covers;
            }
            const bool restack = fill.surface != surface || fill.covers != covers;
            // where they are can change without what they look like
            const bool newImages = newColor || newContent || !fill.items[0] || fill.radius != radius || fill.opacity != opacity || fill.covers != covers;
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
                // shows as a run of lines
                QStringList said;
                for (int i = 0; i < 4; ++i) {
                    said << (covers ? QStringLiteral("covered") : content[i].isEmpty() ? QStringLiteral("opaque") : QString::number(alphas[i]));
                }
                qWarning().noquote() << "roundedcontent:" << window->caption() << "corner fill is" << look.fill.name(QColor::HexArgb) << "(#aarrggbb), the content over it has alpha"
                                     << said.join(QStringLiteral(", "));
            }

            for (int i = 0; i < 4; ++i) {
                // A sibling of the surface item, never its child: KWin assumes
                // that all children of a surface item are surface items.
                std::unique_ptr<ImageItem> &item = fill.items[i];
                const bool created = !item;
                if (created) {
                    item = std::make_unique<ImageItem>(surface->parentItem());
                }
                if (created || restack) {
                    if (covers) {
                        item->stackAfter(surface);
                    } else {
                        item->stackBefore(surface);
                    }
                }
                item->setPosition(QPointF(origin + squares[i].topLeft()) / scale);
                item->setSize(QSizeF(radius, radius) / scale);
                if (created || newImages) {
                    item->setImage(cornerImage(radius, i % 2 == 0, i < 2, pixelOf(look.fill), covers, opacity, content[i]));
                }
            }
            show(fill);
            return covers;
        }

        // What the content leaves of the room for it, in physical pixels and out to whole ones,
        // relative to the frame. They reach `under` the content by a pixel, so that nothing is left
        // between them however the renderer rounds. The content is painted over it.
        //
        // That pixel would show through content that is translucent, or that
        // of a window that is faded, see cornerImage(), and where a corner of the
        // content is cut off, as a line with nothing around it, or twice as dark as
        // the corner's own fill if that is translucent. So there they only meet, on
        // the pixels that the renderer rounds to.
        static std::array<QRectF, 4> gapsOf(const RectF &contents, const QPointF &position, const QSizeF &size, qreal scale, bool under)
        {
            RectF room = contents.scaled(scale);
            RectF content = RectF(position, size).scaled(scale);
            if (!under) {
                // not the size of `content`, which is worked out from its edges: that can be
                // a hair too small, and then it is rounded to the pixel before
                room = RectF(QPointF(std::round(room.left()), std::round(room.top())), QPointF(std::round(room.right()), std::round(room.bottom())));
                const QPointF from(std::round(content.left()), std::round(content.top()));
                content = RectF(from, QSizeF(std::round(size.width() * scale), std::round(size.height() * scale)));
            }
            constexpr qreal slack = 0.25; // what the content may be off by and leave nothing to see
            const int more = under ? 1 : 0;
            std::array<QRectF, 4> gaps;
            if (content.top() - room.top() > slack) {
                gaps[0] = QRectF(QPointF(std::floor(room.left()), std::floor(room.top())), QPointF(std::ceil(room.right()), std::ceil(content.top()) + more));
            }
            if (room.bottom() - content.bottom() > slack) {
                gaps[1] = QRectF(QPointF(std::floor(room.left()), std::floor(content.bottom()) - more), QPointF(std::ceil(room.right()), std::ceil(room.bottom())));
            }
            const qreal middleTop = std::floor(std::max(content.top(), room.top())), middleBottom = std::ceil(std::min(content.bottom(), room.bottom()));
            if (content.left() - room.left() > slack && middleBottom > middleTop) {
                gaps[2] = QRectF(QPointF(std::floor(room.left()), middleTop), QPointF(std::ceil(content.left()) + more, middleBottom));
            }
            if (room.right() - content.right() > slack && middleBottom > middleTop) {
                gaps[3] = QRectF(QPointF(std::floor(content.right()) - more, middleTop), QPointF(std::ceil(room.right()), middleBottom));
            }
            return gaps;
        }

        void updateGapFill(Known &known)
        {
            EffectWindow *window = known.window;
            const Look &look = *known.look;
            PlainFill &fill = known.gapFill;
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            if (!surface || m_partsOff.fill) {
                fill = PlainFill();
                return;
            }
            const qreal scale = window->screen()->scale();
            // Both relative to the frame: the surface item is placed in the window
            // container, which lies at the frame's top left.
            QPointF offset;
            for (Item *item = surface->parentItem(); item && item != window->windowItem()->windowContainer(); item = item->parentItem()) {
                offset += item->position();
            }
            const auto isAny = [](const std::array<QRectF, 4> &gaps) {
                return std::any_of(gaps.begin(), gaps.end(), [](const QRectF &gap) {
                    return !gap.isEmpty();
                });
            };
            const QPointF position = surface->position() + offset;
            std::array<QRectF, 4> gaps = gapsOf(window->contentsRect(), position, surface->size(), scale, false);
            if (look.maximized && window->opacity() == 1 && look.fill.alpha() == 255) {
                const std::array<QRectF, 4> under = gapsOf(window->contentsRect(), position, surface->size(), scale, true);
                // the pixels are only looked at if there is a gap at all, which is hardly ever
                if (isAny(gaps) || isAny(under)) {
                    known.seesContent = true;
                    if (!ContentAlpha(window, surface, look.fill).seeThroughAtEdges()) {
                        gaps = under;
                    }
                }
            }
            if (!isAny(gaps)) {
                hide(fill);
                return;
            }

            std::array<QRectF, 4> rects;
            for (int i = 0; i < 4; ++i) {
                rects[i] = QRectF(gaps[i].topLeft() / scale - offset, gaps[i].size() / scale);
            }
            fillBehind(surface, fill, rects, look.fill);
        }

        // Has items behind the content where `rects` are, relative to what the content is placed
        // in, in the colour of the decoration
        void fillBehind(SurfaceItem *surface, PlainFill &fill, const std::array<QRectF, 4> &rects, const QColor &color)
        {
            if (fill.image.isNull() || fill.color != color) {
                fill.image = QImage(1, 1, QImage::Format_ARGB32_Premultiplied);
                *reinterpret_cast<QRgb *>(fill.image.scanLine(0)) = pixelOf(color);
                fill.color = color;
            }
            const bool newSurface = fill.surface != surface;
            fill.surface = surface;
            fill.shown = true;
            for (int i = 0; i < 4; ++i) {
                std::unique_ptr<ImageItem> &item = fill.items[i];
                if (rects[i].isEmpty()) {
                    hide(item.get());
                    continue;
                }
                // A sibling of the surface item, as the corner fill's are
                if (!item || newSurface) {
                    if (!item) {
                        item = std::make_unique<ImageItem>(surface->parentItem());
                    }
                    item->stackBefore(surface);
                }
                item->setPosition(rects[i].topLeft());
                item->setSize(rects[i].size());
                if (item->image().cacheKey() != fill.image.cacheKey()) {
                    item->setImage(fill.image);
                }
                item->setVisible(true);
            }
        }

        // While a window is scaled the edges of its content are not on the edges of pixels. KWin's
        // shader for round corners softens them then, all the way from corner to corner. Between
        // the content and the border of a maximized window that let through what is behind the
        // window, as a line that came and went from frame to frame. So for as long as that goes on,
        // there is some of the border's colour behind the content along its edges.
        //
        // Not where that would show through the content: when it is translucent, or fades with all
        // of the window.
        void updateSeams(Known &known, bool scaled)
        {
            known.scaled = scaled;
            SurfaceItem *surface = known.window->windowItem()->surfaceItem();
            const qreal radius = surface ? surface->borderRadius().topLeft() : 0;
            if (!scaled || radius <= 0 || !known.look || !known.look->maximized || m_partsOff.fill || ContentAlpha(known.window, surface, known.look->fill).seeThroughAtEdges()) {
                hide(known.seamFill);
                return;
            }
            const QRectF content(surface->position(), surface->size());
            const QSizeF across(content.width() - 2 * radius, radius);
            const QSizeF along(radius, content.height() - 2 * radius);
            // the corners have theirs already, see CornerFill
            fillBehind(surface, known.seamFill, {
                QRectF(QPointF(content.left() + radius, content.top()), across),
                QRectF(QPointF(content.left() + radius, content.bottom() - radius), across),
                QRectF(QPointF(content.left(), content.top() + radius), along),
                QRectF(QPointF(content.right() - radius, content.top() + radius), along),
            }, known.look->fill);
        }

        // A line in an image that is as wide as the content and as high as the line's ends reach,
        // which follow the corners of the content. Made the way Darkly makes its own line, as
        // what is left of a rounded rectangle once the same one, moved by the thickness of the
        // line, is taken out.
        QImage contentLine(int width, int radius, int thickness, bool top, const QColor &color)
        {
            const int height = radius + thickness;
            auto &[end, endColor] = m_lineEnds[top ? 0 : 1];
            if (end.width() != radius + 1 || end.height() != height || endColor != color) {
                endColor = color;
                end = QImage(radius + 1, height, QImage::Format_ARGB32_Premultiplied);
                end.fill(Qt::transparent);
                const QRectF content(0, 0, 4 * height, 4 * height); // the image shows a corner of it
                QPainter painter(&end);
                painter.setRenderHint(QPainter::Antialiasing);
                painter.setPen(Qt::NoPen);
                painter.setBrush(color);
                painter.drawRoundedRect(content, radius, radius);
                painter.setBrush(Qt::black);
                painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
                painter.drawRoundedRect(content.translated(0, thickness), radius, radius);
            }
            QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
            for (int y = 0; y < height; ++y) {
                const QRgb *from = reinterpret_cast<const QRgb *>(end.constScanLine(y));
                QRgb *to = reinterpret_cast<QRgb *>(image.scanLine(top ? y : height - 1 - y));
                std::copy_n(from, radius, to);
                std::fill(to + radius, to + width - radius, from[radius]);
                std::reverse_copy(from, from + radius, to + width - radius);
            }
            return image;
        }

        void updateContentLines(Known &known)
        {
            EffectWindow *window = known.window;
            const Look &look = *known.look;
            ContentLines &lines = known.contentLines;
            SurfaceItem *surface = window->windowItem()->surfaceItem();
            if (!surface || m_partsOff.lines || !look.line.isValid()) {
                hide(lines);
                return;
            }

            // Snapped to physical pixels the same way the renderer snaps the surface
            const qreal scale = window->screen()->scale();
            const QRectF geometry(surface->position(), surface->size());
            const QPoint origin(qRound(geometry.x() * scale), qRound(geometry.y() * scale));
            const QSize size(qRound(geometry.width() * scale), qRound(geometry.height() * scale));
            const int radius = qRound(surface->borderRadius().topLeft() * scale);
            const int thickness = std::max(qRound(scale), 1); // a logical pixel, but never a blurred one
            const int height = radius + thickness;
            if (size.width() <= 2 * radius || size.height() < 2 * height) {
                lines = ContentLines(); // no room for them
                return;
            }

            const bool newSurface = lines.surface != surface;
            const bool newImages = !lines.items[0] || lines.width != size.width() || lines.radius != radius || lines.scale != scale || lines.color != look.line || lines.topColor != look.topLine;
            if (lines.shown && !newSurface && !newImages && lines.geometry == geometry) {
                return;
            }
            lines.surface = surface;
            lines.geometry = geometry;
            lines.width = size.width();
            lines.radius = radius;
            lines.scale = scale;
            lines.color = look.line;
            lines.topColor = look.topLine;

            for (const bool top : {true, false}) {
                // A sibling of the surface item, as the corner fill's are, but in front of it
                std::unique_ptr<ImageItem> &item = lines.items[top ? 0 : 1];
                const bool created = !item;
                if (created) {
                    item = std::make_unique<ImageItem>(surface->parentItem());
                }
                if (created || newSurface) {
                    item->stackAfter(surface);
                }
                item->setPosition(QPointF(origin + QPoint(0, top ? 0 : size.height() - height)) / scale);
                item->setSize(QSizeF(size.width(), height) / scale);
                if (created || newImages) {
                    item->setImage(contentLine(size.width(), radius, thickness, top, top ? look.topLine : look.line));
                }
            }
            show(lines);
        }

        mutable Changes m_changes;
        std::unordered_map<EffectWindow *, std::unique_ptr<Known>> m_known;
        mutable std::pair<EffectWindow *, Known *> m_last{}; // see find()
        int m_treated = 0;              // how many of them something was done to
        mutable bool m_wanted = false;  // see isActive()
        struct {
            bool fill = false;
            bool lines = false;
            bool rim = false;
        } m_partsOff;
        // The left end of the line at the top and a pixel of what is between its ends, and in
        // which colour. Then the same for the line at the bottom, also as if it was at the top.
        std::array<std::pair<QImage, QColor>, 2> m_lineEnds;
        std::vector<qreal> m_cornerShares;           // see cornerShares()
        std::pair<QColor, QRgb> m_painted{QColor(), 0}; // see pixelOf()
        CornerBlur m_cornerBlur{m_changes};
        CornerBlur::Paint *m_painting = nullptr; // what paintWindow() has begun
        RenderView *m_view = nullptr;
        // see desktopChanged(). These are only compared with others, never looked into.
        std::map<const LogicalOutput *, const EffectWindow *> m_takenAlong;
        // see findStanding(), all of it for this frame only
        struct {
            const EffectWindow *window = nullptr; // until it is painted
            const LogicalOutput *screen = nullptr;
            RectF hidden; // where nothing can be seen of what is behind it
            const EffectWindow *wallpaper = nullptr; // is painted already, see paintBehind()
        } m_standing;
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
