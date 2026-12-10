set(component Ui)
set(HPP_HEADER_FILES
    ThemeStyle.hpp
    UiScale.hpp
    UiBase.hpp
    Ui.hpp
    UiWidgets.hpp
    I18n.hpp
    NodeHelp.hpp
    NodeDescription.hpp
    UiFonts.hpp
    ActivityIcons.hpp
    IdentityCanvas.hpp
    ActivityBar.hpp
    EditorTabs.hpp
    MonitorWindows.hpp
    PortPin.hpp
    FloatingWindows.hpp
    DockTab.hpp
    PortRow.hpp
    ExplorerRow.hpp
    WorkbenchDocking.hpp
    WorkbenchDockingModel.hpp
    PrimarySideBar.hpp
    NodeCatalogSideBar.hpp
    PickNodeKind.hpp
    EditorArea.hpp
    FlowCanvas.hpp
    FlowCanvasLayout.hpp
    FlowNodeChrome.hpp
    ControlPin.hpp
    CanvasRename.hpp
    Properties.hpp
    Variables.hpp
    Output.hpp
    StatusBar.hpp
    TitleBar.hpp
    ProjectPathDialog.hpp
    HelloImGuiThemeAdapter.hpp
    )

find_package(OpenGL REQUIRED)
find_package(imgui CONFIG REQUIRED)
find_package(unofficial-imgui-node-editor CONFIG REQUIRED)
find_package(hello-imgui CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(${component} INTERFACE)

add_library(${project_name}::${component} ALIAS ${component})

target_include_directories(${component} INTERFACE
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>
    $<INSTALL_INTERFACE:include/taskgraph/Ui>
    )

target_link_libraries(${component} INTERFACE
    ${project_name}::UiModel
    imgui::imgui
    unofficial::imgui-node-editor::imgui-node-editor
    hello-imgui::hello_imgui
    OpenGL::GL
    nlohmann_json::nlohmann_json
    )

# 单头文件工作台在 MSVC 上对象节数可超过默认上限。
if(MSVC)
  target_compile_options(${component} INTERFACE /bigobj)
endif()

# Ui 资源（中文字体及其许可）安装到包内，供下游 taskgraph_ui_copy_assets 复制。
install(DIRECTORY assets/
  DESTINATION ${INSTALL_CMAKEDIR}/assets
  COMPONENT ${component}
  )

###############
# Installation
##
set_target_properties(${component} PROPERTIES PUBLIC_HEADER "${HPP_HEADER_FILES}")

include(GNUInstallDirs)

install(TARGETS ${component}
  EXPORT ${component}Targets
  COMPONENT ${component}
  PUBLIC_HEADER DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/${project_name}/${component}
)

install(EXPORT ${component}Targets
  FILE ${project_name}${component}Targets.cmake
  NAMESPACE ${project_name}::
  DESTINATION ${INSTALL_CMAKEDIR}
  COMPONENT ${component}
)

include(CMakePackageConfigHelpers)

configure_package_config_file(${CMAKE_CURRENT_LIST_DIR}/${project_name}${component}Config.cmake.in
  ${CMAKE_CURRENT_BINARY_DIR}/${project_name}${component}Config.cmake
  INSTALL_DESTINATION ${INSTALL_CMAKEDIR}
)

install(FILES
  ${CMAKE_CURRENT_BINARY_DIR}/${project_name}${component}Config.cmake
  DESTINATION ${INSTALL_CMAKEDIR}
  COMPONENT ${component}
)
