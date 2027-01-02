//
// Vulkan 窗口交换链实现（支持 PresentMode 选择、透明合成与单提交内联 GPU 时间戳）
//

export module yuri.graphics.rhi.vulkan:swapchain;

import :device;
import yuri.graphics.rhi.core;
import yuri.graphics.canvas;
import yuri.vulkan;
import yuri.configuration;
import yuri.log;
import std;
import yuri.profiling;

export namespace yuri::graphics::rhi::vulkan {

/** 基于 Vulkan SwapchainKHR 的窗口呈现实现。 */
class VulkanSwapchain final : public Swapchain {
public:
  /**
   * 为指定原生窗口创建 Surface 与交换链。
   * @param core 共享 Vulkan 设备核心
   * @param desc 交换链配置描述
   */
  VulkanSwapchain(VulkanDeviceCore &core, const SwapchainDesc &desc);

  /** 等待设备空闲并销毁交换链与 Surface。 */
  ~VulkanSwapchain() override;

  VulkanSwapchain(const VulkanSwapchain &) = delete;
  VulkanSwapchain &operator=(const VulkanSwapchain &) = delete;

  [[nodiscard]] Canvas *begin_frame(bool pace = true) override;
  [[nodiscard]] bool end_frame(bool enable_gpu_timing = false) override;
  void recreate(std::uint32_t width, std::uint32_t height) override;
  void set_present_mode(PresentMode mode) override;

  [[nodiscard]] std::uint32_t width() const noexcept override {
    return extent_.width;
  }

  [[nodiscard]] std::uint32_t height() const noexcept override {
    return extent_.height;
  }

  [[nodiscard]] float take_gpu_frame_ms() noexcept override;

  /** 上一次取帧是否因合成器迟迟不取走已呈现的帧而超时。 */
  [[nodiscard]] bool acquire_timed_out() const noexcept override {
    return acquire_timed_out_;
  }

private:
  /** 等待可用帧缓冲的上限（纳秒）。FIFO
   * 队列靠这里的等待限速，上限只用来防止合成器停止取帧时卡住界面线程。 */
  static constexpr std::uint64_t kAcquireTimeout = 100'000'000;

  /** 飞行中帧槽位独占资源。 */
  struct FrameSlot {
    vk::CommandPool cmd_pool {};      // 槽位独占命令池
    vk::CommandBuffer cmd {};         // 槽位主命令缓冲
    vk::Semaphore image_available {}; // 图像获取完成信号量
    vk::Fence fence {};               // 帧执行完成栅栏
    FrameUploadRing upload {};        // 实例与网格持久化上传缓冲
    bool query_pending = false;       // 是否存在待读取的 GPU 时间戳
  };

  /** 创建交换链、帧缓冲、同步对象与时间戳查询池。 */
  void create_resources();

  /** 销毁交换链相关资源（保留 Surface）。 */
  void destroy_resources() noexcept;

  /** 读取并清除指定槽位上一轮完成的 GPU 耗时（毫秒）。 */
  [[nodiscard]] std::optional<float> take_slot_gpu_ms(std::uint32_t slot);

  /** 根据请求与硬件支持列表选择合适的 PresentModeKHR。 */
  [[nodiscard]] vk::PresentModeKHR select_present_mode() const;

  VulkanDeviceCore &core_;                         // 共享 Vulkan 设备核心
  std::uint32_t buffer_width_ = 0;                 // 帧缓冲宽度（像素），0 表示取表面当前尺寸
  std::uint32_t buffer_height_ = 0;                // 帧缓冲高度（像素）
  bool transparent_ = false;                       // 是否请求透明合成
  PresentMode present_mode_ = PresentMode::Fifo;   // 期望呈现模式
  vk::SurfaceKHR surface_ {};                      // Vulkan 窗口 Surface
  vk::SwapchainKHR swapchain_ {};                  // Vulkan 交换链句柄
  vk::Format format_ = vk::Format::eB8G8R8A8Unorm; // 当前交换链像素格式
  vk::Extent2D extent_ {};                         // 当前交换链分辨率
  const PipelineSet *pipelines_ = nullptr;         // 匹配格式的 RenderPass 与管线集合
  std::vector<vk::Image> images_;                  // 交换链图像列表
  std::vector<vk::ImageView> views_;               // 交换链图像视图列表
  std::vector<vk::Framebuffer> framebuffers_;      // 交换链帧缓冲列表
  std::vector<vk::Semaphore> render_finished_;     // 按 image_index 索引的渲染完成信号量
  std::vector<FrameSlot> slots_;                   // 飞行中帧槽位数组
  vk::QueryPool query_pool_ {};                    // 内联 GPU 时间戳查询池
  std::uint32_t timestamp_valid_bits_ = 0;         // 队列族时间戳有效位数
  float timestamp_period_ns_ = 1.0f;               // 时间戳周期（纳秒）
  std::uint32_t current_slot_ = 0;                 // 当前活跃槽位索引
  std::uint32_t acquired_image_index_ = 0;         // 当前获取的交换链图像索引
  bool frame_active_ = false;                      // begin_frame 是否已成功获取帧
  bool suboptimal_ = false;                        // acquire 阶段是否返回 Suboptimal
  bool acquire_timed_out_ = false;                 // 上一次 acquire 是否超时且尚未成功取到帧
  float gpu_frame_ms_ = -1.0f;                     // 最近读取到的 GPU 耗时（毫秒）
  Canvas canvas_;                                  // 本交换链复用的 2D 画布
};

} // namespace yuri::graphics::rhi::vulkan

namespace yuri::graphics::rhi::vulkan {

/**
 * 按原生窗口句柄的类型创建 Vulkan 渲染表面。
 * 句柄是平台层给出的不透明指针，Vulkan 层不需要知道窗口是怎样创建的。
 * @param instance Vulkan 实例
 * @param handle 平台层的原生窗口句柄
 * @return 渲染表面
 * @throws std::runtime_error 句柄类型未知或缺少必需字段
 */
vk::SurfaceKHR create_surface(const vk::Instance &instance, const NativeWindowHandle &handle) {
  switch (handle.kind) {
    case NativeWindowHandle::Kind::Wayland: {
#if defined(__linux__) && !defined(__ANDROID__)
      if (handle.display == nullptr || handle.surface == nullptr) {
        throw std::runtime_error("创建 Vulkan Surface 失败: Wayland 句柄不完整");
      }
      const vk::WaylandSurfaceCreateInfoKHR info {
        {},
        static_cast<vk::wl_display *>(handle.display),
        static_cast<vk::wl_surface *>(handle.surface),
      };
      return vk::check_vk_result(
        instance.createWaylandSurfaceKHR(info), "创建 Wayland Vulkan Surface"
      );
#else
      break;
#endif
    }
    case NativeWindowHandle::Kind::Android: {
#ifdef __ANDROID__
      if (handle.window == nullptr) {
        throw std::runtime_error("创建 Vulkan Surface 失败: Android 句柄不完整");
      }
      const vk::AndroidSurfaceCreateInfoKHR info {
        {}, static_cast<vk::ANativeWindow *>(handle.window)
      };
      return vk::check_vk_result(
        instance.createAndroidSurfaceKHR(info), "创建 Android Vulkan Surface"
      );
#else
      break;
#endif
    }
    case NativeWindowHandle::Kind::Win32: {
#ifdef _WIN32
      if (handle.instance == nullptr || handle.window == nullptr) {
        throw std::runtime_error("创建 Vulkan Surface 失败: Win32 句柄不完整");
      }
      const vk::Win32SurfaceCreateInfoKHR info {
        {}, static_cast<vk::HINSTANCE>(handle.instance), static_cast<vk::HWND>(handle.window)
      };
      return vk::check_vk_result(instance.createWin32SurfaceKHR(info), "创建 Win32 Vulkan Surface");
#else
      break;
#endif
    }
    case NativeWindowHandle::Kind::None: break;
  }
  throw std::runtime_error("创建 Vulkan Surface 失败: 原生窗口句柄未设置");
}

VulkanSwapchain::VulkanSwapchain(VulkanDeviceCore &core, const SwapchainDesc &desc) :
  core_(core), buffer_width_(desc.width), buffer_height_(desc.height),
  transparent_(desc.transparent), present_mode_(desc.present_mode) {
  auto &ctx = core_.context();
  timestamp_valid_bits_ = std::min(ctx.timestamp_valid_bits, 64u);
  timestamp_period_ns_ = ctx.timestamp_period_ns;

  surface_ = create_surface(ctx.instance, desc.window);
  create_resources();
}

VulkanSwapchain::~VulkanSwapchain() {
  destroy_resources();
  if (surface_) {
    core_.context().instance.destroySurfaceKHR(surface_);
    surface_ = nullptr;
  }
}

vk::PresentModeKHR VulkanSwapchain::select_present_mode() const {
  auto &ctx = core_.context();
  const auto modes = vk::check_vk_result(
    ctx.physical_device.getSurfacePresentModesKHR(surface_), "查询 Surface 呈现模式"
  );
  const auto supports = [&](const vk::PresentModeKHR mode) {
    return std::ranges::contains(modes, mode);
  };

  if (present_mode_ == PresentMode::Immediate) {
    if (supports(vk::PresentModeKHR::eImmediate)) {
      return vk::PresentModeKHR::eImmediate;
    }
    if (supports(vk::PresentModeKHR::eMailbox)) {
      return vk::PresentModeKHR::eMailbox;
    }
  } else if (present_mode_ == PresentMode::Mailbox) {
    if (supports(vk::PresentModeKHR::eMailbox)) {
      return vk::PresentModeKHR::eMailbox;
    }
  }
  return vk::PresentModeKHR::eFifo;
}

void VulkanSwapchain::create_resources() {
  auto &ctx = core_.context();
  auto &dev = ctx.logic_device;

  const auto caps = ctx.get_surface_capabilities(surface_);
  auto pre_transform = caps.currentTransform;
#ifdef __ANDROID__
  // Android 横屏窗口由合成器处理屏幕旋转。
  if (caps.supportedTransforms & vk::SurfaceTransformFlagBitsKHR::eIdentity) {
    pre_transform = vk::SurfaceTransformFlagBitsKHR::eIdentity;
  }
#endif
  constexpr auto kUint32Max = std::numeric_limits<std::uint32_t>::max();
  if (caps.currentExtent.width != kUint32Max && caps.currentExtent.height != kUint32Max) {
    extent_ = caps.currentExtent;
  } else {
    // Wayland 等合成器把尺寸交给客户端决定，取平台层给出的帧缓冲尺寸
    extent_ = vk::Extent2D { buffer_width_, buffer_height_ };
  }

  if (extent_.width == 0 || extent_.height == 0) {
    return;
  }

  const auto formats =
    vk::check_vk_result(ctx.physical_device.getSurfaceFormatsKHR(surface_), "获取 Surface Formats");
  const auto chosen = vk::choose_surface_format(formats);
  format_ = chosen.format;

  std::uint32_t img_count = caps.minImageCount + 1;
  if (caps.maxImageCount > 0) {
    img_count = std::min(img_count, caps.maxImageCount);
  }

  const auto requested_alpha = transparent_ ? vk::CompositeAlphaFlagBitsKHR::ePreMultiplied :
                                              vk::CompositeAlphaFlagBitsKHR::eOpaque;
  const auto composite_alpha =
    (caps.supportedCompositeAlpha & requested_alpha) ?
      requested_alpha :
      vk::CompositeAlphaFlagBitsKHR::eOpaque;

  const auto vk_present = select_present_mode();
  const vk::detail::swapchain_create_info create_info {
    surface_, img_count,     format_,         chosen.colorSpace,
    extent_,  pre_transform, composite_alpha, vk_present,
  };
  swapchain_ = vk::check_vk_result(dev.createSwapchainKHR(create_info), "创建 Swapchain");

  pipelines_ = &core_.get_or_create_pipelines(format_, vk::ImageLayout::ePresentSrcKHR);
  images_ = ctx.get_images(swapchain_);
  const auto actual_count = static_cast<std::uint32_t>(images_.size());

  if constexpr (is_debug_mode) {
    yuri::info("Surface capabilities:");
    yuri::info("  minImageCount: {}", caps.minImageCount);
    yuri::info("  maxImageCount: {}", caps.maxImageCount);
    yuri::info("  currentExtent: {} x {}", caps.currentExtent.width, caps.currentExtent.height);
    yuri::info("  selectedExtent: {} x {}", extent_.width, extent_.height);
    yuri::info(
      "Swapchain format: format={}, colorSpace={}",
      vk::to_string(format_),
      vk::to_string(chosen.colorSpace)
    );
    yuri::info(
      "  compositeAlpha: {}, presentMode: {}",
      vk::to_string(composite_alpha),
      vk::to_string(vk_present)
    );
    yuri::info("  requestedImages: {}, actualImages: {}", img_count, actual_count);
  }

  views_.resize(actual_count);
  framebuffers_.resize(actual_count);
  render_finished_.resize(actual_count);
  slots_.resize(actual_count);

  for (std::uint32_t i = 0; i < actual_count; ++i) {
    const vk::ImageViewCreateInfo view_info {
      {},
      images_[i],
      vk::ImageViewType::e2D,
      format_,
      vk::ComponentMapping {},
      vk::defaults::default_color_2d_range,
    };
    views_[i] = vk::check_vk_result(dev.createImageView(view_info), "创建交换链图像视图");

    const vk::FramebufferCreateInfo fb_info {
      {}, pipelines_->render_pass, 1, &views_[i], extent_.width, extent_.height, 1
    };
    framebuffers_[i] = vk::check_vk_result(dev.createFramebuffer(fb_info), "创建交换链帧缓冲");

    render_finished_[i] = ctx.create_semaphore();

    auto &slot = slots_[i];
    slot.cmd_pool = vk::check_vk_result(
      dev.createCommandPool({ vk::CommandPoolCreateFlagBits::eTransient, ctx.queue_family_index }),
      "创建帧命令池"
    );
    const auto cmds = vk::check_vk_result(
      dev.allocateCommandBuffers({ slot.cmd_pool, vk::CommandBufferLevel::ePrimary, 1 }),
      "分配帧命令缓冲"
    );
    slot.cmd = cmds[0];
    slot.image_available = ctx.create_semaphore();
    slot.fence = ctx.create_fence();
    slot.query_pending = false;
  }

  if (timestamp_valid_bits_ > 0) {
    query_pool_ = vk::check_vk_result(
      dev.createQueryPool({ {}, vk::QueryType::eTimestamp, actual_count * 2 }),
      "创建交换链时间戳查询池"
    );
  }

  current_slot_ = 0;
  frame_active_ = false;
  gpu_frame_ms_ = -1.0f;
}

void VulkanSwapchain::destroy_resources() noexcept {
  auto &dev = core_.context().logic_device;
  if (!dev) {
    return;
  }
  void(dev.waitIdle());

  if (query_pool_) {
    dev.destroyQueryPool(query_pool_);
    query_pool_ = nullptr;
  }

  for (auto &slot : slots_) {
    core_.destroy_upload_ring(slot.upload);
    if (slot.fence) {
      dev.destroyFence(slot.fence);
    }
    if (slot.image_available) {
      dev.destroySemaphore(slot.image_available);
    }
    if (slot.cmd_pool) {
      dev.destroyCommandPool(slot.cmd_pool);
    }
  }
  slots_.clear();

  for (const auto sem : render_finished_) {
    if (sem) {
      dev.destroySemaphore(sem);
    }
  }
  render_finished_.clear();

  for (const auto fb : framebuffers_) {
    if (fb) {
      dev.destroyFramebuffer(fb);
    }
  }
  framebuffers_.clear();

  for (const auto view : views_) {
    if (view) {
      dev.destroyImageView(view);
    }
  }
  views_.clear();
  images_.clear();

  if (swapchain_) {
    dev.destroySwapchainKHR(swapchain_);
    swapchain_ = nullptr;
  }

  frame_active_ = false;
  gpu_frame_ms_ = -1.0f;
}

void VulkanSwapchain::recreate(const std::uint32_t width, const std::uint32_t height) {
  // 非零的尺寸才会替换，方便只更新一个方向
  if (width > 0) {
    buffer_width_ = width;
  }
  if (height > 0) {
    buffer_height_ = height;
  }
  destroy_resources();
  create_resources();
}

void VulkanSwapchain::set_present_mode(const PresentMode mode) {
  present_mode_ = mode;
}

std::optional<float> VulkanSwapchain::take_slot_gpu_ms(const std::uint32_t slot_index) {
  if (!query_pool_ || !slots_[slot_index].query_pending) {
    return std::nullopt;
  }
  slots_[slot_index].query_pending = false;

  std::array<std::uint64_t, 2> ts {};
  const auto res = core_.context().logic_device.getQueryPoolResults(
    query_pool_,
    slot_index * 2,
    2,
    sizeof(ts),
    ts.data(),
    sizeof(std::uint64_t),
    vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWait
  );
  if (res != vk::Result::eSuccess) {
    return std::nullopt;
  }
  const auto mask = timestamp_valid_bits_ >= 64 ?
                      ~std::uint64_t { 0 } :
                      (std::uint64_t { 1 } << timestamp_valid_bits_) - 1;
  const auto begin_ticks = ts[0] & mask;
  const auto end_ticks = ts[1] & mask;
  if (end_ticks <= begin_ticks) {
    return std::nullopt;
  }
  return static_cast<float>(end_ticks - begin_ticks) * timestamp_period_ns_ / 1'000'000.0f;
}

Canvas *VulkanSwapchain::begin_frame(const bool pace) {
  acquire_timed_out_ = false;
  if (!swapchain_ || slots_.empty()) {
    create_resources();
    if (!swapchain_ || slots_.empty()) {
      return nullptr;
    }
  }

  auto &dev = core_.context().logic_device;
  const std::uint32_t next_slot = (current_slot_ + 1) % static_cast<std::uint32_t>(slots_.size());
  auto &slot = slots_[next_slot];

  // 不同窗口的 FIFO 图像可能错开接近一次刷新。为跟随窗口预留短等待，遮挡时及时让出 UI 线程。
  constexpr std::uint64_t kFollowerTimeout = 8'000'000; // 纳秒
  const auto timeout = pace ? kAcquireTimeout : kFollowerTimeout;
  const auto fence_result = dev.waitForFences(slot.fence, true, timeout);
  if (fence_result == vk::Result::eTimeout) {
    acquire_timed_out_ = true;
    return nullptr;
  }
  vk::check_vk_result(fence_result, "等待交换链帧 Fence");

  std::uint32_t image_index = 0;
  const auto result =
    dev.acquireNextImageKHR(swapchain_, timeout, slot.image_available, nullptr, &image_index);

  if (result == vk::Result::eTimeout || result == vk::Result::eNotReady) {
    // 合成器还没有取走已呈现的帧：交换链本身有效，交给调用方稍后重试
    acquire_timed_out_ = true;
    return nullptr;
  }

  if (result == vk::Result::eErrorOutOfDateKHR) {
    return nullptr;
  }
  if (result != vk::Result::eSuccess && result != vk::Result::eSuboptimalKHR) {
    vk::check_vk_result(result, "获取交换链图像");
  }
  gpu_frame_ms_ = take_slot_gpu_ms(next_slot).value_or(-1.f);

  vk::check_vk_result(dev.resetFences(slot.fence), "重置交换链帧 Fence");

  current_slot_ = next_slot;
  acquired_image_index_ = image_index;
  suboptimal_ = (result == vk::Result::eSuboptimalKHR);
  frame_active_ = true;

  canvas_.begin(static_cast<float>(extent_.width), static_cast<float>(extent_.height));
  return &canvas_;
}

bool VulkanSwapchain::end_frame(const bool enable_gpu_timing) {
  if (!frame_active_) {
    return true;
  }
  frame_active_ = false;

  auto &ctx = core_.context();
  auto &dev = ctx.logic_device;
  auto &slot = slots_[current_slot_];

  // 快速整池重置，消除逐条命令缓冲释放开销
  vk::check_vk_result(dev.resetCommandPool(slot.cmd_pool), "重置帧命令池");
  const vk::CommandBufferBeginInfo begin_info { vk::CommandBufferUsageFlagBits::eOneTimeSubmit };
  vk::check_vk_result(slot.cmd.begin(begin_info), "开始录制帧命令");

  const bool record_ts = enable_gpu_timing && query_pool_;
  if (record_ts) {
    slot.cmd.resetQueryPool(query_pool_, current_slot_ * 2, 2);
    slot.cmd.writeTimestamp(vk::PipelineStageFlagBits::eTopOfPipe, query_pool_, current_slot_ * 2);
  }

  core_.record_draw_list(
    slot.cmd,
    *pipelines_,
    framebuffers_[acquired_image_index_],
    extent_,
    canvas_.draw_list(),
    slot.upload
  );

  if (record_ts) {
    slot.cmd.writeTimestamp(
      vk::PipelineStageFlagBits::eBottomOfPipe, query_pool_, current_slot_ * 2 + 1
    );
    slot.query_pending = true;
  }

  vk::check_vk_result(slot.cmd.end(), "结束录制帧命令");

  // 单次 QueueSubmit 完成渲染、信号量同步与时间戳采集
  constexpr vk::PipelineStageFlags wait_stage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
  const vk::Semaphore render_done = render_finished_[acquired_image_index_];
  const vk::SubmitInfo submit_info { 1, &slot.image_available, &wait_stage, 1, &slot.cmd,
                                     1, &render_done };
  vk::check_vk_result(ctx.queue.submit(1, &submit_info, slot.fence), "提交交换链帧命令");

  const vk::PresentInfoKHR present_info { 1, &render_done, 1, &swapchain_, &acquired_image_index_ };
  counters_ = core_.counters();
  const auto started = profiling::now_microseconds();
  const auto present_res = ctx.queue.presentKHR(&present_info);
  counters_.present_us = static_cast<std::uint32_t>(profiling::now_microseconds() - started);
#ifdef __ANDROID__
  // 合成器自行旋转时可能每帧返回 Suboptimal，画面仍然有效。
  if (present_res == vk::Result::eSuboptimalKHR) {
    return false;
  }
  suboptimal_ = false;
#endif
  if (present_res == vk::Result::eErrorOutOfDateKHR || present_res == vk::Result::eSuboptimalKHR) {
    return true;
  }
  vk::check_vk_result<false>(present_res, "交换链呈现");
  return suboptimal_;
}

float VulkanSwapchain::take_gpu_frame_ms() noexcept {
  return std::exchange(gpu_frame_ms_, -1.0f);
}

} // namespace yuri::graphics::rhi::vulkan
