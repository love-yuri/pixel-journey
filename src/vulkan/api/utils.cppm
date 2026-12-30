//
// Created by yuri on 2026/1/10.
//

export module yuri.vulkan.api:utils;

import :core;
import :config;
import yuri.log;
import yuri.configuration;
import yuri.utils;
import std;

export namespace vk {

/**
 * 获取版本字符串
 * @return 返回xx.xx.xx格式
 */
std::string version_string(const std::uint32_t version) {
  return std::format(
    "{}.{}.{}", versionMajor(version), versionMinor(version), versionPatch(version)
  );
}

/**
 * debug callback
 * @return
 */
VkBool32 debugCallback(
  VkDebugUtilsMessageSeverityFlagBitsEXT severity,
  VkDebugUtilsMessageTypeFlagsEXT type,
  const VkDebugUtilsMessengerCallbackDataEXT *data,
  void *userData
) {
  yuri::error("[Vulkan] {}", data->pMessage);
  return false;
}

/**
 * 检查vulkan操作信息是否正确，并可以设置是否抛出异常
 * @tparam ThrowOnError 是否抛出异常
 * @param result 返回值
 * @param msg 操作信息
 */
template <bool ThrowOnError = true>
bool check_vk_result(const Result result, std::string_view msg = "vulkan操作") {
  if (result != Result::eSuccess) {
    const auto error_msg = std::format("{} 失败! 错误码: {}", msg, to_string(result));
    if constexpr (ThrowOnError) {
      throw std::runtime_error(error_msg);
    } else {
      yuri::error(error_msg);
    }
    return false;
  }

  return true;
}

/**
 * 检查vulkan操作信息是否正确，并可以设置是否抛出异常
 * @param res 操作结果
 * @param msg 操作信息
 */
template <typename T>
T check_vk_result(const ResultValue<T> &res, const std::string_view msg = "vulkan操作") {
  if (res.result != Result::eSuccess) {
    const auto error_msg = std::format("{} 失败! 错误码: {}", msg, to_string(res.result));
    throw std::runtime_error(error_msg);
  }

  return res.value;
}

/**
 * 获取物理设备和queue的index，默认返回第一个可用
 * debug
 */
std::tuple<PhysicalDevice, std::uint32_t>
pick_physical_device_and_graphics_queue(const Instance &instance) {
  const auto devices = instance.enumeratePhysicalDevices();
  check_vk_result(devices.result, "获取Graphics");
  yuri::info("找到 {} 个GPU设备", devices.value.size());

  const auto gpu_filter = yuri::env::get("YURI_GPU");
  std::optional<std::tuple<PhysicalDevice, std::uint32_t>> fallback;

  // 遍历组内的每个物理设备
  for (const auto device : devices.value) {
    const PhysicalDeviceProperties props = device.getProperties();
    if constexpr (yuri::is_debug_mode) {
      // 打印设备详细信息
      yuri::info("GPU {}", props.deviceName.data());
      yuri::info("  - API 版本: {}", version_string(props.apiVersion));
      yuri::info("  - 供应商ID: 0x{:X}", props.vendorID);
      yuri::info("  - 设备ID: 0x{:X}", props.deviceID);
      yuri::info("  - 类型: {}", to_string(props.deviceType));
    }

    const auto queueFamilies = device.getQueueFamilyProperties();
    for (std::uint32_t i = 0; i < queueFamilies.size(); ++i) {
      if (queueFamilies[i].queueFlags & QueueFlagBits::eGraphics) {
        if (!gpu_filter || gpu_filter->empty()) {
          return { device, i };
        }
        if (!fallback.has_value()) {
          fallback = { device, i };
        }
        const std::string_view name(props.deviceName.data());
        const std::string_view needle(*gpu_filter);
        auto it = std::ranges::search(name, needle, [](const char a, const char b) {
          return std::tolower(static_cast<unsigned char>(a))
                 == std::tolower(static_cast<unsigned char>(b));
        });
        if (!it.empty()) {
          return { device, i };
        }
        break;
      }
    }
  }

  if (fallback.has_value()) {
    return *fallback;
  }

  throw std::runtime_error("没有发现可用GPU设备!");
}

/**
 * 自动创建逻辑设备
 * @param physical_device 物理设备
 * @param index 需要创建的队列号
 * @return 返回创建设备
 */
Device create_logical_device(const PhysicalDevice &physical_device, const std::uint32_t index) {
  constexpr float queuePriority = 1.0f;
  const DeviceQueueCreateInfo queueCreateInfo { {}, index, 1, &queuePriority };

  // 必须启用的设备扩展（窗口系统）
  const std::vector deviceExtensions = { KHRSwapchainExtensionName };
  constexpr PhysicalDeviceFeatures features {};
  // features.samplerAnisotropy = VK_TRUE; // 需要再开

  DeviceCreateInfo createInfo;
  createInfo.queueCreateInfoCount = 1;
  createInfo.pQueueCreateInfos = &queueCreateInfo;
  createInfo.enabledExtensionCount = static_cast<std::uint32_t>(deviceExtensions.size());
  createInfo.ppEnabledExtensionNames = deviceExtensions.data();
  createInfo.pEnabledFeatures = &features;

  const auto res = physical_device.createDevice(createInfo);
  check_vk_result(res.result, "创建逻辑设备");
  return res.value;
}

/**
 * 检查是否支持所需format
 * @param format_khrs format合集
 * @param format 目标 format
 * @param space_khr 目标 space khr
 * @return 是否支持
 */
bool check_surface_format_support(
  const std::vector<SurfaceFormatKHR> &format_khrs,
  Format format,
  ColorSpaceKHR space_khr
) {
  return std::ranges::any_of(format_khrs, [format, space_khr](const SurfaceFormatKHR &format_khr) {
    return format_khr.format == format && format_khr.colorSpace == space_khr;
  });
}

/**
 * 选择可用的 Surface 颜色格式
 * @param formats 设备支持的 Surface 格式
 * @return 选中的格式
 */
SurfaceFormatKHR choose_surface_format(const std::vector<SurfaceFormatKHR> &formats) {
  if (formats.empty()) {
    throw std::runtime_error("Surface formats 为空，无法创建 swapchain");
  }

  if constexpr (yuri::is_debug_mode) {
    yuri::info("Surface formats count: {}", formats.size());
  }

  if (formats.size() == 1 && formats[0].format == Format::eUndefined) {
    if constexpr (yuri::is_debug_mode) {
      yuri::info(
        "Surface format 为 eUndefined，使用默认格式: format={}, colorSpace={}",
        to_string(defaults::default_surface_format),
        to_string(defaults::default_surface_color_space)
      );
    }
    return { defaults::default_surface_format, defaults::default_surface_color_space };
  }

  constexpr std::array preferred_formats {
    Format::eB8G8R8A8Unorm,
    Format::eR8G8B8A8Unorm,
    Format::eB8G8R8A8Srgb,
    Format::eR8G8B8A8Srgb,
  };

  for (const auto preferred_format : preferred_formats) {
    const auto it =
      std::ranges::find_if(formats, [preferred_format](const SurfaceFormatKHR &format_khr) {
        return format_khr.format == preferred_format
               && format_khr.colorSpace == defaults::default_surface_color_space;
      });
    if (it != formats.end()) {
      if constexpr (yuri::is_debug_mode) {
        yuri::info(
          "Selected surface format: format={}, colorSpace={}",
          to_string(it->format),
          to_string(it->colorSpace)
        );
      }
      return *it;
    }
  }

  std::string supported_formats;
  for (const auto &format_khr : formats) {
    supported_formats += std::format(
      "[format={}, colorSpace={}] ", to_string(format_khr.format), to_string(format_khr.colorSpace)
    );
  }
  throw std::runtime_error(std::format("没有找到可用的 Surface 格式: {}", supported_formats));
}

/**
 * 查找满足类型掩码和属性要求的显存类型索引
 * @param physical_device 物理设备
 * @param type_filter 内存类型位掩码
 * @param properties 所需内存属性标志
 * @return 显存类型索引
 * @throws std::runtime_error 找不到匹配显存类型时抛出
 */
std::uint32_t find_memory_type(
  const PhysicalDevice &physical_device,
  const std::uint32_t type_filter,
  const MemoryPropertyFlags properties
) {
  const auto mem_props = physical_device.getMemoryProperties();
  for (std::uint32_t i = 0; i < mem_props.memoryTypeCount; ++i) {
    if (
      (type_filter & (1u << i)) != 0
      && (mem_props.memoryTypes[i].propertyFlags & properties) == properties
    ) {
      return i;
    }
  }
  throw std::runtime_error("未能找到满足要求的 Vulkan 显存类型");
}

/**
 * 查询队列族的时间戳能力
 * @param device 物理设备
 * @param family 队列族索引
 * @return 时间戳有效位数，以及每个计数代表的纳秒数
 */
std::pair<std::uint32_t, float>
query_timestamp_capabilities(const PhysicalDevice &device, const std::uint32_t family) {
  const auto properties = device.getProperties();
  const auto families = device.getQueueFamilyProperties();
  const std::uint32_t valid_bits =
    family < families.size() ? families[family].timestampValidBits : 0;
  return { valid_bits, properties.limits.timestampPeriod };
}

/**
 * 获取vulkan函数
 * @param name 函数名
 * @param instance 实例
 * @param device device
 * @return 函数指针
 */
PFN_vkVoidFunction vulkan_get_proc(
  const char *name,
  // ReSharper disable once CppParameterMayBeConst
  VkInstance instance,
  // ReSharper disable once CppParameterMayBeConst
  VkDevice device
) {
  if (device != nullptr) {
    return vkGetDeviceProcAddr(device, name);
  }
  return vkGetInstanceProcAddr(instance, name);
}

} // namespace vk
