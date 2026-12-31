/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#ifndef STYLEOPTIONS_H
#define STYLEOPTIONS_H

#include <QColor>
#include <QFont>
#include <QObject>
#include <QString>
#include <QVariant>
#include <qqmlregistration.h>

namespace Darkly
{

/**
 * The part of darklyrc that is needed for the layout of controls, and the font metrics of QtWidgets.
 *
 * Everything that is only relevant for painting is used by PaintedItem
 */
class StyleOptions : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int cornerRadius READ cornerRadius NOTIFY changed FINAL)
    Q_PROPERTY(int buttonWidth READ buttonWidth NOTIFY changed FINAL)
    Q_PROPERTY(int buttonHeight READ buttonHeight NOTIFY changed FINAL)
    Q_PROPERTY(int menuItemHeight READ menuItemHeight NOTIFY changed FINAL)
    //* margin around the items of a menu
    Q_PROPERTY(int menuMargin READ menuMargin NOTIFY changed FINAL)
    Q_PROPERTY(int tabsHeight READ tabsHeight NOTIFY changed FINAL)
    //* additional height of tabs with a label
    Q_PROPERTY(int tabLabelMargin READ tabLabelMargin NOTIFY changed FINAL)
    Q_PROPERTY(bool strongMenuFocus READ strongMenuFocus NOTIFY changed FINAL)
    Q_PROPERTY(bool toolBarItemSeparators READ toolBarItemSeparators NOTIFY changed FINAL)
    Q_PROPERTY(bool animationsEnabled READ animationsEnabled NOTIFY changed FINAL)
    //* for everything that shows that something is in progress
    Q_PROPERTY(bool progressBarAnimated READ progressBarAnimated NOTIFY changed FINAL)
    Q_PROPERTY(bool iconsInMenus READ iconsInMenus NOTIFY changed FINAL)
    Q_PROPERTY(bool iconsOnButtons READ iconsOnButtons NOTIFY changed FINAL)
    //* The sizes of icons depend on the icon theme. The ones in a toolbar are larger than the ones of other buttons
    Q_PROPERTY(int smallIconSize READ smallIconSize NOTIFY changed FINAL)
    Q_PROPERTY(int toolBarIconSize READ toolBarIconSize NOTIFY changed FINAL)
    //* between the items of a list and its edge, if the list does not have a frame. It is the one of the panels in Dolphin
    Q_PROPERTY(int sidePanelMargin READ sidePanelMargin NOTIFY changed FINAL)

    Q_PROPERTY(bool centeredTabs READ centeredTabs NOTIFY changed FINAL)
    Q_PROPERTY(MnemonicsMode mnemonicsMode READ mnemonicsMode NOTIFY changed FINAL)

    //* The same rendering of text as in QtWidgets. It is only different from the default one if there is a fractional scale factor
    Q_PROPERTY(int textRenderType READ textRenderType CONSTANT FINAL)

    /**
     *@name fonts that are inherited by all controls inside. They only contain what is different from the default one
     *
     * The colors of a pixel can not be antialiased on their own if the background is translucent, and there would be colored edges around
     * of the letters. QtWidgets takes care of this, but Qt Quick does not
     */
    //@{
    Q_PROPERTY(QFont windowFont READ windowFont NOTIFY changed FINAL)
    Q_PROPERTY(QFont menuBarFont READ menuBarFont NOTIFY changed FINAL)
    Q_PROPERTY(QFont toolBarFont READ toolBarFont NOTIFY changed FINAL)
    Q_PROPERTY(QFont tabBarFont READ tabBarFont NOTIFY changed FINAL)
    Q_PROPERTY(QFont menuFont READ menuFont NOTIFY changed FINAL)
    Q_PROPERTY(QFont toolTipFont READ toolTipFont NOTIFY changed FINAL)
    //@}

    //*@name true if popups are translucent. They have to be windows then, because only the compositor can blur what is behind of them
    //@{
    Q_PROPERTY(bool translucentMenus READ hasTranslucentMenus NOTIFY changed FINAL)
    Q_PROPERTY(bool translucentLists READ hasTranslucentLists NOTIFY changed FINAL)

    //* true if translucent lists should be windows, so that the compositor is able to blur what is behind of them
    Q_PROPERTY(bool listWindows READ hasListWindows NOTIFY changed FINAL)
    Q_PROPERTY(bool translucentToolTips READ hasTranslucentToolTips NOTIFY changed FINAL)
    //@}

    //* true if backgrounds might have to be translucent, although their color is not. This is used by PlasmaDesktopTheme
    Q_PROPERTY(bool translucentPanels READ hasTranslucentPanels NOTIFY changed FINAL)

public:
    //* when keyboard accelerators are underlined
    enum MnemonicsMode {
        MnemonicsNever,
        MnemonicsAuto, ///< only while the Alt key is pressed
        MnemonicsAlways,
    };
    Q_ENUM(MnemonicsMode)

    explicit StyleOptions(QObject *parent = nullptr);

    int cornerRadius() const;
    int buttonWidth() const;
    int buttonHeight() const;
    int menuItemHeight() const;
    int menuMargin() const;
    int tabsHeight() const;
    int tabLabelMargin() const;
    bool strongMenuFocus() const;
    bool toolBarItemSeparators() const;
    bool animationsEnabled() const;
    bool progressBarAnimated() const;
    bool iconsInMenus() const;
    bool iconsOnButtons() const;
    int smallIconSize() const;
    int toolBarIconSize() const;
    int sidePanelMargin() const;
    bool centeredTabs() const;
    MnemonicsMode mnemonicsMode() const;
    bool hasTranslucentMenus() const;
    bool hasTranslucentLists() const;
    bool hasListWindows() const;
    bool hasTranslucentToolTips() const;
    bool hasTranslucentPanels() const;
    static int textRenderType();
    QFont windowFont() const;
    QFont menuBarFont() const;
    QFont toolBarFont() const;
    QFont tabBarFont() const;
    QFont menuFont() const;
    QFont toolTipFont() const;

    //* the font of a control for its popup
    Q_INVOKABLE QFont popupFont(QFont font, bool isTranslucent) const;

    //* color of a window with the given background color, see StyleManager::windowColor
    Q_INVOKABLE QColor windowColor(const QColor &color) const;

    //*@name QtWidgets always uses integers. Which one of these it is depends on the widget, they are often different by one pixel
    //@{
    //* Vertical position of the text in a QLineEdit with the given height. Letters that are not in this font are in another one, and the line
    //* can be higher then, but the position of the baseline does not depend on it
    Q_INVOKABLE int lineEditOffset(int height, const QString &text, const QFont &font) const;

    //* height of a line of text, for everything that uses QFontMetrics::height
    Q_INVOKABLE int fontHeight(const QFont &font) const;

    //* same, but for everything that uses the size of the text. It is rounded up
    Q_INVOKABLE int lineHeight(const QFont &font) const;

    //* the horizontal advance
    Q_INVOKABLE int textWidth(const QString &text, const QFont &font) const;

    //* width of the visible part of a text
    Q_INVOKABLE int boundingWidth(const QString &text, const QFont &font) const;
    //@}

    //* convert the ampersand in front of a mnemonic, in the same format as MnemonicAttached::richTextLabel
    Q_INVOKABLE static QString underlinedMnemonic(const QString &label);

    //* text of a key sequence, which can also be a QKeySequence::StandardKey
    Q_INVOKABLE static QString shortcutText(const QVariant &sequence);

    //* true if it is a QAction and only one of its group can be checked. Actions of Qt Quick have another kind of group
    Q_INVOKABLE static bool isExclusive(const QObject *action);

    //* true if something happens because of a click with the right mouse button
    Q_INVOKABLE static bool isRightButtonPressed();

    //* width at which the text of a tooltip is wrapped, even if there is more space
    Q_INVOKABLE int toolTipWidth(const QString &text, const QFont &font) const;

Q_SIGNALS:
    void changed();
};

}

#endif
