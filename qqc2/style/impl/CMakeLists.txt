ecm_add_qml_module(DarklyImpl URI "org.kde.darkly.impl"
    GENERATE_PLUGIN_SOURCE
    DEPENDENCIES
    "QtQuick.Controls"
    "QtQuick.Window"
    "org.kde.kirigami"
)

target_sources(DarklyImpl PRIVATE
    buttonitems.cpp
    buttonitems.h
    cutoutnode.cpp
    cutoutnode.h
    iconitem.cpp
    iconitem.h
    iconlabellayout.cpp
    iconlabellayout.h
    iconlabellayout_p.h
    inputitems.cpp
    inputitems.h
    kcolorutilssingleton.cpp
    kcolorutilssingleton.h
    labelitem.cpp
    labelitem.h
    menuitems.cpp
    menuitems.h
    painteditem.cpp
    painteditem.h
    popupalignment.cpp
    popupalignment.h
    popupwindow.cpp
    popupwindow.h
    programstyle.cpp
    programstyle.h
    qquickicon.cpp
    qquickicon_p.h
    slideritems.cpp
    slideritems.h
    stylemanager.cpp
    stylemanager.h
    styleoptions.cpp
    styleoptions.h
    textaligner.cpp
    textaligner.h
    viewitems.cpp
    viewitems.h
    windowitems.cpp
    windowitems.h

    # painting code of the widget style
    rendering/darkly.h
    rendering/darklyblur.cpp
    rendering/darklyblur.h
    rendering/darklyboxshadowrenderer.cpp
    rendering/darklyboxshadowrenderer.h
    rendering/darklygeometry.h
    rendering/darklyhelper.cpp
    rendering/darklyhelper.h
    rendering/darklypalette.h
    rendering/darklypopupshadow.cpp
    rendering/darklypopupshadow.h
    rendering/darklystateanimation.cpp
    rendering/darklystateanimation.h
)

# the settings are the same as the ones of the widget style, darklyrc
kconfig_add_kcfg_files(DarklyImpl rendering/darklystyleconfigdata.kcfgc)

target_include_directories(DarklyImpl PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/rendering
    ${CMAKE_CURRENT_SOURCE_DIR}/../quickwidgets
    ${CMAKE_CURRENT_BINARY_DIR}
)

set_source_files_properties(BackgroundColor.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(MnemonicText.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(Units.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

ecm_target_qml_sources(DarklyImpl SOURCES
    BackgroundColor.qml
    CheckIndicator.qml
    CursorDelegate.qml
    CursorHandle.qml
    DelegateBackground.qml
    DelegateGeometry.qml
    ControlIcon.qml
    ControlLabel.qml
    IconLabelContent.qml
    IconLabelShortcutContent.qml
    InlineIconLabelContent.qml
    ItemEditor.qml
    ListPopupGeometry.qml
    MnemonicText.qml
    OverlayDimBackground.qml
    OverlayModalBackground.qml
    PopupBackground.qml
    RadioIndicator.qml
    SelectionBackground.qml
    SliderBackground.qml
    SliderHandle.qml
    StandardRectangle.qml
    SwitchIndicator.qml
    Theme.qml
    Units.qml
)

target_link_libraries(DarklyImpl PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::QuickTemplates2
    KF6::ColorScheme
    KF6::ConfigCore
    KF6::ConfigGui
    KF6::GuiAddons
    KF6::IconThemes
    KF6::KirigamiPlatform
    KF6::WindowSystem
)

if (HAVE_DBUS)
    target_link_libraries(DarklyImpl PRIVATE Qt6::DBus)
    target_compile_definitions(DarklyImpl PRIVATE HAVE_QTDBUS=1)
else()
    target_compile_definitions(DarklyImpl PRIVATE HAVE_QTDBUS=0)
endif()

ecm_finalize_qml_module(DarklyImpl EXPORT QQC2DarklyStyleTargets)
