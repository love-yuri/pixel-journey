//
// Direct3D 11 离屏 GPU 渲染目标实现（支持多帧飞行无锁基准测试与 CPU 像素读回）
//

export module yuri.graphics.rhi.dx11:offscreen;

import :device;
import win32;
import yuri.graphics.rhi.core;
import yuri.graphics.types;
import yuri.graphics.canvas;
import std;

export namespace yuri::graphics::rhi::dx11 {

/** 基于 Direct3D 11 离屏 BGRA8 纹理的渲染目标，支持三缓冲基准测试与同步像素读回。 */
class Dx11OffscreenTarget final : public OffscreenTarget {
public:
  /**
   * 创建离屏 GPU 渲染目标。
   * @param core 共享 D3D11 设备核心
   * @param width 宽度（像素）
   * @param height 高度（像素）
   * @param frames_in_flight 飞行帧槽位数
   */
  Dx11OffscreenTarget(
    Dx11DeviceCore &core,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t frames_in_flight
  );

  /** 等待全部飞行帧完成并释放离屏纹理与查询资源。 */
  ~Dx11OffscreenTarget() override;

  Dx11OffscreenTarget(const Dx11OffscreenTarget &) = delete;
  Dx11OffscreenTarget &operator=(const Dx11OffscreenTarget &) = delete;

  [[nodiscard]] Canvas *begin_frame() override;
  void submit(bool enable_gpu_timing = false) override;
  void wait_idle() override;
  [[nodiscard]] bool readback_bgra(void *dst, std::size_t row_bytes) override;
  [[nodiscard]] bool readback_rgba(void *dst, std::size_t row_bytes) override;

  [[nodiscard]] std::uint32_t width() const noexcept override {
    return width_;
  }

  [[nodiscard]] std::uint32_t height() const noexcept override {
    return height_;
  }

  [[nodiscard]] float take_gpu_frame_ms() noexcept override;

private:
  [[nodiscard]] ImagePtr detach_texture() override;

  /** 单个离屏帧槽位持有的纹理、RTV、完成事件查询与 GPU 时间戳查询。 */
  struct OffscreenSlot {
    win32::ComPtr<win32::ID3D11Texture2D> texture;    // 离屏 BGRA8 渲染目标纹理
    win32::ComPtr<win32::ID3D11RenderTargetView> rtv; // 离屏渲染目标视图
    win32::ComPtr<win32::ID3D11Query> fence_query;    // 帧执行完成事件查询（不支持围栏时使用）
    GpuFence fence;                                   // 帧执行完成围栏，支持时阻塞等待而不轮询
    win32::ComPtr<win32::ID3D11Query> disjoint_query; // 时间戳频率与连续性查询
    win32::ComPtr<win32::ID3D11Query> ts_begin;       // 帧起始时间戳
    win32::ComPtr<win32::ID3D11Query> ts_end;         // 帧结束时间戳
    bool submitted = false;                           // 该槽位是否有在途 GPU 工作
    bool query_pending = false;                       // 该槽位是否有待读取 GPU 时间戳
  };

  /** 阻塞到指定槽位最近一次提交的 GPU 工作完成。 */
  void wait_slot(OffscreenSlot &slot) const;

  /** 读取并清除指定槽位的时间戳结果（调用前须确保该槽位已完成）。 */
  [[nodiscard]] std::optional<float> take_slot_gpu_ms(OffscreenSlot &slot) const;

  /** 确保 CPU 可读的暂存读回纹理已创建。 */
  void ensure_readback_texture();

  Dx11DeviceCore &core_;                           // 共享 D3D11 设备核心
  std::uint32_t width_ = 1;                        // 离屏目标宽度（像素）
  std::uint32_t height_ = 1;                       // 离屏目标高度（像素）
  std::vector<OffscreenSlot> slots_;               // 多缓冲离屏槽位
  std::uint32_t next_slot_ = 0;                    // 下一个待分配槽位
  std::uint32_t active_slot_ = 0;                  // 当前 begin_frame 激活槽位
  std::uint32_t last_submitted_slot_ = 0;          // 最近一次 submit 的槽位
  bool has_submitted_ = false;                     // 是否至少提交过一帧
  bool frame_active_ = false;                      // 是否处于 begin_frame..submit 期间
  float gpu_frame_ms_ = -1.0f;                     // 最近采集到的 GPU 耗时（毫秒）
  win32::ComPtr<win32::ID3D11Texture2D> readback_; // 延迟创建的 CPU 读回暂存纹理
  Canvas canvas_;                                  // 复用的 2D 画布
};

} // namespace yuri::graphics::rhi::dx11

namespace yuri::graphics::rhi::dx11 {

Dx11OffscreenTarget::Dx11OffscreenTarget(
  Dx11DeviceCore &core,
  const std::uint32_t width,
  const std::uint32_t height,
  const std::uint32_t frames_in_flight
) : core_(core), width_(std::max(1u, width)), height_(std::max(1u, height)) {
  auto *const dev = core_.device();
  const auto slot_count = std::max(1u, frames_in_flight);
  slots_.resize(slot_count);

  win32::D3D11_TEXTURE2D_DESC tex_desc {};
  tex_desc.Width = width_;
  tex_desc.Height = height_;
  tex_desc.MipLevels = 1;
  tex_desc.ArraySize = 1;
  tex_desc.Format = win32::DXGI_FORMAT_B8G8R8A8_UNORM;
  tex_desc.SampleDesc.Count = 1;
  tex_desc.Usage = win32::D3D11_USAGE_DEFAULT;
  tex_desc.BindFlags = win32::D3D11_BIND_RENDER_TARGET;
  // 单帧快照可直接转交给下一次绘制，多缓冲基准目标保持原来的绑定方式。
  if (slot_count == 1) {
    tex_desc.BindFlags |= win32::D3D11_BIND_SHADER_RESOURCE;
  }

  const win32::D3D11_QUERY_DESC event_desc { win32::D3D11_QUERY_EVENT, 0 };
  const win32::D3D11_QUERY_DESC disjoint_desc { win32::D3D11_QUERY_TIMESTAMP_DISJOINT, 0 };
  const win32::D3D11_QUERY_DESC ts_desc { win32::D3D11_QUERY_TIMESTAMP, 0 };

  for (auto &slot : slots_) {
    check_hr(dev->CreateTexture2D(&tex_desc, nullptr, slot.texture.put()), "创建离屏颜色纹理");
    check_hr(
      dev->CreateRenderTargetView(slot.texture.get(), nullptr, slot.rtv.put()), "创建离屏 RTV"
    );
    check_hr(dev->CreateQuery(&event_desc, slot.fence_query.put()), "创建离屏完成事件查询");
    slot.fence = GpuFence(core_.device5());
    check_hr(dev->CreateQuery(&disjoint_desc, slot.disjoint_query.put()), "创建离屏 Disjoint 查询");
    check_hr(dev->CreateQuery(&ts_desc, slot.ts_begin.put()), "创建离屏起始时间戳查询");
    check_hr(dev->CreateQuery(&ts_desc, slot.ts_end.put()), "创建离屏结束时间戳查询");
  }
}

Dx11OffscreenTarget::~Dx11OffscreenTarget() {
  wait_idle();
  readback_.reset();
  slots_.clear();
}

void Dx11OffscreenTarget::wait_slot(OffscreenSlot &slot) const {
  if (!slot.submitted || core_.removed()) {
    return;
  }
  slot.submitted = false;
  auto *const ctx = core_.context();
  // 围栏的阻塞等待不占用处理器；系统不支持 D3D11.4 或登记事件失败时回退到轮询事件查询
  if (slot.fence.is_valid() && slot.fence.wait()) {
    return;
  }
  win32::BOOL done = win32::kFalse;
  // 首次查询允许冲刷命令队列，后续轮询不再重复冲刷
  win32::HRESULT hr = ctx->GetData(slot.fence_query.get(), &done, sizeof(done), 0);
  while (hr == win32::kSFalse && !core_.removed()) {
    std::this_thread::yield();
    hr = ctx->GetData(
      slot.fence_query.get(), &done, sizeof(done), win32::D3D11_ASYNC_GETDATA_DONOTFLUSH
    );
  }
}

std::optional<float> Dx11OffscreenTarget::take_slot_gpu_ms(OffscreenSlot &slot) const {
  if (!slot.query_pending || core_.removed()) {
    return std::nullopt;
  }
  slot.query_pending = false;

  auto *const ctx = core_.context();
  win32::D3D11_QUERY_DATA_TIMESTAMP_DISJOINT disjoint {};
  while (ctx->GetData(slot.disjoint_query.get(), &disjoint, sizeof(disjoint), 0)
         == win32::kSFalse) {
    std::this_thread::yield();
  }
  if (disjoint.Disjoint != win32::kFalse || disjoint.Frequency == 0) {
    return std::nullopt;
  }

  win32::UINT64 begin_ts = 0;
  win32::UINT64 end_ts = 0;
  while (ctx->GetData(slot.ts_begin.get(), &begin_ts, sizeof(begin_ts), 0) == win32::kSFalse) {
    std::this_thread::yield();
  }
  while (ctx->GetData(slot.ts_end.get(), &end_ts, sizeof(end_ts), 0) == win32::kSFalse) {
    std::this_thread::yield();
  }
  if (end_ts <= begin_ts) {
    return std::nullopt;
  }
  return static_cast<float>(
    static_cast<double>(end_ts - begin_ts) * 1000.0 / static_cast<double>(disjoint.Frequency)
  );
}

Canvas *Dx11OffscreenTarget::begin_frame() {
  active_slot_ = next_slot_;
  next_slot_ = (next_slot_ + 1u) % static_cast<std::uint32_t>(slots_.size());
  auto &slot = slots_[active_slot_];

  wait_slot(slot);
  gpu_frame_ms_ = take_slot_gpu_ms(slot).value_or(-1.0f);

  frame_active_ = true;
  canvas_.begin(static_cast<float>(width_), static_cast<float>(height_));
  return &canvas_;
}

void Dx11OffscreenTarget::submit(const bool enable_gpu_timing) {
  if (!frame_active_) {
    return;
  }
  frame_active_ = false;

  auto *const ctx = core_.context();
  auto &slot = slots_[active_slot_];

  if (enable_gpu_timing) {
    ctx->Begin(slot.disjoint_query.get());
    ctx->End(slot.ts_begin.get());
  }

  core_.record_draw_list(slot.rtv.get(), width_, height_, canvas_.draw_list());

  if (enable_gpu_timing) {
    ctx->End(slot.ts_end.get());
    ctx->End(slot.disjoint_query.get());
    slot.query_pending = true;
  }

  // 两种完成标记都登记：围栏用于阻塞等待，事件查询留给不支持 D3D11.4 的系统
  ctx->End(slot.fence_query.get());
  if (slot.fence.is_valid()) {
    slot.fence.signal(core_.context4());
  }
  ctx->Flush();

  slot.submitted = true;
  last_submitted_slot_ = active_slot_;
  has_submitted_ = true;
}

void Dx11OffscreenTarget::wait_idle() {
  for (auto &slot : slots_) {
    wait_slot(slot);
    if (const auto ms = take_slot_gpu_ms(slot); ms.has_value()) {
      gpu_frame_ms_ = *ms;
    }
  }
}

ImagePtr Dx11OffscreenTarget::detach_texture() {
  if (!has_submitted_ || frame_active_ || slots_.size() != 1 || core_.removed()) {
    return {};
  }
  auto &slot = slots_.front();
  auto image = core_.retain_snapshot(slot.texture, width_, height_);
  // 纹理由设备缓存保活，下一帧在同一命令流中采样，无需阻塞 UI 线程等待 GPU。
  if (image && !slot.query_pending) {
    slot.submitted = false;
  }
  return image;
}

void Dx11OffscreenTarget::ensure_readback_texture() {
  if (readback_) {
    return;
  }
  win32::D3D11_TEXTURE2D_DESC desc {};
  desc.Width = width_;
  desc.Height = height_;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = win32::DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = win32::D3D11_USAGE_STAGING;
  desc.CPUAccessFlags = win32::D3D11_CPU_ACCESS_READ;
  check_hr(
    core_.device()->CreateTexture2D(&desc, nullptr, readback_.put()), "创建离屏读回暂存纹理"
  );
}

bool Dx11OffscreenTarget::readback_bgra(void *const dst, const std::size_t row_bytes) {
  const std::size_t dst_stride = static_cast<std::size_t>(width_) * 4u;
  if (dst == nullptr || row_bytes < dst_stride || !has_submitted_) {
    return false;
  }
  ensure_readback_texture();
  auto *const ctx = core_.context();
  auto &slot = slots_[last_submitted_slot_];
  ctx->CopyResource(readback_.get(), slot.texture.get());

  win32::D3D11_MAPPED_SUBRESOURCE mapped {};
  if (win32::failed(ctx->Map(readback_.get(), 0, win32::D3D11_MAP_READ, 0, &mapped))) {
    return false;
  }
  const auto *const src = static_cast<const std::uint8_t *>(mapped.pData);
  auto *const out = static_cast<std::uint8_t *>(dst);
  for (std::uint32_t y = 0; y < height_; ++y) {
    std::memcpy(
      out + static_cast<std::size_t>(y) * row_bytes,
      src + static_cast<std::size_t>(y) * mapped.RowPitch,
      dst_stride
    );
  }
  ctx->Unmap(readback_.get(), 0);
  return true;
}

bool Dx11OffscreenTarget::readback_rgba(void *const dst, const std::size_t row_bytes) {
  const std::size_t dst_stride = static_cast<std::size_t>(width_) * 4u;
  if (dst == nullptr || row_bytes < dst_stride || !has_submitted_) {
    return false;
  }
  ensure_readback_texture();
  auto *const ctx = core_.context();
  auto &slot = slots_[last_submitted_slot_];
  ctx->CopyResource(readback_.get(), slot.texture.get());

  win32::D3D11_MAPPED_SUBRESOURCE mapped {};
  if (win32::failed(ctx->Map(readback_.get(), 0, win32::D3D11_MAP_READ, 0, &mapped))) {
    return false;
  }
  const auto *const src = static_cast<const std::uint8_t *>(mapped.pData);
  auto *const out = static_cast<std::uint8_t *>(dst);
  for (std::uint32_t y = 0; y < height_; ++y) {
    const auto *const srow = src + static_cast<std::size_t>(y) * mapped.RowPitch;
    auto *const drow = out + static_cast<std::size_t>(y) * row_bytes;
    for (std::uint32_t x = 0; x < width_; ++x) {
      const std::size_t i = static_cast<std::size_t>(x) * 4u;
      drow[i + 0] = srow[i + 2]; // R <- B
      drow[i + 1] = srow[i + 1]; // G <- G
      drow[i + 2] = srow[i + 0]; // B <- R
      drow[i + 3] = srow[i + 3]; // A <- A
    }
  }
  ctx->Unmap(readback_.get(), 0);
  return true;
}

float Dx11OffscreenTarget::take_gpu_frame_ms() noexcept {
  return std::exchange(gpu_frame_ms_, -1.0f);
}

} // namespace yuri::graphics::rhi::dx11
