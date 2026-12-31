add_library(darklyquickwidgets MODULE)
target_sources(darklyquickwidgets PRIVATE
    framedriver.cpp
    framedriver.h
    quickwidgetinterface.h
    quickwidgetplugin.cpp
)
target_link_libraries(darklyquickwidgets PRIVATE Qt6::QuickWidgets Qt6::Widgets)
install(TARGETS darklyquickwidgets DESTINATION ${KDE_INSTALL_QTPLUGINDIR}/darkly)
