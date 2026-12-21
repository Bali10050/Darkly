/*
 * Copyright 2014  Martin Gräßlin <mgraesslin@kde.org>
 * Copyright 2014  Hugo Pereira Da Costa <hugo.pereira@free.fr>
 * Copyright 2018  Vlad Zahorodnii <vlad.zahorodnii@kde.org>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License or (at your option) version 3 or any later version
 * accepted by the membership of KDE e.V. (or its successor approved
 * by the membership of KDE e.V.), which shall act as a proxy
 * defined in Section 14 of version 3 of the license.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include "darklydecoration.h"

#include "config-darkly.h"
#include "darkly.h"
#include "darklysettingsprovider.h"

#include "darklybutton.h"

#include "darklyboxshadowrenderer.h"

#include <KDecoration3/DecorationButtonGroup>
#include <KDecoration3/DecorationShadow>
#include <KDecoration3/ScaleHelpers>

#include <KColorScheme>
#include <KColorUtils>
#include <KConfigGroup>
#include <KPluginFactory>
#include <KPluginMetaData>
#include <KSharedConfig>

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDebug>
#include <QLibrary>
#include <QPainter>
#include <QPainterPath>
#include <QPluginLoader>
#include <QTextStream>
#include <QTimer>
#include <QVariantAnimation>
#include <QVersionNumber>

#if DARKLY_HAVE_X11
#include <QX11Info>
#endif

#include <QEvent>

#include <cmath>
#include <vector>

// KCoreAddons has this for the code that it generates for static plugins, and no header
// that declares it
extern void kRegisterStaticPluginFunction(const QString &pluginId, const QString &directory, QStaticPlugin plugin);

namespace
{
// The content below a floating title bar is rounded by a KWin effect, roundedcontent. KWin
// loads an effect only if it was built with the very version that is running: one built
// with 6.8.4 is turned down by master, which is 6.8.80, and the other way round. That
// effect works with both, see RunningKWin there, and a decoration is loaded whatever it
// was built with. So if KWin is going to turn the effect down for its version, it is
// offered from here as a static plugin, the kind that KWin does not check the version of,
// as it has those built in. All else stays with KWin: it loads the effect along with the
// others, if it is enabled in the settings, and asks it whether it can work there.
//
// KWin loads the decoration before the effects, so that is in time.
void offerRoundedContent()
{
    // not in System Settings, where the decoration is loaded for its preview, and not in
    // KWin for X11, which has effects of its own
    if (!QCoreApplication::instance() || !QCoreApplication::instance()->inherits("KWin::ApplicationWayland")) {
        return;
    }
    // KWin was restarted as it kept crashing, and from 6.9 on it leaves out every effect
    // that is not its own then. It takes a static one for its own.
    if (qEnvironmentVariableIntValue("KWIN_RESTART_COUNT") >= 2) {
        return;
    }

    const QString directory = QStringLiteral("kwin/effects/plugins");
    // the plugin's id, which is the base name of its file, see kwineffect/CMakeLists.txt
    const QString name = QStringLiteral("floatingTitlebar");
    const QList<KPluginMetaData> found = KPluginMetaData::findPlugins(directory, [&name](const KPluginMetaData &data) {
        return data.pluginId() == name;
    });
    if (found.isEmpty() || found.first().isStaticPlugin()) {
        return; // it is not installed, or was offered already
    }
    const KPluginMetaData &effect = found.first();

    // What it was built with is at the end of the name of its interface. Only another
    // 6.8 will do for one built with 6.8, up to the version that master has until 6.9.
    const QString interface = QStringLiteral("org.kde.kwin.EffectPluginFactory");
    const QString iid = QPluginLoader(effect.fileName()).metaData().value(QLatin1String("IID")).toString();
    const QVersionNumber built = QVersionNumber::fromString(QStringView(iid).mid(interface.size()));
    const QVersionNumber running = QVersionNumber::fromString(QCoreApplication::applicationVersion());
    if (!iid.startsWith(interface) || built == running || built.majorVersion() != running.majorVersion() || built.minorVersion() != running.minorVersion()) {
        return; // KWin loads it by itself, or is right not to
    }

    QLibrary library(effect.fileName());
    const auto instance = reinterpret_cast<QtPluginInstanceFunction>(library.resolve("qt_plugin_instance"));
    const auto metaData = reinterpret_cast<QtPluginMetaDataFunction>(library.resolve("qt_plugin_query_metadata_v2"));
    if (!instance || !metaData) {
        qWarning() << "Darkly: cannot load" << effect.fileName() << library.errorString();
        return;
    }
    kRegisterStaticPluginFunction(name, directory, QStaticPlugin(instance, metaData));

    // The effects are there already if the decoration was changed to this one while
    // KWin runs. Then nothing else would load it before the next login.
    QObject *effects = QDBusConnection::sessionBus().objectRegisteredAt(QStringLiteral("/Effects"));
    if (effects && KSharedConfig::openConfig(QStringLiteral("kwinrc"))->group(QStringLiteral("Plugins")).readEntry(name + QLatin1String("Enabled"), effect.isEnabledByDefault())) {
        QMetaObject::invokeMethod(effects, "loadEffect", Qt::QueuedConnection, Q_ARG(QString, name));
    }
}
}

K_PLUGIN_FACTORY_WITH_JSON(DarklyDecoFactory, "darkly.json", registerPlugin<Darkly::Decoration>(); registerPlugin<Darkly::Button>(); offerRoundedContent();)

namespace
{
struct ShadowParams {
    ShadowParams()
        : offset(QPoint(0, 0))
        , radius(0)
        , opacity(0)
    {
    }

    ShadowParams(const QPoint &offset, int radius, qreal opacity)
        : offset(offset)
        , radius(radius)
        , opacity(opacity)
    {
    }

    QPoint offset;
    int radius;
    qreal opacity;
};

struct CompositeShadowParams {
    CompositeShadowParams() = default;

    CompositeShadowParams(const QPoint &offset, const ShadowParams &shadow1, const ShadowParams &shadow2)
        : offset(offset)
        , shadow1(shadow1)
        , shadow2(shadow2)
    {
    }

    bool isNone() const
    {
        return qMax(shadow1.radius, shadow2.radius) == 0;
    }

    QPoint offset;
    ShadowParams shadow1;
    ShadowParams shadow2;
};

const CompositeShadowParams s_shadowParams[] = {
    // None
    CompositeShadowParams(),
    // Small
    CompositeShadowParams(QPoint(0, 4), ShadowParams(QPoint(0, 0), 16, 1), ShadowParams(QPoint(0, -2), 8, 0.4)),
    // Medium
    CompositeShadowParams(QPoint(0, 8), ShadowParams(QPoint(0, 0), 32, 0.9), ShadowParams(QPoint(0, -4), 16, 0.3)),
    // Large
    CompositeShadowParams(QPoint(0, 12), ShadowParams(QPoint(0, 0), 48, 0.8), ShadowParams(QPoint(0, -6), 24, 0.2)),
    // Very large
    CompositeShadowParams(QPoint(0, 16), ShadowParams(QPoint(0, 0), 64, 0.7), ShadowParams(QPoint(0, -8), 32, 0.1)),
};

inline CompositeShadowParams lookupShadowParams(int size)
{
    switch (size) {
    case Darkly::InternalSettings::ShadowNone:
        return s_shadowParams[0];
    case Darkly::InternalSettings::ShadowSmall:
        return s_shadowParams[1];
    case Darkly::InternalSettings::ShadowMedium:
        return s_shadowParams[2];
    case Darkly::InternalSettings::ShadowLarge:
        return s_shadowParams[3];
    case Darkly::InternalSettings::ShadowVeryLarge:
        return s_shadowParams[4];
    default:
        // Fallback to the Large size.
        return s_shadowParams[3];
    }
}
}

namespace Darkly
{

using KDecoration3::ColorGroup;
using KDecoration3::ColorRole;

//________________________________________________________________
static int g_sDecoCount = 0;

// window()->isMaximized() tells what was asked for: it changes as soon as the
// window is told to maximize, while the window stays as it was, borders and
// size, until the application has drawn itself at the new size. What is shown
// in between has to be made for the window as it is, so whether it is maximized
// goes along with the borders, which KWin applies together with the new size.
class ShownState : public KDecoration3::DecorationState
{
public:
    std::shared_ptr<KDecoration3::DecorationState> clone() const override
    {
        return std::make_shared<ShownState>(*this);
    }

    bool maximized = false;
};

std::shared_ptr<KDecoration3::DecorationState> Decoration::createState()
{
    return std::make_shared<ShownState>();
}

// Whether the window is asked to look maximized. With a floating title bar that
// is so for every window that lies against an edge of the screen, as nothing can
// float there: one that is maximized in one direction only, and one that is tiled
// to a half or a quarter of the screen, or in a custom tile at its edge. KWin
// gives no edges for tiles that have a gap around them, so those still float.
// KWin's own isMaximized() is true for both directions together only.
static bool askedMaximized(const KDecoration3::DecoratedWindow *window, const InternalSettingsPtr &settings)
{
    return window->isMaximized()
        || (settings->floatingTitlebar() && (window->isMaximizedHorizontally() || window->isMaximizedVertically() || window->adjacentScreenEdges()));
}

// Whether the window is maximized as it is shown now, see askedMaximized()
static bool shownMaximized(const Decoration *decoration)
{
    return std::static_pointer_cast<ShownState>(decoration->currentState())->maximized;
}

// The same, for what isMaximized() is asked for when painting
static bool paintedMaximized(const Decoration *decoration, const InternalSettingsPtr &settings)
{
    return shownMaximized(decoration) && !settings->drawBorderOnMaximizedWindows();
}

// A floating title bar as it is painted: there is a gap between it and the content,
// but for a window that is shown maximized
static QRectF floatingTitleBar(const Decoration *decoration, const InternalSettingsPtr &settings)
{
    const qreal gap = paintedMaximized(decoration, settings) ? 0 : 4;
    return QRectF(0, 0, decoration->size().width(), std::max<qreal>(decoration->borderTop() - gap, 0));
}

// How round the corners of the content are. With a floating title bar those of a
// window that floats are as round as the window's own, and those of one that is shown
// maximized go by the height of the font alone, which makes them a little smaller.
static qreal contentRadius(const Decoration *decoration, const InternalSettingsPtr &settings, qreal windowRadius)
{
    if (!shownMaximized(decoration)) {
        return settings->roundedCorners() ? windowRadius : 0;
    }
    const int radius = settings->otherCornerRadius() < 0 ? settings->cornerRadius() : settings->otherCornerRadius();
    const int spacing = std::max(qRound(QFontMetricsF(decoration->settings()->font()).height() / 8), 1);
    return KDecoration3::snapToPixelGrid(radius * spacing, decoration->window()->scale());
}

// The line along the bottom of a floating title bar, and along the edges of the content
static constexpr QColor EdgeLine(0, 0, 0, 25);

// The highlight along the top of the title bar, and of the content if that is turned on
static constexpr QColor TopHighlight(255, 255, 255, 30);

// Whether there is such a highlight: only on a dark title bar, and if it is enabled
static bool hasTopHighlight(const Decoration *decoration, const InternalSettingsPtr &settings)
{
    return settings->drawHighlight() && qGray(decoration->titleBarColor().rgb()) < 130;
}

// Whether what is behind the window shows through what the decoration paints,
// which is the only thing that blur is there for
static bool paintsTranslucent(const Decoration *decoration, const InternalSettingsPtr &settings)
{
    if (decoration->titleBarColor().alpha() < 255) {
        return true;
    }
    // The borders are in the title bar's colour when the window is shown maximized,
    // and in one of their own otherwise. Those of a window with a floating title
    // bar are not blurred then.
    if (shownMaximized(decoration) || settings->floatingTitlebar()) {
        return false;
    }
    const auto c = decoration->window();
    return c->color(c->isActive() ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame).alpha() < 255;
}

// What a shadow is made for. The shadow's texture holds the corners of the
// window and what lies along its edges, so windows share one only when those
// are the same: with a floating title bar that is the borders, the title bar's
// height and the corner radius, as well as the shadow's own settings.
struct ShadowKey {
    int size = 0;
    int strength = 0;
    QRgb color = 0;
    qreal radius = 0;
    bool shaped = false; // cut to a floating title bar, see shadowMask()
    QMarginsF borders;
    qreal titleHeight = 0;

    bool operator==(const ShadowKey &other) const
    {
        return size == other.size && strength == other.strength && color == other.color && radius == other.radius && shaped == other.shaped
            && borders == other.borders && titleHeight == other.titleHeight;
    }
};

// The shadows that were made, the most lately used last. A window that is
// maximized or moved to a screen edge has other borders, and goes back to the
// shadow it had.
static std::vector<std::pair<ShadowKey, std::shared_ptr<KDecoration3::DecorationShadow>>> g_shadows;
static constexpr size_t MaxShadows = 8;

// What of the window the shadow is cut away under, in the texture: `frame` is
// where the window's frame lies in it, and stands for a frame of any size, as
// KWin stretches the middle row and column of the texture over what is
// between its corners.
//
// Without a floating title bar that is the frame, round at its corners. With
// one it is what shows of the window: the title bar, the borders that the
// decoration paints, and the content, which is rounded at its corners as
// well. The gap between the title bar and the content, and the corners cut
// off the content, show what is behind the window, and so the shadow too.
static QPainterPath shadowMask(const QRectF &frame, const ShadowKey &key)
{
    const qreal outline = key.radius > 0 ? key.radius + 0.5 : 0; // as the frame's own outline is cut
    QPainterPath path;
    if (!key.shaped) {
        path.addRoundedRect(frame, outline, outline);
        return path;
    }

    // the title bar
    QPainterPath bar;
    bar.addRoundedRect(QRectF(frame.left(), frame.top(), frame.width(), key.titleHeight), outline, outline);

    // the borders: the frame below the title bar, as far in as the content
    QPainterPath body;
    body.addRoundedRect(frame, outline, outline);
    QPainterPath below;
    below.addRect(QRectF(frame.left(), frame.top() + key.borders.top(), frame.width(), frame.height() - key.borders.top()));
    body = body.intersected(below);
    const QRectF content = frame.adjusted(key.borders.left(), key.borders.top(), -key.borders.right(), -key.borders.bottom());
    if (!content.isEmpty()) {
        QPainterPath square;
        square.addRect(content);
        body = body.subtracted(square);

        // the content, rounded as the window's corners are
        QPainterPath rounded;
        rounded.addRoundedRect(content, key.radius, key.radius);
        body = body.united(rounded);
    }
    return bar.united(body);
}

//________________________________________________________________
Decoration::Decoration(QObject *parent, const QVariantList &args)
    : KDecoration3::Decoration(parent, args)
    , m_animation(new QVariantAnimation(this))
{
    g_sDecoCount++;
}

//________________________________________________________________
Decoration::~Decoration()
{
    g_sDecoCount--;
    if (g_sDecoCount == 0) {
        // last deco destroyed, clean up shadows
        g_shadows.clear();
    }
}

//________________________________________________________________
void Decoration::setOpacity(qreal value)
{
    if (m_opacity == value)
        return;
    m_opacity = value;
    update();
}

//________________________________________________________________
QColor Decoration::titleBarColor() const
{
    auto c = window();
    if (hideTitleBar())
        return c->color(ColorGroup::Inactive, ColorRole::TitleBar);

    QColor color;
    if (!m_internalSettings->matchInactiveTitleBar() &&
        m_animation->state() == QAbstractAnimation::Running) {
        color = KColorUtils::mix(c->color(ColorGroup::Inactive, ColorRole::TitleBar),
                                 c->color(ColorGroup::Active, ColorRole::TitleBar),
                                 m_opacity);
    } else {
        const ColorGroup group = (c->isActive() || m_internalSettings->matchInactiveTitleBar())
                                 ? ColorGroup::Active : ColorGroup::Inactive;
        color = c->color(group, ColorRole::TitleBar);
    }

    if (m_internalSettings->blurTransparentTitleBar()) {
        const KConfigGroup style = KSharedConfig::openConfig(QStringLiteral("darklyrc"))->group(QStringLiteral("Style"));
        int opacity = style.readEntry("ToolBarOpacity", 100);
        // the style paints the toolbar opaque in inactive windows with OpaqueInactiveWindows
        if (!c->isActive() && style.readEntry("OpaqueInactiveWindows", false))
            opacity = 100;
        color.setAlpha(qRound(qBound(0, opacity, 100) * 255.0 / 100));
    }

    return color;
}
//________________________________________________________________
QColor Decoration::outlineColor() const
{
    auto c(window());
    if (!m_internalSettings->drawTitleBarSeparator())
        return QColor();
    if (m_animation->state() == QAbstractAnimation::Running) {
        QColor color(c->palette().color(QPalette::Highlight));
        color.setAlpha(color.alpha() * m_opacity);
        return color;
    } else if (c->isActive())
        return c->palette().color(QPalette::Highlight);
    else
        return QColor();
}

//________________________________________________________________
QColor Decoration::fontColor() const
{
    auto c = window();
    const bool useActive = c->isActive() || m_internalSettings->matchInactiveTitleBar();
    return c->color(useActive ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Foreground);
}

//________________________________________________________________
bool Decoration::init()
{
    auto c = window();

    // active state change animation
    // It is important start and end value are of the same type, hence 0.0 and not just 0
    m_animation->setStartValue(0.0);
    m_animation->setEndValue(1.0);
    m_animation->setEasingCurve(QEasingCurve::InOutQuad);
    connect(m_animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        setOpacity(value.toReal());
    });

    // KWin has a decoration paint around the content only, not behind it, not on it and
    // not in its blur. With a floating title bar there is something to do in all of these
    // places, which the KWin effect that rounds the content does. How it looks is for the
    // decoration to say, as it has the settings and the colours, and paints what is next
    // to it. The effect goes by these properties and by nothing else:
    //
    //  - darklyContentRadius: how round the corners of the content are. It is there only
    //    with a floating title bar, and the effect leaves a window without it alone.
    //  - darklyShownMaximized: whether the title bar, the borders and the corners of the
    //    content are in one piece, see shownMaximized()
    //  - darklyContentFill: the colour of that piece, which the cut corners are filled
    //    with, or else of the frame. A gap that the content leaves is filled with it too.
    //  - darklyContentLine: the colour of the line along the bottom of the content, not
    //    valid if there are no lines
    //  - darklyContentTopLine: the same for the line along the top, which can look like
    //    the title bar's highlight if that has one
    //  - darklyBlurShape and darklyBlurRadius: the rounded rectangle that blurRegion()
    //    stands for, empty if it is not round. A region is made of whole logical pixels,
    //    so the curve itself, antialiased, is cut by the effect.
    //
    // One goes the other way:
    //
    //  - darklyBordersBlurred: the effect blurs what is behind the borders of this window,
    //    which is maximized. Then they are not to be a part of blurRegion(), see updateBlur().
    //
    // All that changes how the window is painted comes with damaged(), also another state,
    // which apply() says first of all. So they are right before anything else is told.
    const auto tellEffect = [this] {
        if (!m_internalSettings || !m_internalSettings->floatingTitlebar()) {
            setProperty("darklyContentRadius", QVariant());
            return;
        }
        const bool maximized = shownMaximized(this);
        const auto c = window();
        const QColor fill = maximized || borderBottom() < 1 ? titleBarColor() : c->color(c->isActive() ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame);
        const bool round = !maximized && !blurRegion().isEmpty();
        setProperty("darklyShownMaximized", maximized);
        setProperty("darklyContentFill", fill);
        setProperty("darklyContentLine", maximized ? QColor() : EdgeLine);
        QColor topLine = maximized ? QColor() : EdgeLine;
        if (0 && !maximized && hasTopHighlight(this, m_internalSettings)) { // TODO: replace 0 with the future setting, 1 turns it on
            topLine = TopHighlight;
        }
        setProperty("darklyContentTopLine", topLine);
        setProperty("darklyBlurShape", round ? floatingTitleBar(this, m_internalSettings) : QRectF());
        setProperty("darklyBlurRadius", m_scaledCornerRadius);
        setProperty("darklyContentRadius", contentRadius(this, m_internalSettings, m_scaledCornerRadius));
    };
    connect(this, &KDecoration3::Decoration::damaged, this, tellEffect);
    connect(this, &KDecoration3::Decoration::blurRegionChanged, this, tellEffect);

    reconfigure();
    updateTitleBar();
    updateBlur();
    auto s = settings();
    connect(s.get(), &KDecoration3::DecorationSettings::borderSizeChanged, this, &Decoration::recalculateBorders);

    // a change in font might cause the borders to change
    connect(s.get(), &KDecoration3::DecorationSettings::fontChanged, this, &Decoration::recalculateBorders);
    connect(s.get(), &KDecoration3::DecorationSettings::spacingChanged, this, &Decoration::recalculateBorders);

    // buttons
    connect(s.get(), &KDecoration3::DecorationSettings::spacingChanged, this, &Decoration::updateButtonsGeometryDelayed);
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsLeftChanged, this, &Decoration::updateButtonsGeometryDelayed);
    connect(s.get(), &KDecoration3::DecorationSettings::decorationButtonsRightChanged, this, &Decoration::updateButtonsGeometryDelayed);

    // full reconfiguration
    // (the provider goes first, or the first window of all has its borders and its blur
    // made for the settings as they were before)
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, SettingsProvider::self(), &SettingsProvider::reconfigure, Qt::UniqueConnection);
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::reconfigure);
    connect(s.get(), &KDecoration3::DecorationSettings::reconfigured, this, &Decoration::updateButtonsGeometryDelayed);

    connect(window(), &KDecoration3::DecoratedWindow::activeChanged, this, &Decoration::recalculateBorders);
    connect(c, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::recalculateBorders);
    connect(c, &KDecoration3::DecoratedWindow::maximizedHorizontallyChanged, this, &Decoration::recalculateBorders);
    connect(c, &KDecoration3::DecoratedWindow::maximizedVerticallyChanged, this, &Decoration::recalculateBorders);
    connect(c, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateBlur);
    connect(c, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateBlur);
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateBlur);
    // KWin applies the borders first and puts the content between them after that, which
    // it does not tell if the content keeps its size. So once more when it is done.
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateBlur, Qt::QueuedConnection);
    connect(c, &KDecoration3::DecoratedWindow::shadedChanged, this, &Decoration::recalculateBorders);
    connect(c, &KDecoration3::DecoratedWindow::captionChanged, this, [this]() {
        // update the caption area
        update(titleBar());
    });

    connect(c, &KDecoration3::DecoratedWindow::activeChanged, this, &Decoration::updateAnimationState);
    connect(c, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateTitleBar);
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateTitleBar);

    connect(c, &KDecoration3::DecoratedWindow::activeChanged, this, &Decoration::updateBlur);
    connect(c, &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateTitleBar);
    connect(c, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateTitleBar);

    connect(c, &KDecoration3::DecoratedWindow::sizeChanged, this, &Decoration::updateBlur); // recalculate blur region on resize

    connect(c, &KDecoration3::DecoratedWindow::widthChanged, this, &Decoration::updateButtonsGeometry);
    connect(c, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::updateButtonsGeometry);
    connect(c, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::updateButtonsGeometry);
    connect(c, &KDecoration3::DecoratedWindow::shadedChanged, this, &Decoration::updateButtonsGeometry);

    // shade button doesn't resize properly so this is now required
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::updateButtonsGeometryDelayed);

    // the shadow is cut to the borders and the title bar
    connect(this, &KDecoration3::Decoration::bordersChanged, this, &Decoration::createShadow);

    // maximized or restored for real, also where the borders are the same in both
    connect(this, &KDecoration3::Decoration::currentStateChanged, this, &Decoration::updateBlur);
    connect(this, &KDecoration3::Decoration::currentStateChanged, this, &Decoration::createShadow);
    connect(c, &KDecoration3::DecoratedWindow::maximizedChanged, this, &Decoration::createShadow);
    connect(c, &KDecoration3::DecoratedWindow::shadedChanged, this, &Decoration::createShadow);

    // Tiled, or maximized in one direction, or in the other one, instead of in both.
    // KWin does not send maximizedChanged for all of these, and the borders can be
    // the same before and after. These come after recalculateBorders, see above.
    for (const auto changed : {&KDecoration3::DecoratedWindow::maximizedHorizontallyChanged, &KDecoration3::DecoratedWindow::maximizedVerticallyChanged}) {
        connect(c, changed, this, &Decoration::updateBlur);
        connect(c, changed, this, &Decoration::updateTitleBar);
        connect(c, changed, this, &Decoration::updateButtonsGeometry);
        connect(c, changed, this, &Decoration::createShadow);
    }
    connect(c, &KDecoration3::DecoratedWindow::adjacentScreenEdgesChanged, this, &Decoration::createShadow);

    // A tile can come to lie against the screen's edge, or no longer do so, with the
    // window in it, when the gap between tiles is changed. KWin says nothing then,
    // but the window gets another size.
    connect(c, &KDecoration3::DecoratedWindow::sizeChanged, this, [this, c] {
        if (askedMaximized(c, m_internalSettings) != std::static_pointer_cast<ShownState>(nextState())->maximized) {
            recalculateBorders();
        }
    });

    createButtons();
    createShadow();
    tellEffect();
    return true;
}

//________________________________________________________________

void Decoration::updateBlur()
{
    // As the window is shown, not as it was asked to be: a region for the whole
    // window, set while it is not maximized yet, is a square blurred outline
    // around it that lasts until the application has resized.
    const bool maximized = shownMaximized(this);
    const bool floating = m_internalSettings->floatingTitlebar();
    const QColor tbColor = titleBarColor();

    // While something shows through it a floating title bar must not be opaque, so that
    // KWin can blur what is behind it. When the window is painted maximized in an opaque
    // colour nothing does: there is no gap then, and no corner is cut. KWin has to know
    // that, or it goes on painting the title bar and the borders whenever something
    // changes in a window that is hidden behind this one.
    setOpaque(tbColor.alpha() == 255 && (floating ? paintedMaximized(this, m_internalSettings) : maximized));

    // Recalculate the window shape before generating the blur region.
    calculateWindowAndTitleBarShapes(true);

    QRegion region;
    if (!paintsTranslucent(this, m_internalSettings)) {
        // An opaque decoration asks for no blur at all. That also tells the KWin effect
        // that rounds the content not to blur the corners that it fills in the title
        // bar's colour.
    } else if (floating && maximized && property("darklyBordersBlurred").toBool()) {
        // The title bar, and not the borders. KWin's blur effect takes all that it blurs of a
        // window as one rectangle, and with borders all around the content that is the
        // window: KWin then paints and blurs the whole screen whenever something changes
        // behind it, even if nothing of that can be seen. So the KWin effect that rounds the
        // content blurs the borders if it is there. Up to the whole pixel, as the content
        // follows right below and is left out by the blur effect.
        region = QRect(0, 0, qCeil(size().width()), qCeil(borderTop()));
    } else if (floating && !maximized) {
        // The title bar, and no more than that: what is blurred in the gap below it shows,
        // and where the blur ends inside of the title bar shows through it. Its height is
        // in whole pixels of the screen, which the region cannot always be, so it is the
        // most of them that do not reach below the title bar. The corners are cut by the
        // KWin effect, see darklyBlurShape.
        const QRectF titleBar = floatingTitleBar(this, m_internalSettings);
        const qreal scale = window()->scale();
        int height = qFloor(titleBar.height());
        if (std::round((height + 1) * scale) <= std::round(titleBar.height() * scale)) {
            ++height;
        }
        region = QRect(0, 0, qCeil(titleBar.width()), height);
    } else {
        // Blur the complete decoration, including its borders.
        region = QRegion(m_windowPath->toFillPolygon().toPolygon());
    }

    // KWin's blur effects look at the region when it changes. At the same time they look at
    // how much of it lies behind the content, which they leave out, and at what the
    // application wants blurred behind that, which can be all of it. When the window gets
    // another size or other borders, those are not the same any more, but the region can
    // be, above all an empty one. So the effects are told to look again in any case. If not,
    // the blur, and the corners that are cut out of it, would stay where they were.
    if (region != blurRegion()) {
        setBlurRegion(region);
    } else {
        Q_EMIT blurRegionChanged();
    }
}


//________________________________________________________________
bool Decoration::event(QEvent *event)
{
    // Said by the KWin effect while it gets ready to paint, and other effects are not to be
    // told of another region right then
    if (event->type() == QEvent::DynamicPropertyChange && static_cast<QDynamicPropertyChangeEvent *>(event)->propertyName() == "darklyBordersBlurred") {
        QTimer::singleShot(0, this, &Decoration::updateBlur);
    }
    return KDecoration3::Decoration::event(event);
}

//________________________________________________________________
void Decoration::calculateWindowAndTitleBarShapes(const bool windowShapeOnly)
{
    const bool maximized = paintedMaximized(this, m_internalSettings);

if (m_internalSettings->floatingTitlebar()){
    auto c = window();
    auto s = settings();

    const qreal shrinkAmount = !maximized ? 4 : 0;

    // --- Title Bar ---
    if (!windowShapeOnly || c->isShaded()) {
        m_titleRect = floatingTitleBar(this, m_internalSettings);

        // Clear previous path
        m_titleBarPath->clear();

        if (maximized || !s->isAlphaChannelSupported()) {
            m_titleBarPath->addRect(m_titleRect);
        } else {
            m_titleBarPath->addRoundedRect(m_titleRect, m_scaledCornerRadius, m_scaledCornerRadius);
        }
    }

    // --- Window Shape ---
    m_windowPath->clear();

    if (!c->isShaded()) {
        QRect adjustedRect = rect().toRect();
        adjustedRect.setHeight(std::max(adjustedRect.height() - int(shrinkAmount), 0));

        if (s->isAlphaChannelSupported() && !maximized) {
            m_windowPath->addRoundedRect(adjustedRect, m_scaledCornerRadius, m_scaledCornerRadius);
        } else {
            m_windowPath->addRect(adjustedRect);
        }
    } else {
        *m_windowPath = *m_titleBarPath;
    }
} else {
    auto c = window();
    auto s = settings();

    if (!windowShapeOnly || c->isShaded()) {
        // set titleBar geometry and path
        m_titleRect = QRectF(0, 0, size().width(), borderTop());
        m_titleBarPath->clear(); // clear the path for subsequent calls to this function
        if (maximized || !s->isAlphaChannelSupported()) {
            m_titleBarPath->addRect(m_titleRect);

        } else if (c->isShaded()) {
            m_titleBarPath->addRoundedRect(m_titleRect, m_scaledCornerRadius, m_scaledCornerRadius);

        } else {
            QPainterPath clipRect;
            clipRect.addRect(m_titleRect);

            // the rect is made a little bit larger to be able to clip away the rounded corners at the bottom and sides
            m_titleBarPath->addRoundedRect(m_titleRect.adjusted(isLeftEdge() ? -m_scaledCornerRadius : 0,
                                                                isTopEdge() ? -m_scaledCornerRadius : 0,
                                                                isRightEdge() ? m_scaledCornerRadius : 0,
                                                                m_scaledCornerRadius),
                                           m_scaledCornerRadius,
                                           m_scaledCornerRadius);

            *m_titleBarPath = m_titleBarPath->intersected(clipRect);
        }
    }

    // set windowPath
    m_windowPath->clear(); // clear the path for subsequent calls to this function
    if (!c->isShaded()) {
        if (s->isAlphaChannelSupported() && !maximized)
            m_windowPath->addRoundedRect(rect(), m_scaledCornerRadius, m_scaledCornerRadius);
        else
            m_windowPath->addRect(rect());

    } else {
        *m_windowPath = *m_titleBarPath;
    }
}
}

//________________________________________________________________
void Decoration::updateTitleBar()
{
    // The titlebar rect has margins around it so the window can be resized by dragging a decoration edge.
    auto s = settings();
    if (m_internalSettings->floatingTitlebar() && (isLeftEdge() || isRightEdge() || isTopEdge() || isBottomEdge())) {
        // Out to the edges of the screen that the window lies against. The margin
        // stays at the others, as the window can still be resized there.
        const qreal left = isLeftEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_SideMargin;
        const qreal right = isRightEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_SideMargin;
        const qreal top = isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
        setTitleBar(QRectF(left, top, size().width() - left - right, borderTop() - top));
        return;
    }
    const bool maximized = isMaximized();
    const qreal width = maximized ? window()->width() : window()->width() - 2 * s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal height = (maximized || isTopEdge()) ? borderTop() : borderTop() - s->smallSpacing() * Metrics::TitleBar_TopMargin;
    const qreal x = maximized ? 0 : s->smallSpacing() * Metrics::TitleBar_SideMargin;
    const qreal y = (maximized || isTopEdge()) ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
    setTitleBar(QRectF(x, y, width, height));
}

//________________________________________________________________
void Decoration::updateAnimationState()
{
    if (m_internalSettings->animationsEnabled()) {
        auto c = window();
        m_animation->setDirection(c->isActive() ? QAbstractAnimation::Forward : QAbstractAnimation::Backward);
        if (m_animation->state() != QAbstractAnimation::Running)
            m_animation->start();

    } else {
        update();
    }
}

//________________________________________________________________
qreal Decoration::borderSize(bool bottom, qreal scale) const
{
    const qreal pixelSize = KDecoration3::pixelSize(scale);
    const qreal baseSize = std::max<qreal>(pixelSize, KDecoration3::snapToPixelGrid(settings()->smallSpacing(), scale));

    if (m_internalSettings && (m_internalSettings->mask() & BorderSize)) {
        switch (m_internalSettings->borderSize()) {
        case InternalSettings::BorderNone:
            return 0;
        case InternalSettings::BorderNoSides:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize + Metrics::Frame_FrameRadius), scale);
            } else {
                return 0;
            }
        default:
        case InternalSettings::BorderTiny:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize), scale);
            } else {
                return baseSize;
            }
        case InternalSettings::BorderNormal:
            return baseSize * 2;
        case InternalSettings::BorderLarge:
            return baseSize * 3;
        case InternalSettings::BorderVeryLarge:
            return baseSize * 4;
        case InternalSettings::BorderHuge:
            return baseSize * 5;
        case InternalSettings::BorderVeryHuge:
            return baseSize * 6;
        case InternalSettings::BorderOversized:
            return baseSize * 10;
        }

    } else {
        switch (settings()->borderSize()) {
        case KDecoration3::BorderSize::None:
            return 0;
        case KDecoration3::BorderSize::NoSides:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize + Metrics::Frame_FrameRadius), scale);
            } else {
                return 0;
            }
        default:
        case KDecoration3::BorderSize::Tiny:
            if (bottom) {
                return KDecoration3::snapToPixelGrid(std::max(4.0, baseSize), scale);
            } else {
                return baseSize;
            }
        case KDecoration3::BorderSize::Normal:
            return baseSize * 2;
        case KDecoration3::BorderSize::Large:
            return baseSize * 3;
        case KDecoration3::BorderSize::VeryLarge:
            return baseSize * 4;
        case KDecoration3::BorderSize::Huge:
            return baseSize * 5;
        case KDecoration3::BorderSize::VeryHuge:
            return baseSize * 6;
        case KDecoration3::BorderSize::Oversized:
            return baseSize * 10;
        }
    }
}

//________________________________________________________________
void Decoration::reconfigure()
{
    m_internalSettings = SettingsProvider::self()->internalSettings(this);

    setScaledCornerRadius();

    // animation
    m_animation->setDuration(0);

    // borders
    recalculateBorders();

    // shadow
    createShadow();

    updateBlur();
}

//________________________________________________________________
void Decoration::recalculateBorders()
{
    // goes first, so that it is there when the borders made for it are applied
    const bool maximized = askedMaximized(window(), m_internalSettings);
    if (std::static_pointer_cast<ShownState>(nextState())->maximized != maximized) {
        setState([maximized](KDecoration3::DecorationState *state) {
            static_cast<ShownState *>(state)->maximized = maximized;
        });
    }

if (m_internalSettings->floatingTitlebar()){
    const qreal scale = window()->nextScale();
    const bool looksMaximized = maximized && !m_internalSettings->drawBorderOnMaximizedWindows();
    setBorders(bordersFor(scale));

    const qreal extSize = KDecoration3::snapToPixelGrid(settings()->largeSpacing(), scale);
    qreal extSides = 0;
    qreal extBottom = 0;

    if (hasNoBorders()) {
        if (!isMaximizedHorizontally()) extSides = extSize;
        if (!isMaximizedVertically())   extBottom = extSize;
    } else if (hasNoSideBorders() && !isMaximizedHorizontally()) {
        extSides = extSize;
    }

    setResizeOnlyBorders(QMarginsF(extSides, 0, extSides, extBottom));
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
    qreal topLeftRadius = 0;
    qreal topRightRadius = 0;
    qreal bottomLeftRadius = 0;
    qreal bottomRightRadius = 0;

    // A maximized window is square, also at the edges that do not touch the screen's
    if (m_internalSettings->roundedCorners() && !looksMaximized) {
        // Top corners
        if (!isTopEdge()) {
            topLeftRadius = m_scaledCornerRadius;
            topRightRadius = m_scaledCornerRadius;
        }
        // Bottom corners
        if (!isBottomEdge() && !maximized) {
            bottomLeftRadius = m_scaledCornerRadius;
            bottomRightRadius = m_scaledCornerRadius;
        }
    }
#endif
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
    setBorderRadius(KDecoration3::BorderRadius(topLeftRadius, topRightRadius, bottomRightRadius, bottomLeftRadius));
#endif

    if (looksMaximized || !outlinesEnabled()) {
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        setBorderOutline(KDecoration3::BorderOutline()); // no outline
#endif
    } else {
        const QColor frameColor = window()->color(
            window()->isActive() ? ColorGroup::Active : ColorGroup::Inactive,
            ColorRole::Frame);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0) && KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const auto color = maximized
            ? titleBarColor()
            : KColorUtils::mix(frameColor, window()->palette().text().color(), KColorScheme::frameContrast());
#else
        const auto color = maximized
            ? titleBarColor()
            : KColorUtils::mix(frameColor, window()->palette().text().color(), 0.2);
#endif

#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const qreal thickness = std::max(KDecoration3::pixelSize(window()->scale()),
                                         KDecoration3::snapToPixelGrid(1, window()->scale()));
#endif
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const KDecoration3::BorderRadius outlineRadius(
            topLeftRadius, topRightRadius, bottomRightRadius, bottomLeftRadius
        );

        setBorderOutline(KDecoration3::BorderOutline(thickness, color, outlineRadius));
#endif
    }
} else {
    setBorders(bordersFor(window()->nextScale()));

    // extended sizes
    const qreal extSize = KDecoration3::snapToPixelGrid(settings()->largeSpacing(), window()->nextScale());
    qreal extSides = 0;
    qreal extBottom = 0;
    if (hasNoBorders()) {
        if (!isMaximizedHorizontally()) {
            extSides = extSize;
        }
        if (!isMaximizedVertically()) {
            extBottom = extSize;
        }

    } else if (hasNoSideBorders() && !isMaximizedHorizontally()) {
        extSides = extSize;
    }

    setResizeOnlyBorders(QMarginsF(extSides, 0, extSides, extBottom));
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
    qreal bottomLeftRadius = 0;
    qreal bottomRightRadius = 0;

    if (!window()->isMaximized() && hasNoBorders() && m_internalSettings->roundedCorners()) {
        if (!isBottomEdge()) {
            if (!isLeftEdge()) {
                bottomLeftRadius = m_scaledCornerRadius;
            }
            if (!isRightEdge()) {
                bottomRightRadius = m_scaledCornerRadius;
            }
        }
    }
#endif
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
    setBorderRadius(KDecoration3::BorderRadius(0, 0, bottomRightRadius, bottomLeftRadius));
#endif
    if (isMaximized() || !outlinesEnabled()) {
#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        setBorderOutline(KDecoration3::BorderOutline());
#endif
    } else {
        const QColor frameColor = window()->color(
            window()->isActive() ? ColorGroup::Active : ColorGroup::Inactive,
            ColorRole::Frame);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0) && KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const auto color = window()->isMaximized()
            ? titleBarColor()
            : KColorUtils::mix(frameColor, window()->palette().text().color(), KColorScheme::frameContrast());
#else
        const auto color = window()->isMaximized()
            ? titleBarColor()
            : KColorUtils::mix(frameColor, window()->palette().text().color(), 0.2);
#endif

#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const qreal thickness = std::max(KDecoration3::pixelSize(window()->scale()), KDecoration3::snapToPixelGrid(1, window()->scale()));

        qreal bottomLeftRadius = 0;
        qreal bottomRightRadius = 0;

        if (!window()->isMaximized() && (!hasNoBorders() || m_internalSettings->roundedCorners())) {
            bottomLeftRadius = m_scaledCornerRadius;
            bottomRightRadius = m_scaledCornerRadius;
        }
#endif

#if KDECORATION_VERSION >= KDECORATION_VERSION_CHECK(6, 6, 0)
        const auto radius = KDecoration3::BorderRadius(m_scaledCornerRadius, m_scaledCornerRadius, bottomRightRadius, bottomLeftRadius);
        setBorderOutline(KDecoration3::BorderOutline(thickness, color, radius));
#endif
    }
}
}


//________________________________________________________________
void Decoration::createButtons()
{
    m_leftButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Left, this, &Button::create);
    m_rightButtons = new KDecoration3::DecorationButtonGroup(KDecoration3::DecorationButtonGroup::Position::Right, this, &Button::create);
    updateButtonsGeometry();
}

//________________________________________________________________
void Decoration::updateButtonsGeometryDelayed()
{
    QTimer::singleShot(0, this, &Decoration::updateButtonsGeometry);
}

//________________________________________________________________
void Decoration::updateButtonsGeometry()
{
if (m_internalSettings->floatingTitlebar()){
    const auto s = settings();

    // The border of a maximized window is there for the content, the buttons are
    // as far from the edge as they are without it
    const bool maximized = paintedMaximized(this, m_internalSettings);
    const qreal leftBorder = maximized ? 0 : borderLeft();
    const qreal rightBorder = maximized ? 0 : borderRight();

    // adjust button position
    const auto buttonList = m_leftButtons->buttons() + m_rightButtons->buttons();
    for (KDecoration3::DecorationButton *button : buttonList) {
        auto btn = static_cast<Button *>(button);

        // vertical offset reduced to move buttons up
        // (isMaximized() is meant here and below, both directions: it makes up for
        // Button::drawIcon(), which moves the icons down in that state only)
        const int verticalOffset = (isTopEdge() ? s->smallSpacing() * Metrics::TitleBar_TopMargin : 0) + (isMaximized() ? 0 : 1);

        const QSizeF preferredSize = btn->preferredSize();
        const int bHeight = preferredSize.height() + verticalOffset;
        const int bWidth = preferredSize.width();

        btn->setGeometry(QRectF(QPoint(0, 0), QSizeF(bWidth, bHeight)));
        btn->setPadding(QMargins(0, verticalOffset, 0, 0));
        btn->setOffset(QPointF(0, verticalOffset));
        btn->setIconSize(QSizeF(bHeight, bWidth));
    }

    // left buttons
    if (!m_leftButtons->buttons().isEmpty()) {
        // spacing
        m_leftButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        int vPadding = (isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin) + (isMaximized() ? 0 : 1);
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;

        if (isLeftEdge()) {
            // add offsets on the side buttons, to preserve padding, but satisfy Fitts law
            auto button = static_cast<Button *>(m_leftButtons->buttons().front());

            QRectF geometry = button->geometry();
            geometry.adjust(-hPadding, 0, 0, 0);
            button->setGeometry(geometry);
            button->setFlag(Button::FlagFirstInList);
            button->setLeftPadding(hPadding);
            button->setIconSize(button->preferredSize());

            m_leftButtons->setPos(QPointF(0, vPadding));

        } else {
            m_leftButtons->setPos(QPointF(hPadding + leftBorder, vPadding));
        }
    }

    // right buttons
    if (!m_rightButtons->buttons().isEmpty()) {
        // spacing
        m_rightButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        int vPadding = (isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin) + (isMaximized() ? 0 : 1);
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;

        if (isRightEdge()) {
            auto button = static_cast<Button *>(m_rightButtons->buttons().back());

            QRectF geometry = button->geometry();
            geometry.adjust(0, 0, hPadding, 0);
            button->setGeometry(geometry);
            button->setFlag(Button::FlagFirstInList);
            button->setRightPadding(hPadding);
            button->setIconSize(button->preferredSize());

            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width(), vPadding));

        } else {
            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width() - hPadding - rightBorder, vPadding));
        }
    }

    update();
} else {
    const auto s = settings();

    // adjust button position
    const auto buttonList = m_leftButtons->buttons() + m_rightButtons->buttons();
    for (KDecoration3::DecorationButton *button : buttonList) {
        auto btn = static_cast<Button *>(button);

        const int verticalOffset = (isTopEdge() ? s->smallSpacing() * Metrics::TitleBar_TopMargin : 0);

        const QSizeF preferredSize = btn->preferredSize();
        const int bHeight = preferredSize.height() + verticalOffset;
        const int bWidth = preferredSize.width();

        btn->setGeometry(QRectF(QPoint(0, 0), QSizeF(bWidth, bHeight)));
        btn->setPadding(QMargins(0, verticalOffset, 0, 0));
        btn->setOffset(QPointF(0, verticalOffset));
        btn->setIconSize(QSizeF(bHeight, bWidth));
    }

    // left buttons
    if (!m_leftButtons->buttons().isEmpty()) {
        // spacing
        m_leftButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        const int vPadding = isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;
        if (isLeftEdge()) {
            // add offsets on the side buttons, to preserve padding, but satisfy Fitts law
            auto button = static_cast<Button *>(m_leftButtons->buttons().front());

            QRectF geometry = button->geometry();
            geometry.adjust(-hPadding, 0, 0, 0);
            button->setGeometry(geometry);
            button->setFlag(Button::FlagFirstInList);
            button->setLeftPadding(hPadding);
            button->setIconSize(button->preferredSize());

            m_leftButtons->setPos(QPointF(0, vPadding));

        } else {
            m_leftButtons->setPos(QPointF(hPadding + borderLeft(), vPadding));
        }
    }

    // right buttons
    if (!m_rightButtons->buttons().isEmpty()) {
        // spacing
        m_rightButtons->setSpacing(s->smallSpacing() * Metrics::TitleBar_ButtonSpacing);

        // padding
        const int vPadding = isTopEdge() ? 0 : s->smallSpacing() * Metrics::TitleBar_TopMargin;
        const int hPadding = s->smallSpacing() * Metrics::TitleBar_SideMargin;
        if (isRightEdge()) {
            auto button = static_cast<Button *>(m_rightButtons->buttons().back());

            QRectF geometry = button->geometry();
            geometry.adjust(0, 0, hPadding, 0);
            button->setGeometry(geometry);
            button->setFlag(Button::FlagFirstInList);
            button->setRightPadding(hPadding);
            button->setIconSize(button->preferredSize());

            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width(), vPadding));

        } else {
            m_rightButtons->setPos(QPointF(size().width() - m_rightButtons->geometry().width() - hPadding - borderRight(), vPadding));
        }
    }

    update();
}
}

//________________________________________________________________
void Decoration::paint(QPainter *painter, const QRectF &repaintRegion)
{
    // TODO: optimize based on repaintRegion
    auto c = window();
    auto s = settings();
    const bool maximized = shownMaximized(this);

    // The colours can change without any of what updateBlur() is connected to: the
    // opacity is one of the style's settings, and KWin is not told of those. Not
    // done right here, as the blur effects must not be changed while painting.
    if (paintsTranslucent(this, m_internalSettings) == blurRegion().isEmpty()) {
        QTimer::singleShot(0, this, &Decoration::updateBlur);
    }

    calculateWindowAndTitleBarShapes();

    // paint background
    if (!c->isShaded()) {
        painter->fillRect(rect(), Qt::transparent);
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(Qt::NoPen);
        painter->setBrush(maximized
            ? titleBarColor()
            : c->color(c->isActive() ? ColorGroup::Active : ColorGroup::Inactive, ColorRole::Frame));

        // clip away the top part
        if (!hideTitleBar()) {
            const QRectF frameRect(0, borderTop(), size().width(), size().height() - borderTop());
            painter->setClipRect(frameRect, Qt::IntersectClip);
        }

        if (s->isAlphaChannelSupported() && !maximized)
            painter->drawRoundedRect(rect(), m_scaledCornerRadius, m_scaledCornerRadius);
        else
            painter->drawRect(rect());

        painter->restore();
    }

    if (!hideTitleBar())
        paintTitleBar(painter, repaintRegion);

    if (hasBorders() && !s->isAlphaChannelSupported()) {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(c->isActive() ? c->color(ColorGroup::Active, ColorRole::TitleBar) : c->color(ColorGroup::Inactive, ColorRole::Foreground));

        painter->drawRect(rect().adjusted(0, 0, -1, -1));
        painter->restore();
    }
}

//________________________________________________________________
void Decoration::paintTitleBar(QPainter *painter, const QRectF &repaintRegion)
{
    const auto c = window();
    const bool maximized = paintedMaximized(this, m_internalSettings);
    const QColor titleBarColor = this->titleBarColor();
    QRectF rect(QPointF(0, 0), QSizeF(size().width(), borderTop()));
    QBrush frontBrush;
    QBrush backBrush(titleBarColor);

    if (!rect.intersects(repaintRegion)) {
        return;
    }

    painter->save();
    painter->setPen(Qt::NoPen);

    // render a linear gradient on title area
    if (c->isActive() && m_internalSettings->drawBackgroundGradient()) {
        QLinearGradient gradient(0, 0, 0, m_titleRect.height());
        gradient.setColorAt(0.0, titleBarColor.lighter(120));
        gradient.setColorAt(0.8, titleBarColor);
        painter->setBrush(gradient);

    } else {
        painter->setBrush(titleBarColor);
    }

    auto s = settings();
    painter->drawPath(*m_titleBarPath);

    // top highlight
    if (hasTopHighlight(this, m_internalSettings)) {
        if (maximized || !s->isAlphaChannelSupported()) {
            painter->setPen(TopHighlight);
            painter->drawLine(m_titleRect.topLeft(), m_titleRect.topRight() - QPointF(1, 0));

        } else if (!c->isShaded()) {
            const QRect copy = m_titleRect.toRect().adjusted(isLeftEdge() ? -m_scaledCornerRadius : 0,
                                                            isTopEdge() ? -m_scaledCornerRadius : 0,
                                                            isRightEdge() ? m_scaledCornerRadius : 0,
                                                            m_scaledCornerRadius);

            QPixmap pix = QPixmap(copy.width(), copy.height());
            pix.fill(Qt::transparent);

            QPainter p(&pix);
            p.setRenderHint(QPainter::Antialiasing);
            p.setPen(Qt::NoPen);
            p.setBrush(TopHighlight);
            p.drawRoundedRect(copy, m_scaledCornerRadius, m_scaledCornerRadius);

            p.setBrush(Qt::black);
            p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
            p.drawRoundedRect(copy.adjusted(0, 1, 0, 3), m_scaledCornerRadius, m_scaledCornerRadius);

            painter->drawPixmap(copy, pix);
        }
    }

    // same as highlight, but now a shadow
    if (m_internalSettings->floatingTitlebar() && !maximized && s->isAlphaChannelSupported()) {
        const QRect r(QPoint(0, 0), m_titleRect.size().toSize());

        QPixmap pix(r.size());
        pix.fill(Qt::transparent);

        QPainter p(&pix);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(EdgeLine);
        p.drawRoundedRect(r, m_scaledCornerRadius, m_scaledCornerRadius);

        p.setBrush(Qt::black);
        p.setCompositionMode(QPainter::CompositionMode_DestinationOut);
        p.drawRoundedRect(r.adjusted(0, -3, 0, -1), m_scaledCornerRadius, m_scaledCornerRadius);
        p.end();

        painter->drawPixmap(m_titleRect.topLeft(), pix);
    }

    painter->restore();

if (m_internalSettings->floatingTitlebar()){
    const QColor outlineColor(this->outlineColor());
    if (!c->isShaded() && outlineColor.isValid()) {
        // outline
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->setBrush(Qt::NoBrush);
        painter->setPen(outlineColor);
        const QRectF separatorRect = m_titleRect.adjusted(0, 0, -1, -1);
        painter->drawLine(separatorRect.bottomLeft(), separatorRect.bottomRight());
    }

    // draw caption
    painter->setFont(s->font());
    painter->setPen(fontColor());
    const auto cR = captionRect();

    // Move caption up by 2 pixels
    QRectF captionRectMoved = cR.first;
    if (!maximized)
    captionRectMoved.translate(0, -2.0); // floating-point translation
    const QString caption = painter->fontMetrics().elidedText(
        c->caption(), Qt::ElideMiddle, int(captionRectMoved.width())
    );
    painter->drawText(captionRectMoved, cR.second | Qt::TextSingleLine, caption);

    // draw all buttons
    m_leftButtons->paint(painter, repaintRegion);
    m_rightButtons->paint(painter, repaintRegion);
} else {
    // draw caption
    painter->setFont(s->font());
    painter->setPen(fontColor());
    const auto cR = captionRect();
    const QString caption = painter->fontMetrics().elidedText(c->caption(), Qt::ElideMiddle, cR.first.width());
    painter->drawText(cR.first, cR.second | Qt::TextSingleLine, caption);

    // draw all buttons
    m_leftButtons->paint(painter, repaintRegion);
    m_rightButtons->paint(painter, repaintRegion);
}
}

//________________________________________________________________
int Decoration::buttonSize() const
{
    const int baseSize = settings()->gridUnit();
    switch (m_internalSettings->buttonSize()) {
    case InternalSettings::ButtonTiny:
        return baseSize;
    case InternalSettings::ButtonSmall:
        return baseSize * 1.5;
    default:
    case InternalSettings::ButtonDefault:
        return baseSize * 2;
    case InternalSettings::ButtonLarge:
        return baseSize * 2.5;
    case InternalSettings::ButtonVeryLarge:
        return baseSize * 3.5;
    }
}

//________________________________________________________________
int Decoration::captionHeight() const
{
    return hideTitleBar() ? borderTop() : borderTop() - settings()->smallSpacing() * (Metrics::TitleBar_BottomMargin + Metrics::TitleBar_TopMargin) - 1;
}

//________________________________________________________________
QPair<QRectF, Qt::Alignment> Decoration::captionRect() const
{
    if (hideTitleBar())
        return qMakePair(QRect(), Qt::AlignCenter);
    else {
        auto c = window();
        const qreal leftOffset = KDecoration3::snapToPixelGrid(m_leftButtons->buttons().isEmpty() ? Metrics::TitleBar_SideMargin * settings()->smallSpacing()
                                                                                       : m_leftButtons->geometry().x() + m_leftButtons->geometry().width()
                                                            + Metrics::TitleBar_SideMargin * settings()->smallSpacing(), window()->scale());

        const qreal rightOffset = KDecoration3::snapToPixelGrid(m_rightButtons->buttons().isEmpty() ? Metrics::TitleBar_SideMargin * settings()->smallSpacing()
                                                                                         : size().width() - m_rightButtons->geometry().x()
                                                             + Metrics::TitleBar_SideMargin * settings()->smallSpacing(), window()->scale());

        const qreal yOffset = KDecoration3::snapToPixelGrid(settings()->smallSpacing() * Metrics::TitleBar_TopMargin, window()->scale());
        const QRectF maxRect(leftOffset, yOffset, size().width() - leftOffset - rightOffset, captionHeight());

        switch (m_internalSettings->titleAlignment()) {
        case InternalSettings::AlignLeft:
            return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignLeft);

        case InternalSettings::AlignRight:
            return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignRight);

        case InternalSettings::AlignCenter:
            return qMakePair(maxRect, Qt::AlignCenter);

        default:
        case InternalSettings::AlignCenterFullWidth: {
            // full caption rect
            const QRectF fullRect = QRect(0, yOffset, size().width(), captionHeight());
            QRectF boundingRect(settings()->fontMetrics().boundingRect(c->caption()));

            // text bounding rect
            boundingRect.setTop(yOffset);
            boundingRect.setHeight(captionHeight());
            boundingRect.moveLeft((size().width() - boundingRect.width()) / 2);

            if (boundingRect.left() < leftOffset)
                return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignLeft);
            else if (boundingRect.right() > size().width() - rightOffset)
                return qMakePair(maxRect, Qt::AlignVCenter | Qt::AlignRight);
            else
                return qMakePair(fullRect, Qt::AlignCenter);
        }
        }
    }
}

//________________________________________________________________
void Decoration::createShadow()
{
    if (!m_internalSettings) {
        return;
    }
    ShadowKey key;
    key.size = m_internalSettings->shadowSize();
    key.strength = m_internalSettings->shadowStrength();
    key.color = m_internalSettings->shadowColor().rgba();
    key.radius = m_scaledCornerRadius;
    // A maximized window has no gap and no round corners to cut the shadow to. KWin
    // draws none when it is maximized in both directions, but does when it is in
    // one or is tiled, and then it must not show through the square corners. A
    // shaded window is its title bar alone.
    const bool square = m_internalSettings->floatingTitlebar() && paintedMaximized(this, m_internalSettings);
    if (square) {
        key.radius = 0;
    }
    key.shaped = m_internalSettings->floatingTitlebar() && !square && !window()->isShaded() && settings()->isAlphaChannelSupported()
        && !hideTitleBar();
    if (key.shaped) {
        key.borders = borders();
        key.titleHeight = floatingTitleBar(this, m_internalSettings).height();
    }

    for (auto it = g_shadows.begin(); it != g_shadows.end(); ++it) {
        if (it->first == key) {
            auto entry = *it;
            g_shadows.erase(it);
            g_shadows.push_back(entry);
            setShadow(entry.second);
            return;
        }
    }

    const CompositeShadowParams params = lookupShadowParams(key.size);
    if (params.isNone()) {
        setShadow(std::shared_ptr<KDecoration3::DecorationShadow>());
        return;
    }

    auto withOpacity = [](const QColor &color, qreal opacity) -> QColor {
        QColor c(color);
        c.setAlphaF(opacity);
        return c;
    };

    QSize boxSize =
    BoxShadowRenderer::calculateMinimumBoxSize(params.shadow1.radius).expandedTo(BoxShadowRenderer::calculateMinimumBoxSize(params.shadow2.radius));

    // KWin stretches the middle row and column of the texture over the
    // window, so all of the window's corners and edges that are not the same
    // all along have to be in the texture's corners. The box is made as big as
    // that needs: the frame lies `Shadow_Overlap` outside of it and is moved
    // by the offset.
    if (key.shaped) {
        const qreal reach = key.radius + 2;
        const qreal top = std::max(key.borders.top(), key.titleHeight) + reach;
        const qreal bottom = key.borders.bottom() + reach;
        const qreal side = std::max(key.borders.left(), key.borders.right()) + reach;
        const int halfHeight = int(std::ceil(std::max(top - Metrics::Shadow_Overlap - params.offset.y(), bottom - Metrics::Shadow_Overlap + params.offset.y())));
        const int halfWidth = int(std::ceil(std::max(side - Metrics::Shadow_Overlap - params.offset.x(), side - Metrics::Shadow_Overlap + params.offset.x())));
        // odd, so that there is a middle texel
        boxSize = boxSize.expandedTo(QSize(2 * halfWidth + 1, 2 * halfHeight + 1));
    }

    BoxShadowRenderer shadowRenderer;
    shadowRenderer.setBorderRadius(key.radius > 0 ? key.radius + 0.5 : 0);
    shadowRenderer.setBoxSize(boxSize);

    const qreal strength = static_cast<qreal>(key.strength) / 255.0;
    const QColor shadowColor = m_internalSettings->shadowColor();
    shadowRenderer.addShadow(params.shadow1.offset, params.shadow1.radius, withOpacity(shadowColor, params.shadow1.opacity * strength));
    shadowRenderer.addShadow(params.shadow2.offset, params.shadow2.radius, withOpacity(shadowColor, params.shadow2.opacity * strength));

    QImage shadowTexture = shadowRenderer.render();

    QPainter painter(&shadowTexture);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRect outerRect = shadowTexture.rect();

    QRect boxRect(QPoint(0, 0), boxSize);
    boxRect.moveCenter(outerRect.center());

    const QMargins padding = QMargins(boxRect.left() - outerRect.left() - Metrics::Shadow_Overlap - params.offset.x(),
                                      boxRect.top() - outerRect.top() - Metrics::Shadow_Overlap - params.offset.y(),
                                      outerRect.right() - boxRect.right() - Metrics::Shadow_Overlap + params.offset.x(),
                                      outerRect.bottom() - boxRect.bottom() - Metrics::Shadow_Overlap + params.offset.y());
    const QRect innerRect = outerRect - padding;

    // Mask out what the window covers.
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::black);
    painter.setCompositionMode(QPainter::CompositionMode_DestinationOut);
    painter.drawPath(shadowMask(QRectF(innerRect.topLeft(), QSizeF(innerRect.size())), key));

    painter.end();

    auto shadow = std::make_shared<KDecoration3::DecorationShadow>();
    shadow->setPadding(padding);
    shadow->setInnerShadowRect(QRect(outerRect.center(), QSize(1, 1)));
    shadow->setShadow(shadowTexture);

    if (g_shadows.size() >= MaxShadows) {
        g_shadows.erase(g_shadows.begin());
    }
    g_shadows.emplace_back(key, shadow);
    setShadow(shadow);
}

QMarginsF Decoration::bordersFor(qreal scale) const
{
    qreal left = isLeftEdge() ? 0 : borderSize(false, scale);
    qreal right = isRightEdge() ? 0 : borderSize(false, scale);
    qreal bottom = (window()->isShaded() || isBottomEdge()) ? 0 : borderSize(true, scale);

    qreal top = 0;
    if (hideTitleBar()) {
        top = bottom;
    } else {
        QFontMetrics fm(settings()->font());
        top += KDecoration3::snapToPixelGrid(std::max(fm.height(), buttonSize()), scale);

        // padding below
        const int baseSize = settings()->smallSpacing();
        if (m_internalSettings->floatingTitlebar()){
        if (askedMaximized(window(), m_internalSettings) && !m_internalSettings->drawBorderOnMaximizedWindows())
        top += KDecoration3::snapToPixelGrid((baseSize + 2) * Metrics::TitleBar_BottomMargin, scale);
        else
        top += KDecoration3::snapToPixelGrid((baseSize + 4.5) * Metrics::TitleBar_BottomMargin, scale);
        } else {
        top += KDecoration3::snapToPixelGrid(baseSize * Metrics::TitleBar_BottomMargin, scale);
        }
        // padding above
        top += KDecoration3::snapToPixelGrid(baseSize * Metrics::TitleBar_TopMargin, scale);
    }

    const qreal contentBorder = maximizedContentBorder(scale);
    if (contentBorder > 0) {
        left = contentBorder;
        right = contentBorder;
        bottom = window()->isShaded() ? 0 : contentBorder;
    }

    return QMarginsF(left, top, right, bottom);
}

qreal Decoration::maximizedContentBorder(qreal scale) const
{
    if (1 && askedMaximized(window(), m_internalSettings) && m_internalSettings->floatingTitlebar()) { // TODO: replace 1 with the future setting
        return KDecoration3::snapToPixelGrid(5, scale);
    }
    return 0;
}


void Decoration::setScaledCornerRadius()
{
    // On X11, the smallSpacing value is used for scaling.
    // On Wayland, this value has constant factor of 2.
    // Removing it will break radius scaling on X11.
    m_scaledCornerRadius = KDecoration3::snapToPixelGrid(((m_internalSettings->otherCornerRadius() < 0) ? m_internalSettings->cornerRadius() : m_internalSettings->otherCornerRadius()) * settings()->smallSpacing(), window()->nextScale());
}

void Decoration::updateScale()
{
    setScaledCornerRadius();
    recalculateBorders();
}

} // namespace

#include "darklydecoration.moc"
