if (BUILD_SHARED_LIBS)
    add_library(org.kde.darkly MODULE)
else()
    add_library(org.kde.darkly)
endif()

target_sources(org.kde.darkly PRIVATE
    plasmadesktoptheme.cpp
    kirigamiplasmafactory.cpp
    units.cpp
)

target_link_libraries(org.kde.darkly
    PUBLIC
        Qt6::Core
        KF6::KirigamiPlatform
    PRIVATE
        Qt6::Qml
        Qt6::Quick
        KF6::GuiAddons
        KF6::ColorScheme
        KF6::IconThemes
)

if (HAVE_DBUS)
    target_link_libraries(org.kde.darkly
        PRIVATE
        Qt6::DBus
    )
    target_compile_definitions(org.kde.darkly PRIVATE -DHAVE_QTDBUS=1)
else()
    target_compile_definitions(org.kde.darkly PRIVATE -DHAVE_QTDBUS=0)
endif()

if(ANDROID)
    set_target_properties(org.kde.darkly PROPERTIES OUTPUT_NAME libplugins_kf6_kirigami_platform_org.kde.darkly)
endif()

# The window decoration has the same file name. Without a folder of its own, one of them would replace the other before they are installed
set_target_properties(org.kde.darkly PROPERTIES LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/kf6/kirigami/platform")

if (NOT BUILD_SHARED_LIBS)
    target_compile_definitions(org.kde.darkly PRIVATE QT_STATICPLUGIN=1)
    set_target_properties(org.kde.darkly PROPERTIES QT_PLUGIN_CLASS_NAME KirigamiPlasmaFactory)
    __qt_internal_add_static_plugin_init_object_library(org.kde.darkly plugin_init_target)
    __qt_internal_propagate_object_library(org.kde.darkly "${plugin_init_target}")
endif()

install(TARGETS org.kde.darkly ${plugin_init_target} DESTINATION ${KDE_INSTALL_PLUGINDIR}/kf6/kirigami/platform EXPORT QQC2DarklyStyleTargets)

# Kirigami looks for the controls of a style in its own folder. They must not be installed anywhere else, because this folder is what it
# recognizes its own installation by. Older versions do not use the ones of org.kde.desktop anymore if there is a folder for the style
if(KF6KirigamiPlatform_VERSION VERSION_GREATER_EQUAL "6.24" AND EXISTS "${KDE_INSTALL_FULL_QMLDIR}/org/kde/kirigami/qmldir")
    install(FILES AbstractCard.qml Chip.qml InlineMessage.qml ListSectionHeader.qml NavigationTabButton.qml OverlaySheet.qml DESTINATION ${KDE_INSTALL_QMLDIR}/org/kde/kirigami/styles/org.kde.darkly)
else()
    message(STATUS "The controls for Kirigami are not installed, it is too old or in another prefix")
endif()
