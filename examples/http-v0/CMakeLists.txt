set(simple_core_dir "${CMAKE_CURRENT_SOURCE_DIR}/../simple-core")
set(simple_ui_common_dir "${CMAKE_CURRENT_SOURCE_DIR}/../simple-ui-common")

add_executable(tg-http-v0
  main.cpp
  "${simple_ui_common_dir}/DemoSetup.cpp"
  "${simple_core_dir}/AddNode.cpp"
  "${simple_core_dir}/IntNode.cpp")
target_include_directories(tg-http-v0 PRIVATE
  "${simple_ui_common_dir}"
  "${simple_core_dir}")
target_link_libraries(tg-http-v0 PRIVATE taskgraph::HttpService taskgraph::Core)
