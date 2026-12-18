# 递归收集所有 C++ 模块单元；新增目录或模块文件时自动触发 CMake 重配置。
file(GLOB_RECURSE CPPM_MODULES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/src/*.cppm
)

# 平台与渲染后端只在对应的系统上编译
if(NOT ANDROID)
    list(FILTER CPPM_MODULES EXCLUDE REGEX ".*/src/graphics/rhi/gles/.*\\.cppm$")
    list(FILTER CPPM_MODULES EXCLUDE REGEX ".*/src/platform/android/.*\\.cppm$")
endif()
if(NOT LINUX OR ANDROID)
    list(REMOVE_ITEM CPPM_MODULES "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/wayland/wayland.cppm")
endif()
if(NOT WIN32)
    list(REMOVE_ITEM CPPM_MODULES "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/win32/win32.cppm")
    list(FILTER CPPM_MODULES EXCLUDE REGEX ".*/src/win32/.*\\.cppm$")
    list(FILTER CPPM_MODULES EXCLUDE REGEX ".*/src/graphics/rhi/dx11/.*\\.cppm$")
endif()

set(PROJECT_SOURCES ${CPPM_MODULES})
