//
// Vulkan 渲染后端聚合与 RenderDevice 工厂
//

export module yuri.graphics.rhi.vulkan;

export import :shaders;
export import :device;
export import :swapchain;
export import :offscreen;

import yuri.graphics.rhi.core;
import std;

export namespace yuri::graphics::rhi::vulkan {

/** 实现 RHI RenderDevice 接口的 Vulkan 2D 渲染设备。 */
class VulkanRenderDevice final : public RenderDevice {
public:
  VulkanRenderDevice() = default;
  ~VulkanRenderDevice() override = default;

  [[nodiscard]] BackendType backend_type() const noexcept override {
    return BackendType::Vulkan;
  }

  [[nodiscard]] std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc &desc) override {
    return std::make_unique<VulkanSwapchain>(core_, desc);
  }

  [[nodiscard]] std::unique_ptr<OffscreenTarget> create_offscreen_target(
    const std::uint32_t width,
    const std::uint32_t height,
    const std::uint32_t frames_in_flight
  ) override {
    return std::make_unique<VulkanOffscreenTarget>(core_, width, height, frames_in_flight);
  }

  void wait_idle() override {
    core_.wait_idle();
  }

private:
  VulkanDeviceCore core_; // Vulkan 渲染设备核心资源
};

/** 创建 Vulkan 渲染设备实例。 */
[[nodiscard]] std::unique_ptr<RenderDevice> create_vulkan_device() {
  return std::make_unique<VulkanRenderDevice>();
}

} // namespace yuri::graphics::rhi::vulkan
