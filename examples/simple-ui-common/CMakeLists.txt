set(simple_core_dir "${CMAKE_CURRENT_SOURCE_DIR}/../simple-core")

# 两个 UI 示例共用的启动代码：注册节点种类并打开 exe 旁 demo-project。
add_library(simple-ui-common STATIC DemoSetup.cpp DemoSetup.hpp)
target_include_directories(simple-ui-common PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}"
  "${simple_core_dir}")
target_link_libraries(simple-ui-common PUBLIC taskgraph::Core)
