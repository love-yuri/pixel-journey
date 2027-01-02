//
// Direct3D 11 窗口交换链实现（支持 Flip-Discard、ALLOW_TEARING、透明窗口与内联 GPU 时间戳）
//

export module yuri.graphics.rhi.dx11:swapchain;

import :device;
import win32;
import yuri.graphics.rhi.core;
import yuri.graphics.canvas;
import yuri.log;
import std;
import yuri.profiling;

export namespace yuri::graphics::rhi::dx11 {

/** 基于 DXGI SwapChain1 的 Win32 窗口呈现实现。 */
class Dx11Swapchain final : public Swapchain {
public:
  /**
   * 为指定 Win32 原生窗口创建 DXGI 交换链。
   * @param core 共享 D3D11 设备核心
   * @param desc 交换链配置描述
   */
  Dx11Swapchain(Dx11DeviceCore &core, const SwapchainDesc &desc);

  /** 释放交换链及关联的渲染目标视图与时间戳查询。 */
  ~Dx11Swapchain() override;

  Dx11Swapchain(const Dx11Swapchain &) = delete;
  Dx11Swapchain &operator=(const Dx11Swapchain &) = delete;

  [[nodiscard]] Canvas *begin_frame(bool pace = true) override;

  [[nodiscard]] bool acquire_timed_out() const noexcept override {
    return acquire_timed_out_;
  }

  [[nodiscard]] bool end_frame(bool enable_gpu_timing = false) override;
  void recreate(std::uint32_t width, std::uint32_t height) override;
  void set_present_mode(PresentMode mode) override;

  [[nodiscard]] std::uint32_t width() const noexcept override {
    return width_;
  }

  [[nodiscard]] std::uint32_t height() const noexcept override {
    return height_;
  }

  [[nodiscard]] float take_gpu_frame_ms() noexcept override;

private:
  /** 单个 GPU 时间戳查询环槽位。 */
  struct TimingSlot {
    win32::ComPtr<win32::ID3D11Query> disjoint; // 频率与连续性查询
    win32::ComPtr<win32::ID3D11Query> begin;    // 帧起始时间戳
    win32::ComPtr<win32::ID3D11Query> end;      // 帧结束时间戳
    bool pending = false;                       // 是否有尚未读取的计时数据
  };

  static constexpr std::size_t kTimingSlots = 4; // 计时查询环大小，覆盖飞行中帧

  /** 首次创建 DXGI 交换链与后备缓冲 RTV。 */
  void create_swapchain();

  /** 获取交换链后备缓冲并创建渲染目标视图。 */
  void create_backbuffer_rtv();

  /** 释放后备缓冲 RTV（ResizeBuffers 前必须先解除全部引用）。 */
  void release_backbuffer_rtv() noexcept;

  /** 尝试非阻塞读取指定槽位的 GPU 耗时（毫秒）。 */
  [[nodiscard]] std::optional<float> poll_timing_slot(std::size_t slot);

  Dx11DeviceCore &core_;                                 // 共享 D3D11 设备核心
  win32::HWND hwnd_ = nullptr;                           // 目标 Win32 窗口句柄
  std::uint32_t width_ = 0;                              // 帧缓冲宽度（像素）
  std::uint32_t height_ = 0;                             // 帧缓冲高度（像素）
  bool transparent_ = false;                             // 是否请求透明合成
  bool flip_model_ = true;                               // 是否使用 FLIP_DISCARD 现代翻转模型
  bool allow_tearing_ = false;                           // 交换链是否启用了 ALLOW_TEARING 标志
  PresentMode present_mode_ = PresentMode::Fifo;         // 期望呈现模式
  win32::ComPtr<win32::IDXGISwapChain1> swapchain_;      // DXGI 交换链
  win32::ComPtr<win32::ID3D11RenderTargetView> rtv_;     // 后备缓冲 RTV
  std::array<TimingSlot, kTimingSlots> timing_slots_ {}; // GPU 计时查询环
  std::size_t timing_index_ = 0;                         // 下一个待写入的计时槽位
  win32::HANDLE frame_ready_ = nullptr;                  // DXGI 允许开始下一帧的信号
  win32::UINT flags_ = 0;                                // ResizeBuffers 必须沿用创建时的等待标志
  bool pace_ = true;                                     // 当前帧是否负责限速
  bool acquire_timed_out_ = false;                       // DXGI 尚未释放帧额度
  bool waited_for_frame_ = false;                        // 本帧已等待过交换链，避免重复等待 DWM
  bool frame_active_ = false;                            // begin_frame 是否已激活本帧
  std::uint32_t unwaited_presents_ = 0;                  // 连续未等待垂直同步就返回的呈现次数
  float gpu_frame_ms_ = -1.0f;                           // 最近采集到的 GPU 耗时（毫秒）
  Canvas canvas_;                                        // 本交换链复用的 2D 画布
};

} // namespace yuri::graphics::rhi::dx11

namespace yuri::graphics::rhi::dx11 {

// 单次呈现耗时低于它视为没有等待垂直同步；正常等待的时长在 0 到一个刷新周期之间均匀分布
constexpr auto kPresentWaitThreshold = std::chrono::microseconds(250);
// 连续多少次没有等待才认定窗口被遮挡：可见窗口偶尔也会在垂直同步临近时快速返回
constexpr std::uint32_t kUnwaitedPresentRun = 3;

Dx11Swapchain::Dx11Swapchain(Dx11DeviceCore &core, const SwapchainDesc &desc) :
  core_(core), width_(desc.width), height_(desc.height), transparent_(desc.transparent),
  present_mode_(desc.present_mode) {
  if (desc.window.kind != NativeWindowHandle::Kind::Win32 || desc.window.window == nullptr) {
    throw std::runtime_error("创建 DX11 Swapchain 失败: 缺少有效的 Win32 窗口句柄");
  }
  hwnd_ = static_cast<win32::HWND>(desc.window.window);

  if (width_ == 0 || height_ == 0) {
    win32::RECT client {};
    if (win32::GetClientRect(hwnd_, &client) != win32::kFalse) {
      width_ = static_cast<std::uint32_t>(std::max<win32::LONG>(client.right, 0));
      height_ = static_cast<std::uint32_t>(std::max<win32::LONG>(client.bottom, 0));
    }
  }

  auto *const dev = core_.device();
  const win32::D3D11_QUERY_DESC disjoint_desc { win32::D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
  const win32::D3D11_QUERY_DESC ts_desc { win32::D3D11_QUERY_TIMESTAMP, 0 };
  for (auto &slot : timing_slots_) {
    check_hr(dev->CreateQuery(&disjoint_desc, slot.disjoint.put()), "创建交换链 Disjoint 查询");
    check_hr(dev->CreateQuery(&ts_desc, slot.begin.put()), "创建交换链起始时间戳查询");
    check_hr(dev->CreateQuery(&ts_desc, slot.end.put()), "创建交换链结束时间戳查询");
  }

  if (width_ > 0 && height_ > 0) {
    create_swapchain();
  }
}

Dx11Swapchain::~Dx11Swapchain() {
  release_backbuffer_rtv();
  if (frame_ready_) {
    win32::CloseHandle(std::exchange(frame_ready_, nullptr));
  }
  swapchain_.reset();
}

void Dx11Swapchain::create_swapchain() {
  release_backbuffer_rtv();
  if (frame_ready_) {
    win32::CloseHandle(std::exchange(frame_ready_, nullptr));
  }
  swapchain_.reset();

  if (width_ == 0 || height_ == 0) {
    return;
  }

  // 透明窗口依赖 DwmEnableBlurBehindWindow 的 BitBlt 合成，使用 DISCARD 模型；
  // 常规不透明窗口使用性能最优的 FLIP_DISCARD 现代翻转模型
  flip_model_ = !transparent_;
  allow_tearing_ = flip_model_ && core_.tearing_supported();

  win32::DXGI_SWAP_CHAIN_DESC1 sc_desc {};
  sc_desc.Width = width_;
  sc_desc.Height = height_;
  sc_desc.Format = win32::DXGI_FORMAT_B8G8R8A8_UNORM;
  sc_desc.SampleDesc.Count = 1;
  sc_desc.BufferUsage = win32::kDxgiUsageRenderTargetOutput;
  sc_desc.BufferCount = flip_model_ ? 3u : 2u;
  sc_desc.Scaling = flip_model_ ? win32::DXGI_SCALING_NONE : win32::DXGI_SCALING_STRETCH;
  sc_desc.SwapEffect =
    flip_model_ ? win32::DXGI_SWAP_EFFECT_FLIP_DISCARD : win32::DXGI_SWAP_EFFECT_DISCARD;
  sc_desc.AlphaMode = win32::DXGI_ALPHA_MODE_IGNORE;
  sc_desc.Flags = allow_tearing_ ? win32::DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0u;

  // 由 DXGI 在开始绘制前发放帧额度，避免 CPU 超前采样动画或在首个绘制命令里阻塞。
  if (flip_model_) {
    sc_desc.Flags |= win32::DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
  }
  auto *const factory = core_.factory();
  win32::HRESULT hr = factory->CreateSwapChainForHwnd(
    core_.device(), hwnd_, &sc_desc, nullptr, nullptr, swapchain_.put()
  );
  if (win32::failed(hr) && flip_model_) {
    sc_desc.Flags &= ~win32::DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
    hr = factory->CreateSwapChainForHwnd(
      core_.device(), hwnd_, &sc_desc, nullptr, nullptr, swapchain_.put()
    );
  }
  if (win32::failed(hr) && flip_model_) {
    // 极旧系统不支持 FLIP_DISCARD 时回退到传统 DISCARD 模型
    flip_model_ = false;
    allow_tearing_ = false;
    sc_desc.BufferCount = 2u;
    sc_desc.Scaling = win32::DXGI_SCALING_STRETCH;
    sc_desc.SwapEffect = win32::DXGI_SWAP_EFFECT_DISCARD;
    sc_desc.Flags = 0u;
    hr = factory->CreateSwapChainForHwnd(
      core_.device(), hwnd_, &sc_desc, nullptr, nullptr, swapchain_.put()
    );
  }
  check_hr(hr, "创建 DXGI 交换链");

  flags_ = sc_desc.Flags;
  if (flags_ & win32::DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT) {
    win32::ComPtr<win32::IDXGISwapChain2> chain;
    if (!win32::failed(
          swapchain_->QueryInterface(win32::iid_of<win32::IDXGISwapChain2>(), chain.put_void())
        )) {
      // 三缓冲保留两帧额度，使合成器取帧与下一帧绘制能重叠，避免多窗口时错过刷新。
      chain->SetMaximumFrameLatency(2);
      frame_ready_ = chain->GetFrameLatencyWaitableObject();
    }
  }
  // 禁止 DXGI 拦截 Alt+Enter 强制切换独占全屏
  static_cast<void>(factory->MakeWindowAssociation(hwnd_, win32::kDxgiMwaNoAltEnter));

  create_backbuffer_rtv();
}

void Dx11Swapchain::create_backbuffer_rtv() {
  win32::ComPtr<win32::ID3D11Texture2D> backbuffer;
  check_hr(
    swapchain_->GetBuffer(0, win32::iid_of<win32::ID3D11Texture2D>(), backbuffer.put_void()),
    "获取交换链后备缓冲"
  );
  check_hr(
    core_.device()->CreateRenderTargetView(backbuffer.get(), nullptr, rtv_.put()),
    "创建交换链后备缓冲 RTV"
  );
}

void Dx11Swapchain::release_backbuffer_rtv() noexcept {
  if (auto *const ctx = core_.context(); ctx != nullptr) {
    win32::ID3D11RenderTargetView *const null_rtv = nullptr;
    ctx->OMSetRenderTargets(1, &null_rtv, nullptr);
  }
  rtv_.reset();
}

void Dx11Swapchain::recreate(const std::uint32_t width, const std::uint32_t height) {
  if (width > 0) {
    width_ = width;
  }
  if (height > 0) {
    height_ = height;
  }
  if (width_ == 0 || height_ == 0) {
    return;
  }

  if (!swapchain_) {
    create_swapchain();
    return;
  }

  release_backbuffer_rtv();
  core_.context()->Flush();
  const win32::HRESULT hr =
    swapchain_->ResizeBuffers(0, width_, height_, win32::DXGI_FORMAT_UNKNOWN, flags_);
  if (hr == win32::kDxgiErrorDeviceRemoved || hr == win32::kDxgiErrorDeviceReset) {
    throw std::runtime_error(
      std::format("DX11 交换链调整尺寸失败，设备已丢失 (0x{:08X})", static_cast<std::uint32_t>(hr))
    );
  }
  if (win32::failed(hr)) {
    create_swapchain();
    return;
  }
  create_backbuffer_rtv();
}

void Dx11Swapchain::set_present_mode(const PresentMode mode) {
  present_mode_ = mode;
}

std::optional<float> Dx11Swapchain::poll_timing_slot(const std::size_t index) {
  auto &slot = timing_slots_[index];
  if (!slot.pending) {
    return std::nullopt;
  }
  auto *const ctx = core_.context();
  win32::D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint {};
  if (
    ctx->GetData(
      slot.disjoint.get(), &disjoint, sizeof(disjoint), win32::D3D11_ASYNC_GETDATA_DONOTFLUSH
    )
    != win32::kSOk
  ) {
    return std::nullopt;
  }
  win32::UINT64 begin_ts = 0;
  win32::UINT64 end_ts = 0;
  if (
    ctx->GetData(
      slot.begin.get(), &begin_ts, sizeof(begin_ts), win32::D3D11_ASYNC_GETDATA_DONOTFLUSH
    ) != win32::kSOk
    || ctx->GetData(slot.end.get(), &end_ts, sizeof(end_ts), win32::D3D11_ASYNC_GETDATA_DONOTFLUSH)
         != win32::kSOk
  ) {
    return std::nullopt;
  }
  slot.pending = false;
  if (disjoint.Disjoint != win32::kFalse || disjoint.Frequency == 0 || end_ts <= begin_ts) {
    return std::nullopt;
  }
  return static_cast<float>(
    static_cast<double>(end_ts - begin_ts) * 1000.0 / static_cast<double>(disjoint.Frequency)
  );
}

Canvas *Dx11Swapchain::begin_frame(const bool pace) {
  acquire_timed_out_ = false;
  if (width_ == 0 || height_ == 0) {
    return nullptr;
  }
  if (!swapchain_ || !rtv_) {
    create_swapchain();
    if (!rtv_) {
      return nullptr;
    }
  }

  pace_ = pace;
  waited_for_frame_ = false;
  if (frame_ready_ && present_mode_ == PresentMode::Fifo) {
    const auto start = std::chrono::steady_clock::now();
    // 有界等待，遮挡、休眠和显示器切换不能无限挂起事件循环。
    if (win32::WaitForSingleObject(frame_ready_, pace ? 100 : 0) == win32::kWaitTimeout) {
      acquire_timed_out_ = true;
      return nullptr;
    }
    waited_for_frame_ = std::chrono::steady_clock::now() - start >= kPresentWaitThreshold;
  }

  // 检查上一轮同一槽位的时间戳结果
  if (const auto ms = poll_timing_slot(timing_index_); ms.has_value()) {
    gpu_frame_ms_ = *ms;
  }

  frame_active_ = true;
  canvas_.begin(static_cast<float>(width_), static_cast<float>(height_));
  return &canvas_;
}

bool Dx11Swapchain::end_frame(const bool enable_gpu_timing) {
  if (!frame_active_) {
    return true;
  }
  frame_active_ = false;

  auto *const ctx = core_.context();
  auto &ts_slot = timing_slots_[timing_index_];
  const bool record_ts = enable_gpu_timing && !ts_slot.pending;
  if (record_ts) {
    ctx->Begin(ts_slot.disjoint.get());
    ctx->End(ts_slot.begin.get());
  }

  core_.record_draw_list(rtv_.get(), width_, height_, canvas_.draw_list());

  if (record_ts) {
    ctx->End(ts_slot.end.get());
    ctx->End(ts_slot.disjoint.get());
    ts_slot.pending = true;
    timing_index_ = (timing_index_ + 1u) % kTimingSlots;
  }

  counters_ = core_.counters();
  const auto present_started = std::chrono::steady_clock::now();
  // 跟随窗口也交给 DWM 合成，不打开撕裂标志。
  win32::UINT sync_interval = pace_ ? 1u : 0u;
  win32::UINT present_flags = 0u;
  if (present_mode_ == PresentMode::Immediate) {
    sync_interval = 0u;
    if (allow_tearing_) {
      present_flags = win32::kDxgiPresentAllowTearing;
    }
  } else if (present_mode_ == PresentMode::Mailbox) {
    sync_interval = 0u;
  }

  // 垂直同步模式下 Present 阻塞到帧被显示。窗口被其他窗口完全遮住时它瞬间返回，而 DXGI 的遮挡检测
  // 对翻转模型的窗口不可靠，不能据此判断，动画因此会全速空转；按耗时识别出这种状态后，
  // 用 DwmFlush 等到下一次合成，让帧率不超过显示器的刷新率
  const win32::HRESULT hr = swapchain_->Present(sync_interval, present_flags);
  if (sync_interval != 0u) {
    const auto waited = std::chrono::steady_clock::now() - present_started;
    unwaited_presents_ =
      !waited_for_frame_ && waited < kPresentWaitThreshold ? unwaited_presents_ + 1u : 0u;
    if (unwaited_presents_ >= kUnwaitedPresentRun) {
      win32::DwmFlush();
    }
  }

  const auto present_elapsed = std::chrono::steady_clock::now() - present_started;
  counters_.present_us = static_cast<std::uint32_t>(
    std::chrono::duration_cast<std::chrono::microseconds>(present_elapsed).count()
  );
  if (hr == win32::kDxgiErrorDeviceRemoved || hr == win32::kDxgiErrorDeviceReset) {
    yuri::error("DX11 呈现失败，设备丢失 (0x{:08X})", static_cast<std::uint32_t>(hr));
    return true;
  }
  return false;
}

float Dx11Swapchain::take_gpu_frame_ms() noexcept {
  return std::exchange(gpu_frame_ms_, -1.0f);
}

} // namespace yuri::graphics::rhi::dx11
