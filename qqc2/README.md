# QQC2 Darkly Style

A style for Qt Quick Controls 2 that looks the same as [Darkly](https://github.com/Bali10050/Darkly) for QtWidgets.

- [x] Rename
- [x] Make it look like darkly
    - [x] Buttons
    - [x] Sliders
    - [x] Checkboxes
    - [x] Radio
    - [x] Lineedit
    - [x] Everything else that has an equivalent in QtWidgets

## Usage

It is used as long as Darkly is the application style, there is nothing else to select. With another application style, everything is the
same as if it was not installed. Applications that are already running have to be restarted, because Qt is not able to change the style
after the controls are loaded.

Only `org.kde.desktop` is replaced, the style that paints with the application style. It is the default of KDE, and most KDE applications also
use it in other environments. Applications with any other style keep it. `QT_STYLE_OVERRIDE=Darkly` selects both of them as well.

Some applications replace their application style with Breeze on their own, for example Easy Effects. They still use this one while Darkly is
selected in the settings.

Applications without support for QtWidgets do not have an application style. The calibration of HDR is one of them, but it also uses this style
if it is started by System Settings, see `style/impl/programstyle.h`. All others only use it with an environment variable:

```
QT_QUICK_CONTROLS_STYLE=org.kde.darkly minuet
```

This has priority over the application style, so it is better to not set it for the whole session: it would still be there with another
application style, and Nextcloud uses Fusion with it. `QT_QUICK_CONTROLS_STYLE=org.kde.desktop` is the opposite, and never uses this style.

The widget style is responsible for all of this, see `kstyle/darklyquickstyle.h`. It has to be built together with this style.

## Settings

There are none of its own. The style reads `darklyrc`, so that everything that is changed in the settings of Darkly applies to both of them,
without having to restart the application. Colors, including translucent ones, are taken from the color scheme.

The opacities of Dolphin's side bar and view are used for the side bars and pages of all applications.

## Building

ECM, Qt 6.8 and KDE Frameworks 6.14 (Config, ColorScheme, GuiAddons, IconThemes, Kirigami, WindowSystem) are needed.

```
mkdir build && cd build
cmake -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBDIR=lib -DBUILD_TESTING=OFF ..
make -j $(nproc)
sudo make install
```

## How it works

`style/impl/rendering` contains the painting code of the widget style without its dependency on QtWidgets. `PaintedItem` uses it to
paint an image with exactly one pixel for each physical one, at any scale factor, and `StateAnimation` has the same behavior as the
animations of widgets. They are advanced once per frame, no matter which refresh rate the display has.

In a translucent window, everything with a background that is on top of something else has to cut it out first, same as the floating status
bar of Dolphin. `CutoutNode` replaces the pixels that are already there. It is used by all bars, headers, side bars, floating buttons and
popups, and `PlasmaDesktopTheme` adds one to each rectangle with a background color of the theme. This includes the ones that are only a
bit translucent on their own, like the notifications of Kirigami, because the text behind of them would still be visible. If a part of the
window has an opacity of its own, everything on top of it with the same color gets it as well, for example the rows of a table.

Translucent menus and tool tips are windows of their own, because a compositor can only blur what is behind a window. Qt opens them before
it knows their size, ignores their position on Wayland, and loses clicks outside of them. `PopupWindow` takes care of this, so that they
behave like the menus of widgets. Opaque ones stay inside of the window of the application.

Text fields have the same context menu as QLineEdit, with the translations of Qt.

Pages of System Settings are QQuickWidgets, which Qt blends over the background of the window. This leaves dark edges around texts and
icons if the window is translucent, so that the page has to replace the background instead. Animations are also different there: Qt
advances them every 16 ms on any display, and they jump if something takes longer. `FrameDriver` makes sure that everything in such a page
moves with the refresh rate, including the pages themselves and scrolling. Both are done by the plugin in `style/quickwidgets`. It is only
loaded if there is a QQuickWidget, and nothing else depends on QtWidgets.

Texts are rendered by the font engine for each size, the same way as in QtWidgets, and never scaled. There is no subpixel antialiasing in
translucent windows, because its colors would be visible.

Lists with a frame have the same items as QListView. Lists without one look like the side bar of Dolphin, including the height of the
rows, which depends on the size of the icons. Scrollbars have a margin on both sides, so that the contents do not have another one there.

Controls that do not exist in QtWidgets consist of the parts of other widgets. For example, a switch has the handle of a slider, and a
busy indicator looks like a dial. There are no SVG files.

Some applications, and the controls of Kirigami Add-ons, paint a background of their own, so that a style is not asked for it. These are
replaced by the files in `style/qtquickcontrols/overrides` when they are loaded, without changing the applications. `overrides.h` explains
how to add more of them. Everything stays the way it is in the application if the original has changed too much. The controls of Kirigami
itself are in `kirigami-plasmadesktop-integration`.

If something is changed in Darkly, it can be copied to the function with the same name in `darklyhelper.cpp`. `darkly.kcfg` is the
same file in both repositories.
