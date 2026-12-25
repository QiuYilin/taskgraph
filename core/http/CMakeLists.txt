find_package(Crow CONFIG REQUIRED)
find_package(Threads REQUIRED)

add_library(HttpService STATIC
  src/LocalHttpService.cpp
  include/taskgraph/LocalHttpService.hpp)
add_library(taskgraph::HttpService ALIAS HttpService)

target_include_directories(HttpService PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)
target_compile_definitions(HttpService PRIVATE CROW_DISABLE_STATIC_DIR)
target_link_libraries(HttpService PUBLIC
  taskgraph::Core
  Crow::Crow
  Threads::Threads)
