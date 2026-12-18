# ============================================================================
# 第三方依赖配置（窗口系统由 src/platform 自行实现，只保留 Vulkan、FreeType、PNG 等基础依赖）
# ============================================================================

# ----------------------------------------------------------------------------
# FreeType (字形加载与栅格化)
# ----------------------------------------------------------------------------
find_package(Freetype REQUIRED)
list(APPEND THIRD_PARTY_LIBS Freetype::Freetype)
message(STATUS "FreeType version: ${Freetype_VERSION}")

# ----------------------------------------------------------------------------
# libpng (PNG 图像解码)
# ----------------------------------------------------------------------------
find_package(PNG REQUIRED)
list(APPEND THIRD_PARTY_LIBS PNG::PNG)

# ----------------------------------------------------------------------------
# libjpeg-turbo (JPEG 图像解码)
# ----------------------------------------------------------------------------
find_package(JPEG REQUIRED)
list(APPEND THIRD_PARTY_LIBS JPEG::JPEG)
message(STATUS "JPEG version: ${JPEG_VERSION}")

# ----------------------------------------------------------------------------
# expat (SVG 文档解析)
# ----------------------------------------------------------------------------
find_package(expat CONFIG REQUIRED)
list(APPEND THIRD_PARTY_LIBS expat::expat)
message(STATUS "expat version: ${expat_VERSION}")

# ----------------------------------------------------------------------------
# Fontconfig (Linux 系统字体回退)
# ----------------------------------------------------------------------------
if(UNIX AND NOT ANDROID)
    find_package(Fontconfig REQUIRED)
    list(APPEND THIRD_PARTY_LIBS Fontconfig::Fontconfig)
    message(STATUS "Fontconfig version: ${Fontconfig_VERSION}")
endif ()

# ----------------------------------------------------------------------------
# Vulkan (GPU 渲染后端)
# ----------------------------------------------------------------------------
find_package(Vulkan REQUIRED)
list(APPEND THIRD_PARTY_LIBS Vulkan::Vulkan)
if(Vulkan_FOUND)
    message(STATUS "Vulkan SDK Version: ${Vulkan_VERSION}")
endif()

# ----------------------------------------------------------------------------
# Windows 系统库
# ----------------------------------------------------------------------------
if(WIN32)
    # dwmapi：Win32 平台后端用它协商深色标题栏和透明合成
    # d3d11 / dxgi：Direct3D 11 渲染后端；psapi：基准程序读取进程内存
    # comctl32：为自绘标题栏安装和移除窗口子类过程
    list(APPEND THIRD_PARTY_LIBS winmm.lib dwmapi.lib comctl32.lib d3d11.lib dxgi.lib psapi.lib)
endif()
