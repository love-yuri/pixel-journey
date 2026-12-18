/**
 * Vulkan 全局设备上下文模块
 */
export module yuri.vulkan.context;

import yuri.core;
import yuri.vulkan.api;
import yuri.vulkan.detail;
import yuri.log;
import yuri.configuration;
import std;

namespace yuri::vulkan {

using namespace vk;

/**
 * 全局 Vulkan 上下文，负责 Instance/Device/Queue/CommandPool 生命周期管理，不依赖任何窗口库。
 */
export class VulkanContext final {
public:
  Instance instance {};                               // Vulkan 实例
  PhysicalDevice physical_device {};                  // 物理 GPU 设备
  Device logic_device {};                             // 逻辑 GPU 设备
  Queue queue {};                                     // GPU 图形渲染队列
  std::uint32_t queue_family_index = 0;               // 图形队列族索引
  CommandPool command_pool {};                        // 默认命令池
  DispatchLoaderDynamic instance_dynamic_dispatch {}; // 实例动态函数分发器
  std::uint32_t timestamp_valid_bits = 0;             // 队列族支持的时间戳有效位数
  float timestamp_period_ns = 1.0f;                   // 每个时间戳计数的纳秒数

  /** 初始化 Vulkan 实例、物理设备、逻辑设备与默认命令池。 */
  VulkanContext();

  /** 释放命令池、逻辑设备、调试回调与 Vulkan 实例。 */
  ~VulkanContext();

  VulkanContext(const VulkanContext &) = delete;
  VulkanContext &operator=(const VulkanContext &) = delete;

  /**
   * 分配主命令缓冲。
   * @return 分配好的命令缓冲列表
   */
  [[nodiscard]] std::vector<CommandBuffer> allocate_command_buffer() const;

  /**
   * 创建初始已触发状态的 Fence。
   * @return Fence 句柄
   */
  [[nodiscard]] Fence create_fence() const;

  /**
   * 创建 Semaphore。
   * @return Semaphore 句柄
   */
  [[nodiscard]] Semaphore create_semaphore() const;

  /**
   * 获取指定 Surface 的能力参数。
   * @param surface 目标 Surface
   * @return SurfaceCapabilitiesKHR
   */
  [[nodiscard]] SurfaceCapabilitiesKHR get_surface_capabilities(const SurfaceKHR &surface) const;

  /**
   * 获取交换链持有的全部图像。
   * @param swapchain 目标交换链
   * @return 图像列表
   */
  [[nodiscard]] std::vector<Image> get_images(const SwapchainKHR &swapchain) const;

private:
  /** 初始化 Vulkan 实例与调试消息器。 */
  void init_instance();

  DebugUtilsMessengerEXT debug_messenger_ {}; // 调试消息回调句柄
};

VulkanContext::VulkanContext() : instance(nullptr) {
  init_instance();

  auto [device, index] = pick_physical_device_and_graphics_queue(instance);
  this->queue_family_index = index;
  this->physical_device = device;

  const auto [timestamp_bits, timestamp_period] =
    query_timestamp_capabilities(physical_device, queue_family_index);
  this->timestamp_valid_bits = timestamp_bits;
  this->timestamp_period_ns = timestamp_period;

  this->logic_device = create_logical_device(physical_device, queue_family_index);

  // 仅申请了 1 个队列，队列索引固定为 0
  this->queue = this->logic_device.getQueue(queue_family_index, 0);

  this->command_pool = check_vk_result(
    logic_device.createCommandPool(
      { CommandPoolCreateFlagBits::eResetCommandBuffer, queue_family_index }
    ),
    "创建 Command Pool"
  );
}

VulkanContext::~VulkanContext() {
  if (logic_device) {
    void(logic_device.waitIdle());
    if (command_pool) {
      logic_device.destroyCommandPool(command_pool);
    }
    logic_device.destroy();
  }
  if constexpr (is_debug_mode) {
    if (debug_messenger_) {
      instance.destroyDebugUtilsMessengerEXT(debug_messenger_, nullptr, instance_dynamic_dispatch);
    }
  }
  if (instance) {
    instance.destroy();
  }
}

std::vector<CommandBuffer> VulkanContext::allocate_command_buffer() const {
  auto command_buffers = std::vector<CommandBuffer>(command_buffer_size);
  const CommandBufferAllocateInfo alloc_info {
    command_pool, CommandBufferLevel::ePrimary, command_buffer_size
  };
  check_vk_result(
    logic_device.allocateCommandBuffers(&alloc_info, command_buffers.data()), "分配 Command Buffers"
  );
  return command_buffers;
}

Fence VulkanContext::create_fence() const {
  Fence fence;
  constexpr FenceCreateInfo fence_create_info { FenceCreateFlagBits::eSignaled };
  check_vk_result(logic_device.createFence(&fence_create_info, nullptr, &fence), "创建 Fence");
  return fence;
}

Semaphore VulkanContext::create_semaphore() const {
  Semaphore semaphore;
  constexpr SemaphoreCreateInfo semaphore_create_info;
  check_vk_result(
    logic_device.createSemaphore(&semaphore_create_info, nullptr, &semaphore), "创建 Semaphore"
  );
  return semaphore;
}

SurfaceCapabilitiesKHR VulkanContext::get_surface_capabilities(const SurfaceKHR &surface) const {
  return check_vk_result(
    physical_device.getSurfaceCapabilitiesKHR(surface), "获取 Surface Capabilities"
  );
}

std::vector<Image> VulkanContext::get_images(const SwapchainKHR &swapchain) const {
  return check_vk_result(logic_device.getSwapchainImagesKHR(swapchain), "获取 Swap Images");
}

void VulkanContext::init_instance() {
  const detail::instance_create_info info;
  if (const auto res = createInstance(&info, nullptr, &instance); res != Result::eSuccess) {
    throw std::runtime_error(std::format("创建 vulkan_instance 失败, 错误码: {}", to_string(res)));
  }

#ifndef __ANDROID__
  if constexpr (is_debug_mode) {
    instance_dynamic_dispatch = DispatchLoaderDynamic(instance, vkGetInstanceProcAddr);
    const DebugUtilsMessengerCreateInfoEXT create_info {
      {},
      DebugUtilsMessageSeverityFlagBitsEXT::eWarning | DebugUtilsMessageSeverityFlagBitsEXT::eError,
      DebugUtilsMessageTypeFlagBitsEXT::eGeneral | DebugUtilsMessageTypeFlagBitsEXT::eValidation
        | DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
      reinterpret_cast<PFN_DebugUtilsMessengerCallbackEXT>(debugCallback),
      nullptr,
    };

    debug_messenger_ = check_vk_result(
      instance.createDebugUtilsMessengerEXT(create_info, nullptr, instance_dynamic_dispatch),
      "Debug 附加消息"
    );
  }
#endif
}

/** 获取全局唯一 VulkanContext 实例（按需延迟初始化）。 */
VulkanContext *get_vulkan_context() {
  static VulkanContext context;
  return &context;
}

export VulkanContext *vulkan_context() {
  return get_vulkan_context();
}

} // namespace yuri::vulkan
