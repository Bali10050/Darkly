ecm_add_qml_module(DarklyStyle URI "org.kde.darkly"
    CLASS_NAME DarklyStylePlugin
    NO_PLUGIN_OPTIONAL
    DESIGNER_SUPPORTED
    DEPENDENCIES
    "QtQuick.Controls"
    "QtQuick.Window"
    "org.kde.kirigami"
    "org.kde.darkly.impl"
    "org.kde.guiaddons"
)

set_source_files_properties(TextContextMenu.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

ecm_target_qml_sources(DarklyStyle SOURCES
    AbstractButton.qml
    ApplicationWindow.qml
    BusyIndicator.qml
    Button.qml
    ButtonGroup.qml
    CheckBox.qml
    CheckDelegate.qml
    ComboBox.qml
    Container.qml
    Control.qml
    DelayButton.qml
    Dial.qml
    Dialog.qml
    DialogButtonBox.qml
    Drawer.qml
    Frame.qml
    GroupBox.qml
    HorizontalHeaderView.qml
    ItemDelegate.qml
    Label.qml
    Menu.qml
    MenuBar.qml
    MenuBarItem.qml
    MenuItem.qml
    MenuSeparator.qml
    MobileTextActionsToolBar.qml
    Page.qml
    PageIndicator.qml
    Pane.qml
    Popup.qml
    ProgressBar.qml
    RadioButton.qml
    RadioDelegate.qml
    RangeSlider.qml
    RoundButton.qml
    ScrollBar.qml
    ScrollIndicator.qml
    ScrollView.qml
    Slider.qml
    SpinBox.qml
    SplitView.qml
    StackView.qml
    SwipeDelegate.qml
    SwipeView.qml
    Switch.qml
    SwitchDelegate.qml
    TabBar.qml
    TabButton.qml
    TextArea.qml
    TextContextMenu.qml
    TextField.qml
    ToolBar.qml
    ToolButton.qml
    ToolSeparator.qml
    ToolTip.qml
    TreeViewDelegate.qml
    Tumbler.qml
    VerticalHeaderView.qml
)

# controls that do not exist in older versions of Qt
if (Qt6_VERSION VERSION_GREATER_EQUAL 6.9)
    ecm_target_qml_sources(DarklyStyle SOURCES TableViewDelegate.qml)
endif()
if (Qt6_VERSION VERSION_GREATER_EQUAL 6.10)
    ecm_target_qml_sources(DarklyStyle SOURCES SearchField.qml)
endif()
if (Qt6_VERSION VERSION_GREATER_EQUAL 6.11)
    ecm_target_qml_sources(DarklyStyle SOURCES DoubleSpinBox.qml)
endif()

target_sources(DarklyStyle PRIVATE
    darklystyleplugin.cpp
    overrides.cpp
    overrides.h
)

target_include_directories(DarklyStyle PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

target_link_libraries(DarklyStyle PRIVATE Qt6::Core Qt6::Qml)

# replacements for controls of applications and libraries that have a background of their own, see overrides.h
set(_overrides
    kcm/kcm_kscreen/OutputPanel.qml
    org/kde/haruna/qml/Footer.qml
    org/kde/haruna/qml/HProgressBar.qml
    org/kde/haruna/qml/VolumeSlider.qml
    org/kde/kalk/NumberButton.qml
    org/kde/kirigamiaddons/components/DialogRoundedBackground.qml
    org/kde/kirigamiaddons/components/FloatingButton.qml
    org/kde/kirigamiaddons/components/RadioSelector.qml
    org/kde/kirigamiaddons/components/SegmentedButton.qml
    org/kde/kirigamiaddons/components/templates/private/RadioSelectorButton.qml
    org/kde/kirigamiaddons/delegates/CheckDelegate.qml
    org/kde/kirigamiaddons/delegates/IndicatorItemDelegate.qml
    org/kde/kirigamiaddons/delegates/RadioDelegate.qml
    org/kde/kirigamiaddons/delegates/RoundedItemDelegate.qml
    org/kde/kirigamiaddons/delegates/RoundedTreeDelegate.qml
    org/kde/kirigamiaddons/formcard/FormCardPage.qml
    org/kde/kirigamiaddons/formcard/FormDelegateBackground.qml
    org/kde/kirigamiaddons/formcard/FormDelegateSeparator.qml
    org/kde/kirigamiaddons/formcard/private/FormCardBackground.qml
    org/kde/kirigamiaddons/settings/SpellcheckingConfigurationModule.qml
    org/kde/klevernotes/contents/ui/sideBar/TreeItem.qml
    org/kde/klevernotes/contents/ui/textEditor/BottomToolBar.qml
    org/kde/neochat/settings/ThemeRadioButton.qml
)
set(DARKLY_OVERRIDES "")
set(DARKLY_ORIGINALS "")
foreach(_override ${_overrides})
    get_filename_component(_path ${_override} DIRECTORY)
    get_filename_component(_name ${_override} NAME_WE)
    # the pages of System Settings are not QML modules
    if (_override MATCHES "^kcm/")
        set(_original "/${_override}")
    else()
        set(_original "/qt/qml/${_override}")
    endif()
    ecm_target_qml_sources(DarklyStyle PRIVATE SOURCES overrides/${_override} PATH overrides/${_path})
    # this is the namespace that qmlcachegen uses for the file
    string(REGEX REPLACE "[/.]" "_" _namespace "/qt/qml/org/kde/darkly/overrides/${_override}")
    string(APPEND DARKLY_OVERRIDES "DARKLY_OVERRIDE(\"${_original}\", \"${_override}\", ${_namespace})\n")
    string(APPEND DARKLY_ORIGINALS "${_name} 1.0 qrc:${_original}?original\n")
endforeach()
configure_file(overridelist.h.in overridelist.h @ONLY)
configure_file(overrides/qmldir.in originals/qmldir @ONLY)
qt6_add_resources(DarklyStyle "originals"
    PREFIX "/qt/qml/org/kde/darkly/originals"
    BASE "${CMAKE_CURRENT_BINARY_DIR}/originals"
    FILES "${CMAKE_CURRENT_BINARY_DIR}/originals/qmldir"
)

if (NOT BUILD_SHARED_LIBS)
    target_link_libraries(DarklyStyle PRIVATE org.kde.darkly)
endif()

ecm_finalize_qml_module(DarklyStyle EXPORT QQC2DarklyStyleTargets)
