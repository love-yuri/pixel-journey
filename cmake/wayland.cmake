# Wayland 平台后端（yuri.platform.wayland，基于 waylandpp）。
# waylandpp 只自带核心协议的实现，xdg-shell 等协议要用 wayland-scanner++ 生成后一起编译。
if(NOT LINUX)
    return()
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(WaylandClient++ REQUIRED IMPORTED_TARGET wayland-client++)
pkg_check_modules(WaylandCursor++ REQUIRED IMPORTED_TARGET wayland-cursor++)
pkg_check_modules(XkbCommon REQUIRED IMPORTED_TARGET xkbcommon)
pkg_check_modules(WaylandProtocols REQUIRED wayland-protocols>=1.32)
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
pkg_get_variable(WAYLANDPP_PROTOCOLS_DIR wayland-scanner++ pkgdatadir)
find_program(WAYLAND_SCANNERPP wayland-scanner++ REQUIRED)

set(YURI_WAYLAND_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/wayland-protocols")
set(YURI_WAYLAND_PROTOCOLS_HEADER "${YURI_WAYLAND_GENERATED_DIR}/yuri_wayland_protocols.hpp")
set(YURI_WAYLAND_PROTOCOLS_CODE "${YURI_WAYLAND_GENERATED_DIR}/yuri_wayland_protocols.cpp")
# 生成的实现文件用尖括号包含同名的头文件，所以头文件所在的目录要加入包含路径。
set(YURI_WAYLAND_PROTOCOL_XMLS
    "${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml"
    "${WAYLAND_PROTOCOLS_DIR}/stable/viewporter/viewporter.xml"
    "${WAYLAND_PROTOCOLS_DIR}/staging/cursor-shape/cursor-shape-v1.xml"
    # cursor-shape 的接口定义引用了 tablet-v2
    "${WAYLAND_PROTOCOLS_DIR}/stable/tablet/tablet-v2.xml"
    "${WAYLAND_PROTOCOLS_DIR}/staging/fractional-scale/fractional-scale-v1.xml"
    "${WAYLANDPP_PROTOCOLS_DIR}/protocols/xdg-decoration-unstable-v1.xml")
add_custom_command(
    OUTPUT "${YURI_WAYLAND_PROTOCOLS_HEADER}" "${YURI_WAYLAND_PROTOCOLS_CODE}"
    COMMAND "${WAYLAND_SCANNERPP}" ${YURI_WAYLAND_PROTOCOL_XMLS}
            "${YURI_WAYLAND_PROTOCOLS_HEADER}" "${YURI_WAYLAND_PROTOCOLS_CODE}"
    DEPENDS ${YURI_WAYLAND_PROTOCOL_XMLS}
    VERBATIM
)

target_sources(yuri_lib PRIVATE "${YURI_WAYLAND_PROTOCOLS_CODE}")
target_include_directories(yuri_lib PRIVATE "${YURI_WAYLAND_GENERATED_DIR}")
target_link_libraries(yuri_lib
    PUBLIC
    PkgConfig::WaylandClient++
    PkgConfig::WaylandCursor++
    PkgConfig::XkbCommon
)
