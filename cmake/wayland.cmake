if(NOT LINUX)
    return()
endif()

include(CheckCXXSymbolExists)
include(CMakePushCheckState)
cmake_push_check_state(RESET)
set(CMAKE_REQUIRED_LIBRARIES glfw)
set(CMAKE_REQUIRED_DEFINITIONS
    -DGLFW_INCLUDE_NONE -DGLFW_EXPOSE_NATIVE_WAYLAND -DGLFW_NATIVE_INCLUDE_NONE)
check_cxx_symbol_exists(glfwGetWaylandWindow "GLFW/glfw3.h;GLFW/glfw3native.h" YURI_GLFW_HAS_WAYLAND)
cmake_pop_check_state()
if(NOT YURI_GLFW_HAS_WAYLAND)
    message(FATAL_ERROR "Linux 版 Pixel Journey 需要启用 Wayland 后端的 GLFW。")
endif()

enable_language(C)
find_package(PkgConfig REQUIRED)
pkg_check_modules(WaylandClient REQUIRED IMPORTED_TARGET wayland-client)
pkg_check_modules(WaylandProtocols REQUIRED wayland-protocols>=1.32)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
find_program(WAYLAND_SCANNER wayland-scanner REQUIRED)

set(CURSOR_SHAPE_XML "${WAYLAND_PROTOCOLS_DIR}/staging/cursor-shape/cursor-shape-v1.xml")
set(TABLET_XML "${WAYLAND_PROTOCOLS_DIR}/stable/tablet/tablet-v2.xml")
if(NOT EXISTS "${TABLET_XML}")
    set(TABLET_XML "${WAYLAND_PROTOCOLS_DIR}/unstable/tablet/tablet-unstable-v2.xml")
endif()

set(CURSOR_SHAPE_HEADER "${CMAKE_CURRENT_BINARY_DIR}/cursor-shape-v1-client-protocol.h")
set(CURSOR_SHAPE_CODE "${CMAKE_CURRENT_BINARY_DIR}/cursor-shape-v1-protocol.c")
set(TABLET_CODE "${CMAKE_CURRENT_BINARY_DIR}/tablet-v2-protocol.c")
# cursor-shape 引用了 tablet-v2 的接口定义。
add_custom_command(
    OUTPUT "${CURSOR_SHAPE_HEADER}" "${CURSOR_SHAPE_CODE}" "${TABLET_CODE}"
    COMMAND "${WAYLAND_SCANNER}" client-header "${CURSOR_SHAPE_XML}" "${CURSOR_SHAPE_HEADER}"
    COMMAND "${WAYLAND_SCANNER}" private-code "${CURSOR_SHAPE_XML}" "${CURSOR_SHAPE_CODE}"
    COMMAND "${WAYLAND_SCANNER}" private-code "${TABLET_XML}" "${TABLET_CODE}"
    DEPENDS "${CURSOR_SHAPE_XML}" "${TABLET_XML}"
    VERBATIM
)
target_sources(yuri_lib PRIVATE
    "${CURSOR_SHAPE_HEADER}"
    "${CURSOR_SHAPE_CODE}"
    "${TABLET_CODE}"
)
target_include_directories(yuri_lib PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(yuri_lib PRIVATE PkgConfig::WaylandClient)
