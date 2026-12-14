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
  VulkanRenderDevice() :
    adapter_name_(core_.context().physical_device.getProperties().deviceName.data()) {
  }

  ~VulkanRenderDevice() override = default;

  [[nodiscard]] BackendType backend_type() const noexcept override {
    return BackendType::Vulkan;
  }

  [[nodiscard]] std::string_view adapter_name() const noexcept override {
    return adapter_name_;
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
  VulkanDeviceCore core_;    // Vulkan 渲染设备核心资源
  std::string adapter_name_; // 当前选中的物理设备名称
};

/** 创建 Vulkan 渲染设备实例。 */
[[nodiscard]] std::unique_ptr<RenderDevice> create_vulkan_device() {
#if defined(_MSC_VER) && !defined(NDEBUG)
  // MSVC 的 Debug 构建会把 vulkan-hpp 的成员模板经 IFC 带进没有包含其头文件的单元并在本地实例化，
  // 生成的函数体不正确（实测第一处 PhysicalDevice::getMemoryProperties() 就崩溃）；Release
  // 构建不受影响。 本模块按屏障设计不包含 vulkan.hpp，所以 Debug 构建下不提供 Vulkan
  // 后端，改为明确报错
  throw std::runtime_error(
    "MSVC 的 Debug 构建不支持 Vulkan 渲染后端，请改用 Direct3D 11 后端或使用 Release 构建"
  );
#else
  return std::make_unique<VulkanRenderDevice>();
#endif
}

} // namespace yuri::graphics::rhi::vulkan
