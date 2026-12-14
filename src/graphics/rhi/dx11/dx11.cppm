//
// Direct3D 11 渲染后端聚合与 RenderDevice 工厂
//

export module yuri.graphics.rhi.dx11;

export import :shaders;
export import :device;
export import :swapchain;
export import :offscreen;

import yuri.graphics.rhi.core;
import std;

export namespace yuri::graphics::rhi::dx11 {

/** 实现 RHI RenderDevice 接口的 Direct3D 11 2D 渲染设备。 */
class Dx11RenderDevice final : public RenderDevice {
public:
  Dx11RenderDevice() = default;
  ~Dx11RenderDevice() override = default;

  [[nodiscard]] BackendType backend_type() const noexcept override {
    return BackendType::Direct3D11;
  }

  [[nodiscard]] std::string_view adapter_name() const noexcept override {
    return core_.adapter_name();
  }

  [[nodiscard]] std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc &desc) override {
    return std::make_unique<Dx11Swapchain>(core_, desc);
  }

  [[nodiscard]] std::unique_ptr<OffscreenTarget> create_offscreen_target(
    const std::uint32_t width,
    const std::uint32_t height,
    const std::uint32_t frames_in_flight
  ) override {
    return std::make_unique<Dx11OffscreenTarget>(core_, width, height, frames_in_flight);
  }

  void wait_idle() override {
    core_.wait_idle();
  }

private:
  Dx11DeviceCore core_; // Direct3D 11 渲染设备核心资源
};

/** 创建 Direct3D 11 渲染设备实例。 */
[[nodiscard]] std::unique_ptr<RenderDevice> create_dx11_device() {
  return std::make_unique<Dx11RenderDevice>();
}

} // namespace yuri::graphics::rhi::dx11
