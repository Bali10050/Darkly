/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef STYLEMANAGER_H
#define STYLEMANAGER_H

#include "darklyhelper.h"
#include "darklypopupshadow.h"

#include <Kirigami/Platform/PlatformTheme>

#include <QHash>
#include <QObject>

#include <optional>

namespace Darkly
{

/**
 * Everything that is shared by the controls of an application: the configuration, the colors and what has already been painted.
 *
 * The configuration is the one of the widget style, darklyrc. It is loaded again whenever Darkly's settings are applied
 */
class StyleManager : public QObject
{
    Q_OBJECT

public:
    using Theme = Kirigami::Platform::PlatformTheme;

    static StyleManager *self();

    const Helper &helper() const
    {
        return m_helper;
    }

    /**
     * Colors for the given theme. If it only uses the ones of the color scheme, they are the same as in QtWidgets.
     *
     * \param set overrides the one of the theme
     * \param group overrides the one of the theme
     * \param inherited true for controls without a background of their own. The colors of the theme are those behind the control
     */
    StylePalette palette(const Theme *theme, Theme::ColorSet set, QPalette::ColorGroup group, bool inherited) const;

    //* colors of the application
    const StylePalette &palette(const QPalette::ColorGroup group) const
    {
        return m_palettes[group];
    }

    //* background color of the given set in the color scheme
    QColor backgroundColor(Theme::ColorSet set, QPalette::ColorGroup group) const;

    //* the same for bars that have an opacity of their own. The header of a translucent window has the color of the window otherwise
    QColor barColor(Theme::ColorSet set, QPalette::ColorGroup group) const;

    //* The set that has the given background color in active windows, or ColorSetCount if there is none
    Theme::ColorSet backgroundSet(const QColor &color) const;

    //* colors for icons, which do not depend on the state of a control
    QPalette iconPalette(const Theme *theme, Theme::ColorSet set, QPalette::ColorGroup group, bool inherited) const;

    /**
     * Color of a window with the given background color.
     *
     * With Qt 6, the widget style paints translucent backgrounds of windows twice, because its event filter is installed for the
     * window as well as for the application. Do not make windows of different toolkits look different
     */
    static QColor windowColor(const QColor &color);

    //* true if this is the color of a window that has not been changed by the application
    bool isWindowColor(const QColor &color) const;

    //* true if this is one of the backgrounds of a color set, or almost the same. It can have another opacity
    bool isBackgroundColor(const QColor &color, Theme::ColorSet set) const;

    //* the highest one of all backgrounds of a color set
    qreal backgroundOpacity(Theme::ColorSet set) const;

    //* applications that must not be translucent
    bool isOpaque() const
    {
        return m_opaque;
    }

    //* translucent windows need a compositor
    static bool isCompositingActive();

    /**
     * True if windows of the widget style are translucent. This is not only the case if their color is. They have neither a separate
     * color for their header nor a line below of it
     */
    bool hasTranslucentWindows() const;

    /**
     * Parts of a window that can have an opacity of their own. In QtWidgets, everything that is not a bar is specific to Dolphin, which is
     * the model for all applications here
     */
    enum Area {
        NoArea,
        MenuBar,
        ToolBar,
        TabBar,
        SideBar,
        View,
    };

    //* opacity from the configuration. There is none if the color scheme decides about it
    std::optional<qreal> opacity(Area area) const;

    //* true if there is an opacity for something that is not a bar
    bool hasTranslucentPanels() const
    {
        return opacity(ToolBar) || opacity(SideBar) || opacity(View);
    }

    //* true if a part of a window is translucent, no matter why
    bool isTranslucent(Area area) const;

    //* true if each color of a pixel is antialiased on its own. This depends on the font settings of the system
    static bool hasSubpixelText();

    //* shadow of popups. The one for the window manager has a scale of 1 on Wayland
    const PopupShadow &popupShadow(qreal scale);

Q_SIGNALS:
    //* the settings or the colors of the application are different now
    void changed();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private Q_SLOTS:
    void reload();

private:
    explicit StyleManager(QObject *parent);

    //* what a theme uses if there are no custom colors
    struct SchemeColors {
        QColor text;
        QColor background;
        QColor alternateBackground;
        QColor barBackground;
        QColor highlight;
        QColor highlightedText;
        QColor focus;
        QColor hover;
    };
    const SchemeColors &schemeColors(Theme::ColorSet set, QPalette::ColorGroup group) const;
    bool isCustom(const Theme *theme, const QColor SchemeColors::*role, const QColor &color) const;

    void loadColors();

    Helper m_helper;
    StylePalette m_palettes[QPalette::NColorGroups];
    mutable QHash<int, SchemeColors> m_schemeColors;
    QHash<int, PopupShadow> m_popupShadows;
    bool m_opaque = false;
    bool m_translucentTitleBar = false;
};

}

#endif
