# ui 模块测试。由 ui/CMakeLists.txt 在 taskgraph::Ui 定义之后加入，只在 TASKGRAPH_UI=imgui 时编译。
# session_test：会话。
# theme_test：工作台主题。
# theme_switch_test：运行中切主题不重复缩放 metrics。
# workbench_parts_test：工作台扩展点。
# workbench_docking_test：工作台停靠声明式模型。
# path_dialog_test：选择路径。
# explorer_project_actions_test：主侧栏工程名行。
# workbench_edits_test：编辑区拉线、主侧栏新建节点和新建图、连线变量。
# workbench_clipboard_test：工作台剪切、复制、粘贴、原位复制和空格种类列表。
# i18n_test：中英文切换、后注册覆盖与窗口稳定 ID。
# node_description_test：Quick Pick 悬停说明窗与右键说明窗可缩放。
# node_catalog_test：节点目录默认生成、读写、失效 type_id、操作与筛选。
# node_catalog_focus_test：Node Catalog 左右键焦点与右键菜单路由。
# node_type_descriptions_test：用户覆盖节点类型说明的读写与解析。
# window_buttons_test：各停靠窗口 / 编辑区页签的标题栏和关闭按钮仍在。
# control_pin_test：画布 exec 引脚悬停 tooltip 锚在引脚旁。
# flow_canvas_pin_edge_test：画布所有节点的输入 / 输出引脚贴内容边。
# flow_canvas_layout_test：没有坐标的图按控制边自动排版，列不重叠。
# flow_node_chrome_test：条件 / 变量节点的角色色、圆角与标题色带。

find_package(GTest CONFIG REQUIRED)
include(GoogleTest)

function(taskgraph_add_ui_gtest target)
  target_link_libraries(${target} PRIVATE GTest::gtest_main)
  # 多配置生成器在生成阶段还没有对应配置的可执行文件，登记推迟到 ctest。
  gtest_discover_tests(${target} DISCOVERY_MODE PRE_TEST)
endfunction()

add_executable(session_test session_test.cpp)
target_link_libraries(session_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(session_test)

add_executable(monitor_workspace_test monitor_workspace_test.cpp)
target_link_libraries(monitor_workspace_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(monitor_workspace_test)

add_executable(theme_test theme_test.cpp)
target_link_libraries(theme_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(theme_test)

add_executable(theme_switch_test theme_switch_test.cpp)
target_link_libraries(theme_switch_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(theme_switch_test)

add_executable(workbench_parts_test workbench_parts_test.cpp)
target_link_libraries(workbench_parts_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(workbench_parts_test)

add_executable(workbench_docking_test workbench_docking_test.cpp)
target_link_libraries(workbench_docking_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(workbench_docking_test)

add_executable(path_dialog_test path_dialog_test.cpp)
target_link_libraries(path_dialog_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(path_dialog_test)

add_executable(explorer_project_actions_test explorer_project_actions_test.cpp)
target_link_libraries(explorer_project_actions_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(explorer_project_actions_test)

add_executable(workbench_edits_test workbench_edits_test.cpp)
target_link_libraries(workbench_edits_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(workbench_edits_test)

add_executable(workbench_clipboard_test workbench_clipboard_test.cpp)
target_link_libraries(workbench_clipboard_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(workbench_clipboard_test)

add_executable(undo_test undo_test.cpp)
target_link_libraries(undo_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(undo_test)

add_executable(i18n_test i18n_test.cpp)
target_link_libraries(i18n_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(i18n_test)

add_executable(node_description_test node_description_test.cpp)
target_link_libraries(node_description_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(node_description_test)

add_executable(node_catalog_test node_catalog_test.cpp)
target_link_libraries(node_catalog_test PRIVATE taskgraph::Core taskgraph::UiModel)
taskgraph_add_ui_gtest(node_catalog_test)

add_executable(node_catalog_focus_test node_catalog_focus_test.cpp)
target_link_libraries(node_catalog_focus_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(node_catalog_focus_test)

add_executable(node_type_descriptions_test node_type_descriptions_test.cpp)
target_link_libraries(node_type_descriptions_test PRIVATE taskgraph::UiModel)
taskgraph_add_ui_gtest(node_type_descriptions_test)

add_executable(window_buttons_test window_buttons_test.cpp)
target_link_libraries(window_buttons_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(window_buttons_test)

add_executable(control_pin_test control_pin_test.cpp)
target_link_libraries(control_pin_test PRIVATE taskgraph::Ui)
taskgraph_add_ui_gtest(control_pin_test)

add_executable(flow_canvas_pin_edge_test flow_canvas_pin_edge_test.cpp)
target_link_libraries(flow_canvas_pin_edge_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(flow_canvas_pin_edge_test)

add_executable(flow_canvas_layout_test flow_canvas_layout_test.cpp)
target_link_libraries(flow_canvas_layout_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(flow_canvas_layout_test)

add_executable(flow_node_chrome_test flow_node_chrome_test.cpp)
target_link_libraries(flow_node_chrome_test PRIVATE taskgraph::Core taskgraph::Ui)
taskgraph_add_ui_gtest(flow_node_chrome_test)
