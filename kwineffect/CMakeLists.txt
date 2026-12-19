kcoreaddons_add_plugin(floatingTitlebar
    SOURCES floatingTitlebar.cpp
    INSTALL_NAMESPACE "kwin/effects/plugins"
)
target_link_libraries(floatingTitlebar
    PRIVATE
        KWin::kwin
        KDecoration3::KDecoration
)
