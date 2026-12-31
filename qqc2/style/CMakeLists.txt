add_subdirectory(impl)
add_subdirectory(quickwidgets)
add_subdirectory(qtquickcontrols)

if(ANDROID)
    install(FILES DarklyLight.colors DarklyDark.colors DESTINATION ${KDE_INSTALL_DATADIR}/color-schemes)
endif()

# The widget style has to find them next to the style, see kstyle/darklyquickstyle.cpp
install(PROGRAMS programs/hdrcalibrator DESTINATION ${KDE_INSTALL_QMLDIR}/org/kde/darkly/programs)
