// Direct3D 11 设备及其恢复边界。旧目标在下次取帧前释放，不持有失效的裸引用。
export module yuri.graphics.rhi.dx11;

export import :shaders;
export import :scene_pass;
export import :device;
export import :swapchain;
export import :offscreen;

import yuri.graphics.rhi.core;
import yuri.graphics.canvas;
import yuri.log;
import win32;
import std;

namespace yuri::graphics::rhi::dx11 {

struct DeviceState {
  std::shared_ptr<Dx11DeviceCore> core = std::make_shared<Dx11DeviceCore>();
  bool pending = false;

  // 在渲染线程惰性换代。创建失败时保留 pending，窗口可在设备恢复可用后继续取帧。
  std::shared_ptr<Dx11DeviceCore> acquire() {
    if (pending || core->removed()) {
      pending = true;
      core = std::make_shared<Dx11DeviceCore>();
      pending = false;
      yuri::info("DX11 设备已重建，适配器 {}", core->adapter_name());
    }
    return core;
  }
};

class WindowSurface final : public Swapchain {
  std::shared_ptr<DeviceState> state_;
  std::shared_ptr<Dx11DeviceCore> current_;
  std::unique_ptr<Dx11Swapchain> surface_;
  SwapchainDesc desc_;

  void refresh() {
    if (surface_ && !state_->pending && current_ == state_->core && !current_->removed()) {
      return;
    }
    surface_.reset();
    if (current_) {
      current_->context()->Flush();
    }
    current_ = state_->acquire();
    surface_ = std::make_unique<Dx11Swapchain>(*current_, desc_);
  }

  bool lost() {
    if (current_ && current_ != state_->core) {
      return true;
    }
    if (state_->pending || state_->core->removed()) {
      state_->pending = true;
      return true;
    }
    return false;
  }

public:
  WindowSurface(std::shared_ptr<DeviceState> state, SwapchainDesc desc) :
    state_(std::move(state)), desc_(desc) {
    refresh();
  }

  Canvas *begin_frame(bool pace) override {
    try {
      refresh();
      return surface_->begin_frame(pace);
    } catch (const std::exception &) {
      if (!lost()) {
        throw;
      }
      return nullptr;
    }
  }

  bool acquire_timed_out() const noexcept override {
    return surface_ && surface_->acquire_timed_out();
  }

  bool end_frame(bool timing) override {
    try {
      if (!surface_ || lost()) {
        return true;
      }
      const bool rebuild = surface_->end_frame(timing);
      counters_ = surface_->counters();
      if (rebuild) {
        state_->pending = true;
      }
      return rebuild;
    } catch (const std::exception &) {
      if (!lost()) {
        throw;
      }
      return true;
    }
  }

  void recreate(std::uint32_t width, std::uint32_t height) override {
    if (width) {
      desc_.width = width;
    }
    if (height) {
      desc_.height = height;
    }
    try {
      if (!surface_ || lost()) {
        refresh();
      } else {
        surface_->recreate(width, height);
      }
    } catch (const std::exception &) {
      if (!lost()) {
        throw;
      }
      surface_.reset();
    }
  }

  void set_present_mode(PresentMode mode) override {
    desc_.present_mode = mode;
    if (surface_) {
      surface_->set_present_mode(mode);
    }
  }

  std::uint32_t width() const noexcept override {
    return surface_ ? surface_->width() : desc_.width;
  }

  std::uint32_t height() const noexcept override {
    return surface_ ? surface_->height() : desc_.height;
  }

  float take_gpu_frame_ms() noexcept override {
    return surface_ ? surface_->take_gpu_frame_ms() : -1.f;
  }
};

class MemorySurface final : public OffscreenTarget {
  std::shared_ptr<DeviceState> state_;
  std::shared_ptr<Dx11DeviceCore> current_;
  std::unique_ptr<Dx11OffscreenTarget> surface_;
  std::uint32_t w_, h_, slots_;

  void refresh() {
    auto next = state_->acquire();
    if (current_ == next && surface_) {
      return;
    }
    surface_.reset();
    current_ = std::move(next);
    surface_ = std::make_unique<Dx11OffscreenTarget>(*current_, w_, h_, slots_);
  }

  bool lost() const {
    return !surface_ || state_->pending || current_ != state_->core || current_->removed();
  }

public:
  MemorySurface(
    std::shared_ptr<DeviceState> state,
    std::uint32_t w,
    std::uint32_t h,
    std::uint32_t n
  ) : state_(std::move(state)), w_(std::max(w, 1u)), h_(std::max(h, 1u)), slots_(n) {
    refresh();
  }

  Canvas *begin_frame() override {
    refresh();
    return surface_->begin_frame();
  }

  void submit(bool timing) override {
    if (lost()) {
      return;
    }
    try {
      surface_->submit(timing);
    } catch (const std::exception &) {
      if (!lost()) {
        throw;
      }
    }
  }

  void wait_idle() override {
    if (!lost()) {
      surface_->wait_idle();
    }
  }

  bool readback_bgra(void *dst, std::size_t row_bytes) override {
    return !lost() && surface_->readback_bgra(dst, row_bytes);
  }

  bool readback_rgba(void *dst, std::size_t row_bytes) override {
    return !lost() && surface_->readback_rgba(dst, row_bytes);
  }

  std::uint32_t width() const noexcept override {
    return w_;
  }

  std::uint32_t height() const noexcept override {
    return h_;
  }

  float take_gpu_frame_ms() noexcept override {
    return surface_ ? surface_->take_gpu_frame_ms() : -1.f;
  }
};

} // namespace yuri::graphics::rhi::dx11

export namespace yuri::graphics::rhi::dx11 {

class Dx11RenderDevice final : public RenderDevice {
public:
  BackendType backend_type() const noexcept override {
    return BackendType::Direct3D11;
  }

  std::string_view adapter_name() const noexcept override {
    return state_->core->adapter_name();
  }

  std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc &desc) override {
    return std::make_unique<WindowSurface>(state_, desc);
  }

  std::unique_ptr<OffscreenTarget>
  create_offscreen_target(std::uint32_t w, std::uint32_t h, std::uint32_t slots) override {
    return std::make_unique<MemorySurface>(state_, w, h, slots);
  }

  void wait_idle() override {
    state_->core->wait_idle();
  }

  bool request_recovery() override {
    state_->pending = true;
    return true;
  }

private:
  std::shared_ptr<DeviceState> state_ = std::make_shared<DeviceState>();
};

[[nodiscard]] std::unique_ptr<RenderDevice> create_dx11_device() {
  return std::make_unique<Dx11RenderDevice>();
}

} // namespace yuri::graphics::rhi::dx11
