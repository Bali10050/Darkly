/*
    SPDX-FileCopyrightText: 2014 Hugo Pereira Da Costa <hugo.pereira@free.fr>
    SPDX-FileCopyrightText: 2024 The Darkly contributors
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Metrics and enumerations of the Darkly widget style, see kstyle/darkly.h in https://github.com/Bali10050/Darkly
// Keep the values in sync, everything that is painted or measured by this style depends on them

#ifndef DARKLY_H
#define DARKLY_H

#include <QFlags>
#include <QObject>
#include <qqmlregistration.h>

namespace Darkly
{
Q_NAMESPACE
QML_NAMED_ELEMENT(Metrics)

//* metrics
enum Metrics {
    // frames
    Frame_FrameWidth = 2,

    // layout
    Layout_TopLevelMarginWidth = 10,
    Layout_ChildMarginWidth = 6,
    Layout_DefaultSpacing = 8,

    // line editors
    LineEdit_FrameWidth = 5 + Frame_FrameWidth,

    // menu items
    Menu_FrameWidth = 4,
    MenuItem_MarginWidth = 5,
    MenuItem_MarginHeight = 0,
    MenuItem_ItemSpacing = 4,
    MenuItem_AcceleratorSpace = 16,
    MenuButton_IndicatorWidth = 20,

    // combobox
    ComboBox_FrameWidth = 5 + Frame_FrameWidth,

    // spinbox
    SpinBox_FrameWidth = LineEdit_FrameWidth,
    SpinBox_ArrowButtonWidth = 20,

    // groupbox title margin
    GroupBox_TitleMarginWidth = 4,

    // buttons
    Button_MinWidth = 80,
    Button_MarginWidth = 6,
    Button_ItemSpacing = 4,

    // tool buttons
    ToolButton_MarginWidth = 6,
    ToolButton_ItemSpacing = 4,
    ToolButton_InlineIndicatorWidth = 12,

    // checkboxes and radio buttons
    CheckBox_Size = 16 + (Frame_FrameWidth - 1) * 2,
    CheckBox_FocusMarginWidth = 2,
    CheckBox_ItemSpacing = 4,

    // menubar items
    MenuBarItem_MarginWidth = 10,
    MenuBarItem_MarginHeight = 6,

    // scrollbars
    ScrollBar_Extend = 21,
    ScrollBar_SliderWidth = 8,
    ScrollBar_MinSliderHeight = 20,
    ScrollBar_NoButtonHeight = (ScrollBar_Extend - ScrollBar_SliderWidth) / 2,
    ScrollBar_SingleButtonHeight = ScrollBar_Extend,
    ScrollBar_DoubleButtonHeight = 2 * ScrollBar_Extend,

    // toolbars
    ToolBar_FrameWidth = 2,
    ToolBar_SeparatorWidth = 8,
    ToolBar_ItemSpacing = 0,

    // progressbars
    ProgressBar_BusyIndicatorSize = 14,
    ProgressBar_Thickness = 4,
    ProgressBar_ItemSpacing = 4,

    // sliders
    Slider_TickLength = 8,
    Slider_TickMarginWidth = 2,
    Slider_GrooveThickness = 4,
    Slider_ControlThickness = 20,

    // tabbar
    TabBar_TabMarginHeight = 8,
    TabBar_TabMarginWidth = 12,
    TabBar_TabMinWidth = 85,
    TabBar_TabMinHeight = 36,
    TabBar_TabItemSpacing = 8,

    // tooltips
    ToolTip_FrameWidth = 3,

    // list headers
    Header_MarginWidth = 6,
    Header_ItemSpacing = 4,
    Header_ArrowSize = 10,

    // item views
    ItemView_ArrowSize = 10,
    ItemView_ItemMarginWidth = 3,
    SidePanel_ItemMarginWidth = 4,
    PageList_ItemSpacing = 2,

    // splitter
    Splitter_SplitterWidth = 1,

    // shadow dimensions
    Shadow_Overlap = 2
};
Q_ENUM_NS(Metrics)

//* standard pen widths
namespace PenWidth
{
//* a bit more than 1, so that symbols drawn with pen strokes do not look skewed
static constexpr qreal Symbol = 1.01;
static constexpr int Frame = 1;
static constexpr int NoPen = 0;
}

//* animation mode
enum AnimationMode {
    AnimationNone = 0,
    AnimationHover = 0x1,
    AnimationFocus = 0x2,
    AnimationEnable = 0x4,
    AnimationPressed = 0x8
};

Q_DECLARE_FLAGS(AnimationModes, AnimationMode)

//* extra animation parameters
enum AnimationParameter {
    AnimationDefault = 0,
    AnimationForwardOnly = 0x1,
    AnimationOutBack = 0x2,
    AnimationLongDuration = 0x4,

    // these two are what the engines for spinboxes, scrollbars, tabbars and headers do on their own upstream
    AnimationInQuint = 0x8, ///< use the same easing curve in both directions
    AnimationRestart = 0x10 ///< always start from the beginning, even if there is already an animation
};

Q_DECLARE_FLAGS(AnimationParameters, AnimationParameter)

//* corners
enum Corner {
    CornerTopLeft = 0x1,
    CornerTopRight = 0x2,
    CornerBottomLeft = 0x4,
    CornerBottomRight = 0x8,
    CornersTop = CornerTopLeft | CornerTopRight,
    CornersBottom = CornerBottomLeft | CornerBottomRight,
    CornersLeft = CornerTopLeft | CornerBottomLeft,
    CornersRight = CornerTopRight | CornerBottomRight,
    AllCorners = CornerTopLeft | CornerTopRight | CornerBottomLeft | CornerBottomRight
};

Q_DECLARE_FLAGS(Corners, Corner)

//* sides
enum Side {
    SideLeft = 0x1,
    SideTop = 0x2,
    SideRight = 0x4,
    SideBottom = 0x8,
    AllSides = SideLeft | SideTop | SideRight | SideBottom
};

//* checkbox state
enum CheckBoxState {
    CheckOff,
    CheckPartial,
    CheckOn,
    CheckAnimated
};

//* radio button state
enum RadioButtonState {
    RadioOff,
    RadioOn,
    RadioAnimated
};

//* arrow orientation
enum ArrowOrientation {
    ArrowNone,
    ArrowUp,
    ArrowDown,
    ArrowLeft,
    ArrowRight,
    ArrowDown_Small,
};

//* opacity of an animation that is not running
static constexpr qreal OpacityInvalid = -1;

}

Q_DECLARE_OPERATORS_FOR_FLAGS(Darkly::AnimationModes)
Q_DECLARE_OPERATORS_FOR_FLAGS(Darkly::AnimationParameters)
Q_DECLARE_OPERATORS_FOR_FLAGS(Darkly::Corners)

#endif
