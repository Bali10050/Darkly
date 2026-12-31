/*
    SPDX-FileCopyrightText: 2026 The qqc2-darkly-style contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

#include "styleoptions.h"

#include "stylemanager.h"
#include "textaligner.h"

#include <KConfigGroup>
#include <KIconLoader>
#include <KSharedConfig>
#include <KWindowSystem>

#include <QAction>
#include <QActionGroup>
#include <QFontMetrics>
#include <QKeySequence>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QTextDocument>

#include <limits>

namespace Darkly
{

StyleOptions::StyleOptions(QObject *parent)
    : QObject(parent)
{
    connect(StyleManager::self(), &StyleManager::changed, this, &StyleOptions::changed);
    connect(KIconLoader::global(), &KIconLoader::iconLoaderSettingsChanged, this, &StyleOptions::changed);
}

int StyleOptions::cornerRadius() const
{
    return StyleConfigData::cornerRadius();
}

int StyleOptions::buttonWidth() const
{
    return StyleConfigData::buttonWidth();
}

int StyleOptions::buttonHeight() const
{
    return StyleConfigData::buttonHeight();
}

int StyleOptions::menuItemHeight() const
{
    return StyleConfigData::menuItemHeight();
}

int StyleOptions::menuMargin() const
{
    return StyleConfigData::cornerRadius() > 1 ? Metrics::Menu_FrameWidth : 0;
}

int StyleOptions::tabsHeight() const
{
    return StyleConfigData::tabsHeight();
}

int StyleOptions::tabLabelMargin() const
{
    // see Style::tabBarTabSizeFromContents
    return StyleConfigData::documentModeTabs() ? 8 : 2;
}

bool StyleOptions::strongMenuFocus() const
{
    return StyleConfigData::menuItemDrawStrongFocus();
}

bool StyleOptions::toolBarItemSeparators() const
{
    return StyleConfigData::toolBarDrawItemSeparator();
}

bool StyleOptions::animationsEnabled() const
{
    return StyleConfigData::animationsEnabled();
}

bool StyleOptions::progressBarAnimated() const
{
    return StyleConfigData::progressBarAnimated();
}

bool StyleOptions::iconsInMenus() const
{
    return KSharedConfig::openConfig()->group(QStringLiteral("KDE")).readEntry("ShowIconsInMenuItems", true);
}

bool StyleOptions::iconsOnButtons() const
{
    return KSharedConfig::openConfig()->group(QStringLiteral("KDE")).readEntry("ShowIconsOnPushButtons", true);
}

int StyleOptions::smallIconSize() const
{
    // see QStyle::PM_SmallIconSize and QStyle::PM_ButtonIconSize
    return KIconLoader::global()->currentSize(KIconLoader::Small);
}

int StyleOptions::toolBarIconSize() const
{
    // see QStyle::PM_ToolBarIconSize
    return KIconLoader::global()->currentSize(KIconLoader::Toolbar);
}

int StyleOptions::sidePanelMargin() const
{
    // see Style::polish for QDockWidget
    return StyleConfigData::fancyMargins() ? 5 : Metrics::Frame_FrameWidth;
}

bool StyleOptions::centeredTabs() const
{
    return StyleConfigData::tabBarDrawCenteredTabs();
}

StyleOptions::MnemonicsMode StyleOptions::mnemonicsMode() const
{
    switch (StyleConfigData::mnemonicsMode()) {
    case StyleConfigData::MN_NEVER:
        return MnemonicsNever;
    case StyleConfigData::MN_ALWAYS:
        return MnemonicsAlways;
    default:
        return MnemonicsAuto;
    }
}

bool StyleOptions::hasTranslucentMenus() const
{
    return StyleConfigData::menuOpacity() < 100 && StyleManager::isCompositingActive();
}

bool StyleOptions::hasTranslucentLists() const
{
    // see Style::eventFilterComboBoxContainer
    const StylePalette &palette = StyleManager::self()->palette(QPalette::Active);
    return StyleManager::self()->helper().frameBackgroundColor(palette).alpha() < 255 && StyleManager::isCompositingActive();
}

bool StyleOptions::hasListWindows() const
{
    // On Wayland, a popup gets the keyboard focus as soon as it is visible. QQuickComboBox closes its popup in this case, unless it is a part
    // of the same window
    return hasTranslucentLists() && !KWindowSystem::isPlatformWayland();
}

bool StyleOptions::hasTranslucentToolTips() const
{
    const StylePalette &palette = StyleManager::self()->palette(QPalette::Active);
    return palette.color(QPalette::ToolTipBase).alpha() < 255 && StyleManager::isCompositingActive();
}

bool StyleOptions::hasTranslucentPanels() const
{
    return StyleManager::self()->hasTranslucentPanels();
}

int StyleOptions::textRenderType()
{
    // see plasmadesktoptheme.cpp
#ifndef Q_OS_ANDROID
    static const bool isSelected = qEnvironmentVariableIsSet("QT_QUICK_DEFAULT_TEXT_RENDER_TYPE");
    if (!isSelected) {
        return QQuickWindow::NativeTextRendering;
    }
#endif
    return QQuickWindow::textRenderType();
}

QFont StyleOptions::popupFont(QFont font, const bool isTranslucent) const
{
    if (StyleManager::hasSubpixelText()) {
        font.setStyleStrategy(isTranslucent ? QFont::NoSubpixelAntialias : QFont::PreferDefault);
    }
    return font;
}

QFont StyleOptions::windowFont() const
{
    return popupFont(QFont(), StyleManager::self()->isTranslucent(StyleManager::NoArea));
}

QFont StyleOptions::menuBarFont() const
{
    return popupFont(QFont(), StyleManager::self()->isTranslucent(StyleManager::MenuBar));
}

QFont StyleOptions::toolBarFont() const
{
    return popupFont(QFont(), StyleManager::self()->isTranslucent(StyleManager::ToolBar));
}

QFont StyleOptions::tabBarFont() const
{
    return popupFont(QFont(), StyleManager::self()->isTranslucent(StyleManager::TabBar));
}

QFont StyleOptions::menuFont() const
{
    return popupFont(QFont(), hasTranslucentMenus());
}

QFont StyleOptions::toolTipFont() const
{
    return popupFont(QFont(), hasTranslucentToolTips());
}

QColor StyleOptions::windowColor(const QColor &color) const
{
    return StyleManager::windowColor(color);
}

int StyleOptions::lineEditOffset(const int height, const QString &text, const QFont &font) const
{
    // see QLineEdit::paintEvent
    const QFontMetrics metrics(font);
    const int textHeight = LineMetrics::isLatin(text) ? metrics.height() : qMax(metrics.height(), metrics.boundingRect(text).height());
    return (height - textHeight + 1) / 2 - (qRound(LineMetrics::of(text, font).ascent) - metrics.ascent());
}

int StyleOptions::fontHeight(const QFont &font) const
{
    return QFontMetrics(font).height();
}

int StyleOptions::lineHeight(const QFont &font) const
{
    return qCeil(QFontMetricsF(font).height());
}

int StyleOptions::textWidth(const QString &text, const QFont &font) const
{
    return QFontMetrics(font).horizontalAdvance(text);
}

int StyleOptions::boundingWidth(const QString &text, const QFont &font) const
{
    return QFontMetrics(font).boundingRect(text).width();
}

QString StyleOptions::underlinedMnemonic(const QString &label)
{
    static const QRegularExpression expression(QStringLiteral("&([^&])"));
    QString result(label);
    return result.replace(expression, QStringLiteral("<u>\\1</u>"));
}

QString StyleOptions::shortcutText(const QVariant &sequence)
{
    // same as in the actions of QtWidgets, only the first one is visible if there are multiple keys
    const bool isStandardKey = sequence.metaType().id() == QMetaType::Int;
    const QKeySequence keys = isStandardKey ? QKeySequence(sequence.value<QKeySequence::StandardKey>()) : QKeySequence::fromString(sequence.toString());
    return keys.toString(QKeySequence::NativeText);
}

bool StyleOptions::isExclusive(const QObject *action)
{
    const QActionGroup *group = nullptr;
    if (const auto widgetAction = qobject_cast<const QAction *>(action)) {
        group = widgetAction->actionGroup();
    }
    return group && group->isExclusive();
}

bool StyleOptions::isRightButtonPressed()
{
    return QGuiApplication::mouseButtons().testFlag(Qt::RightButton);
}

int StyleOptions::toolTipWidth(const QString &text, const QFont &font) const
{
    // see QTipLabel::updateSize and QLabelPrivate::sizeForWidth
    return Qt::mightBeRichText(text) ? 80 * QFontMetrics(font).averageCharWidth() : std::numeric_limits<int>::max();
}

}

#include "moc_styleoptions.cpp"
