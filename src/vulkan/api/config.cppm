//
// Created by yuri on 2026/1/10.
//

export module yuri.vulkan.api:config;

import :core;

export namespace vk::defaults {

// 使用的vulkan版本；Android 设备可能只支持到 1.3
#ifdef __ANDROID__
constexpr auto vulkan_api_version = makeVersion(1, 3, 0);
#else
constexpr auto vulkan_api_version = makeVersion(1, 4, 0);
#endif

// debug 扩展名称
constexpr auto vulkan_debug_extension_name = EXTDebugUtilsExtensionName;

// 验证层layer名称
constexpr auto vulkan_layer_khronos_validation = "VK_LAYER_KHRONOS_validation";

/**
 * 默认使用以下两个，大部分设备都支持
 * 默认不会进行检查
 */
constexpr auto default_surface_format = Format::eB8G8R8A8Unorm;             // 默认format
constexpr auto default_surface_color_space = ColorSpaceKHR::eSrgbNonlinear; // 默认color_space

/**
 * 创建渲染表面所需的实例扩展。
 * 窗口系统在编译期确定（与 :core 的全局片段选用同一组平台宏），所以不需要窗口库在运行时查询。
 * 这里不能判断 VK_USE_PLATFORM_* 宏：它们只在 :core 的全局模块片段里存在。
 */
constexpr std::array surface_instance_extensions = {
#ifdef __ANDROID__
  KHRSurfaceExtensionName,
  KHRAndroidSurfaceExtensionName,
#elifdef __linux__
  KHRSurfaceExtensionName,
  KHRWaylandSurfaceExtensionName,
#elifdef _WIN32
  KHRSurfaceExtensionName,
  KHRWin32SurfaceExtensionName,
#else
  KHRSurfaceExtensionName,
#endif
};

/**
 * 操作2d image 默认range
 */
constexpr ImageSubresourceRange default_color_2d_range {
  ImageAspectFlagBits::eColor, // 操作image，这里只能是eColor
  0,                           // 操作第 0 层mip
  1,                           // 仅操作 1 层mip
  0,                           // 从第0个layers开始操作
  1,                           // 仅操作1个layer
};

} // namespace vk::defaults
