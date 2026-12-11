//
// Created by yuri on 2026/1/6.
//

export module yuri.glfw.context;

import std;
import yuri.vulkan;
import yuri.configuration;
import yuri.log;
import yuri.core;
import yuri.glfw.api;
import yuri.skia.api;

// 最大值
constexpr auto uint_32_max = std::numeric_limits<std::uint32_t>::max();

/**
 * 通过 Vulkan 时间戳查询统计窗口的 GPU 帧耗时。
 * 每个交换链槽位占用一对查询，读取结果后才会再次写入；
 * 时间戳命令缓冲在构造时按槽位预录制，每帧只提交不再重复录制。
 */
class GpuFrameTimer final {
public:
  /**
   * 创建计时器并分配时间戳查询资源。
   * @param frame_count 交换链图像数量，同时作为查询槽位数
   */
  explicit GpuFrameTimer(std::uint32_t frame_count);

  /** 释放查询池和命令缓冲。 */
  ~GpuFrameTimer();

  GpuFrameTimer(const GpuFrameTimer &) = delete;
  GpuFrameTimer &operator=(const GpuFrameTimer &) = delete;

  /** 是否成功创建了时间戳查询资源。 */
  [[nodiscard]] bool available() const noexcept {
    return available_;
  }

  /**
   * 提交预录制的起始时间戳命令，需在渲染命令之前调用。
   * @param slot 交换链槽位
   */
  void begin_frame(std::uint32_t slot) const;

  /**
   * 在渲染命令之后提交结束时间戳，并随给定栅栏一起完成。
   * @param slot 交换链槽位
   * @param fence 当前帧的完成栅栏
   */
  void end_frame(std::uint32_t slot, vk::Fence fence);

  /**
   * 读取并清除指定槽位上一帧的 GPU 耗时。
   * @param slot 交换链槽位
   * @return GPU 耗时（毫秒），无可用结果时为空
   */
  [[nodiscard]] std::optional<float> take_frame_ms(std::uint32_t slot);

private:
  /** 销毁已经创建的查询资源。 */
  void release() noexcept;

  vk::CommandPool command_pool_ {};               // 时间戳命令使用的命令池
  vk::QueryPool query_pool_ {};                   // 时间戳查询池
  std::vector<vk::CommandBuffer> begin_commands_; // 起始时间戳命令
  std::vector<vk::CommandBuffer> end_commands_;   // 结束时间戳命令
  std::vector<bool> pending_;                     // 每个槽位是否有未读取的结果
  std::uint32_t valid_bits_ = 64;                 // 时间戳有效位数
  float period_ns_ = 1.0f;                        // 每个时间戳计数的纳秒数
  bool available_ = false;                        // 查询资源是否可用
};

GpuFrameTimer::GpuFrameTimer(const std::uint32_t frame_count) {
  const auto valid_bits = vulkan_context->timestamp_valid_bits;
  if (valid_bits == 0) {
    return;
  }
  valid_bits_ = std::min(valid_bits, 64u);
  period_ns_ = vulkan_context->timestamp_period_ns;

  try {
    command_pool_ = vk::check_vk_result(
      vulkan_context->logic_device.createCommandPool(
        { vk::CommandPoolCreateFlagBits::eResetCommandBuffer, vulkan_context->queue_family_index }
      ),
      "创建 GPU 计时命令池"
    );
    query_pool_ = vk::check_vk_result(
      vulkan_context->logic_device.createQueryPool(
        { {}, vk::QueryType::eTimestamp, frame_count * 2 }
      ),
      "创建 GPU 时间戳查询池"
    );

    const auto commands = vk::check_vk_result(
      vulkan_context->logic_device.allocateCommandBuffers(
        { command_pool_, vk::CommandBufferLevel::ePrimary, frame_count * 2 }
      ),
      "分配 GPU 计时命令缓冲"
    );
    begin_commands_.assign(commands.begin(), commands.begin() + frame_count);
    end_commands_.assign(commands.begin() + frame_count, commands.end());
    pending_.assign(frame_count, false);

    // 查询范围与时间戳操作固定，命令缓冲只需录制一次，之后每帧直接提交
    for (std::uint32_t slot = 0; slot < frame_count; ++slot) {
      constexpr vk::CommandBufferBeginInfo begin_info {};
      const auto begin = begin_commands_[slot];
      vk::check_vk_result(begin.begin(begin_info), "录制 GPU 起始时间戳");
      begin.resetQueryPool(query_pool_, slot * 2, 2);
      // 时间戳命令会等待更早提交的命令完成，保证区间只覆盖本帧的 GPU 工作
      begin.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, query_pool_, slot * 2);
      vk::check_vk_result(begin.end(), "录制 GPU 起始时间戳");

      const auto end = end_commands_[slot];
      vk::check_vk_result(end.begin(begin_info), "录制 GPU 结束时间戳");
      end.writeTimestamp(vk::PipelineStageFlagBits::eBottomOfPipe, query_pool_, slot * 2 + 1);
      vk::check_vk_result(end.end(), "录制 GPU 结束时间戳");
    }
    available_ = true;
  } catch (const std::exception &error) {
    yuri::error("GPU 计时初始化失败: {}", error.what());
    release();
  }
}

GpuFrameTimer::~GpuFrameTimer() {
  release();
}

void GpuFrameTimer::release() noexcept {
  available_ = false;
  begin_commands_.clear();
  end_commands_.clear();
  pending_.clear();
  if (query_pool_) {
    vulkan_context->logic_device.destroyQueryPool(query_pool_);
    query_pool_ = nullptr;
  }
  if (command_pool_) {
    vulkan_context->logic_device.destroyCommandPool(command_pool_);
    command_pool_ = nullptr;
  }
}

void GpuFrameTimer::begin_frame(const std::uint32_t slot) const {
  if (!available_) {
    return;
  }

  const auto command = begin_commands_[slot];
  const vk::SubmitInfo submit { 0, nullptr, nullptr, 1, &command };
  vk::check_vk_result(vulkan_context->queue.submit(1, &submit, nullptr), "提交 GPU 起始时间戳");
}

void GpuFrameTimer::end_frame(const std::uint32_t slot, const vk::Fence fence) {
  if (!available_) {
    return;
  }

  const auto command = end_commands_[slot];
  const vk::SubmitInfo submit { 0, nullptr, nullptr, 1, &command };
  vk::check_vk_result(vulkan_context->queue.submit(1, &submit, fence), "提交 GPU 结束时间戳");
  pending_[slot] = true;
}

std::optional<float> GpuFrameTimer::take_frame_ms(const std::uint32_t slot) {
  if (!available_ || !pending_[slot]) {
    return std::nullopt;
  }
  pending_[slot] = false;

  std::array<std::uint64_t, 2> timestamps {};
  const auto result = vulkan_context->logic_device.getQueryPoolResults(
    query_pool_,
    slot * 2,
    2,
    sizeof(timestamps),
    timestamps.data(),
    sizeof(std::uint64_t),
    vk::QueryResultFlagBits::e64 | vk::QueryResultFlagBits::eWait
  );
  if (result != vk::Result::eSuccess) {
    return std::nullopt;
  }

  const auto mask =
    valid_bits_ >= 64 ? ~std::uint64_t { 0 } : (std::uint64_t { 1 } << valid_bits_) - 1;
  const auto begin_ticks = timestamps[0] & mask;
  const auto end_ticks = timestamps[1] & mask;
  if (end_ticks <= begin_ticks) {
    return std::nullopt;
  }
  return static_cast<float>(end_ticks - begin_ticks) * period_ns_ / 1'000'000.0f;
}

/**
 * 每帧渲染数据
 */
export class render_frame {
  vk::SwapchainKHR *swapchain = nullptr; // 不持有交换链，仅作api使用

public:
  std::uint32_t image_index {};       // image index
  vk::Image *image {};                // 当前帧image
  vk::Semaphore *render_finished {};  // 渲染完成的信号
  vk::Semaphore *image_available {};  // 图像获取完成的信号
  vk::Fence *frame_fence {};          // 帧槽位完成栅栏
  skia::SkSurface *sk_surface {};     // surface
  bool suboptimal = false;            // 图像获取时交换链是否与窗口状态不完全匹配
  GpuFrameTimer *gpu_timer = nullptr; // 当前帧的 GPU 计时器，空表示未启用
  std::uint32_t gpu_slot = 0;         // 当前帧的计时槽位

  explicit render_frame(vk::SwapchainKHR &swapchain);

  /**
   * 提交渲染指令
   */
  void submit() const;

  /**
   * 展示渲染内容，返回是否需要重建交换链。
   */
  bool present();
};

/**
 * GLFW窗口与Vulkan渲染上下文整合结构体
 * 管理窗口、Surface、交换链及帧渲染资源
 */
export class WindowContext {
  int current_frame_index = -1;              // 当前使用的frame index
  std::unique_ptr<GpuFrameTimer> gpu_timer_; // GPU 帧耗时计时器
  float gpu_frame_ms_ = -1.0f;               // 上一次读取到的 GPU 耗时
  vk::CompositeAlphaFlagBitsKHR composite_alpha_ = vk::CompositeAlphaFlagBitsKHR::eOpaque;
  // 交换链请求的合成 Alpha 模式
public:
  // 当前帧正在使用的frame
  std::unique_ptr<render_frame> current_frame {};
  glfw::GLFWwindow *window;                              // GLFW窗口句柄
  vk::SurfaceKHR surface;                                // Vulkan Surface对象
  vk::Format format;                                     // 交换链图像格式
  vk::ColorSpaceKHR color_space;                         // 颜色空间标准
  vk::SurfaceCapabilitiesKHR capabilities;               // Surface能力参数
  vk::SwapchainKHR swapchain;                            // 交换链对象
  std::uint32_t image_count {};                          // 图像数量: 默认min + 1
  std::vector<vk::Image> images;                         // 所有图像
  std::vector<vk::Semaphore> render_finished_semaphores; // render 同步量
  std::vector<vk::Semaphore> image_available_semaphores; // 图像可用同步量
  std::vector<vk::Fence> frame_fences;                   // 帧槽位完成栅栏
  std::vector<skia::sk_sp<skia::SkSurface>> sk_surfaces; // skia surface

  /**
   * 创建窗口的 Surface 和交换链。
   * @param window 窗口句柄
   * @param composite_alpha 交换链请求的合成 Alpha 模式，透明窗口使用预乘模式
   */
  explicit WindowContext(
    glfw::GLFWwindow *window,
    vk::CompositeAlphaFlagBitsKHR composite_alpha = vk::CompositeAlphaFlagBitsKHR::eOpaque
  );

  /**
   * 析构函数，释放资源
   */
  ~WindowContext();

  /**
   * 创建交换链
   */
  void create_swapchain();

  /**
   * 销毁交换链
   */
  void destroy_swapchain();

  /**
   * 获取下一个渲染帧数据
   * 仅保证该帧在当前周期内有效，
   * 请不要保存该指针
   * @return 当前帧，或在交换链过期时返回空指针。
   */
  render_frame *acquire_next_frame();

  /**
   * 取出本帧开始时读取到的 GPU 耗时。
   * @return GPU 耗时（毫秒），无可用计时数据时为负值
   */
  [[nodiscard]] float take_gpu_frame_ms() noexcept;
};

render_frame::render_frame(vk::SwapchainKHR &swapchain) : swapchain(&swapchain) {
}

void render_frame::submit() const {
  const bool gpu_timing =
    gpu_timer != nullptr && gpu_timer->available() && profiling::render_stats->monitoring();
  if (gpu_timing) {
    gpu_timer->begin_frame(gpu_slot);
  }

  const auto wait_semaphore = skia::GrBackendSemaphores::MakeVk(*image_available);
  vulkan_context->skia_direct_context->wait(1, &wait_semaphore, false);

  auto signal_semaphore = skia::GrBackendSemaphores::MakeVk(*render_finished);
  const skia::GrFlushInfo flush_info { 1, {}, &signal_semaphore };

  vulkan_context->skia_direct_context->flush(
    sk_surface, flush_info, &vulkan_context->present_state
  );
  vulkan_context->skia_direct_context->submit(skia::GrSyncCpu::kNo);
  if (gpu_timing) {
    // 结束时间戳与帧栅栏一起提交，下一轮读取结果时 GPU 工作已经完成
    gpu_timer->end_frame(gpu_slot, *frame_fence);
  } else {
    vk::check_vk_result(vulkan_context->queue.submit(0, nullptr, *frame_fence), "提交帧完成 Fence");
  }
}

bool render_frame::present() {
  const vk::PresentInfoKHR present_info { 1, render_finished, 1, swapchain, &image_index };
  const auto result = vulkan_context->queue.presentKHR(&present_info);
  if (result == vk::Result::eErrorOutOfDateKHR || result == vk::Result::eSuboptimalKHR) {
    return true;
  }
  vk::check_vk_result<false>(result, "呈现");
  return suboptimal;
}

WindowContext::WindowContext(
  glfw::GLFWwindow *window,
  const vk::CompositeAlphaFlagBitsKHR composite_alpha
) :
  composite_alpha_(composite_alpha), window(window), format(vk::defaults::default_surface_format),
  color_space(vk::defaults::default_surface_color_space) {
  // 创建surface
  vk::VkSurfaceKHR surface {};
  glfw::glfwCreateWindowSurface(vulkan_context->instance, window, nullptr, &surface);
  this->surface = surface;

  // 创建交换链
  create_swapchain();
}

WindowContext::~WindowContext() {
  destroy_swapchain();
  vulkan_context->instance.destroySurfaceKHR(surface);
}

void WindowContext::create_swapchain() {
  // 获取caps
  capabilities = vulkan_context->get_surface_capabilities(surface);

  // 获取窗口size
  vk::Extent2D extent;
  if (
    capabilities.currentExtent.width != uint_32_max
    && capabilities.currentExtent.height != uint_32_max
  ) {
    extent = capabilities.currentExtent;
  } else {
    extent = vk::get_buffer_size(window);
  }

  const auto surface_formats = vk::check_vk_result(
    vulkan_context->physical_device.getSurfaceFormatsKHR(surface), "获取 Surface Formats"
  );
  const auto selected_format = vk::choose_surface_format(surface_formats);
  format = selected_format.format;
  color_space = selected_format.colorSpace;

  const auto requested_image_count = capabilities.minImageCount + 1;
  auto selected_image_count = requested_image_count;
  if (capabilities.maxImageCount > 0) {
    selected_image_count = std::min(selected_image_count, capabilities.maxImageCount);
  }

  // 平台不支持请求的合成 Alpha 模式时退回不透明
  const auto composite_alpha =
    capabilities.supportedCompositeAlpha & composite_alpha_ ?
      composite_alpha_ :
      vk::CompositeAlphaFlagBitsKHR::eOpaque;

  if constexpr (is_debug_mode) {
    yuri::info("Surface capabilities:");
    yuri::info("  minImageCount: {}", capabilities.minImageCount);
    yuri::info("  maxImageCount: {}", capabilities.maxImageCount);
    yuri::info(
      "  currentExtent: {} x {}",
      capabilities.currentExtent.width,
      capabilities.currentExtent.height
    );
    yuri::info("  selectedExtent: {} x {}", extent.width, extent.height);
    yuri::info("Swapchain image count:");
    yuri::info("  requested: {}", requested_image_count);
    yuri::info("  selectedForCreate: {}", selected_image_count);
    yuri::info(
      "Swapchain format: format={}, colorSpace={}",
      vk::to_string(format),
      vk::to_string(color_space)
    );
    yuri::info(
      "  supportedCompositeAlpha: {}", vk::to_string(capabilities.supportedCompositeAlpha)
    );
    yuri::info("  compositeAlpha: {}", vk::to_string(composite_alpha));
  }

  // 创建
  image_count = selected_image_count;
  const vk::detail::swapchain_create_info info {
    surface,         image_count, format, color_space, extent, capabilities.currentTransform,
    composite_alpha,
  };

  swapchain =
    vk::check_vk_result(vulkan_context->logic_device.createSwapchainKHR(info), "创建swapchain");

  current_frame = std::make_unique<render_frame>(swapchain);
  images = vulkan_context->get_images(swapchain);
  if (images.empty()) {
    throw std::runtime_error("获取到的 swapchain image 数量为 0");
  }
  image_count = static_cast<std::uint32_t>(images.size());
  yuri::info("  actualImages: {}", image_count);

  // 创建渲染帧
  render_finished_semaphores.resize(image_count);
  image_available_semaphores.resize(image_count);
  frame_fences.resize(image_count);
  sk_surfaces.resize(image_count);

  for (std::uint32_t i = 0; i < image_count; ++i) {
    render_finished_semaphores[i] = vulkan_context->create_semaphore();
    image_available_semaphores[i] = vulkan_context->create_semaphore();
    frame_fences[i] = vulkan_context->create_fence();
    sk_surfaces[i] = skia::create_surface(
      &images[i],
      extent,
      format,
      vulkan_context->queue_family_index,
      vulkan_context->skia_direct_context.get()
    );
  }

  // GPU 计时资源按需创建，未开启性能监控时不占用查询池和命令缓冲
  gpu_frame_ms_ = -1.0f;
}

void WindowContext::destroy_swapchain() {
  if (!swapchain) return;

  vulkan_context->skia_direct_context->flushAndSubmit(skia::GrSyncCpu::kYes);
  void(vulkan_context->logic_device.waitIdle());

  gpu_timer_.reset();
  gpu_frame_ms_ = -1.0f;
  sk_surfaces.clear();
  images.clear();

  for (const auto &k : frame_fences) {
    vulkan_context->logic_device.destroyFence(k);
  }
  frame_fences.clear();

  for (const auto &k : image_available_semaphores) {
    vulkan_context->logic_device.destroySemaphore(k);
  }
  image_available_semaphores.clear();

  for (const auto &k : render_finished_semaphores) {
    vulkan_context->logic_device.destroySemaphore(k);
  }
  render_finished_semaphores.clear();

  vulkan_context->logic_device.destroySwapchainKHR(swapchain);
  swapchain = nullptr;
  current_frame.reset();
  current_frame_index = -1;
  image_count = 0;

  // 释放显存
  vulkan_context->logic_device.freeMemory();
}

render_frame *WindowContext::acquire_next_frame() {
  // 获取下一帧
  const auto next_frame_index = (current_frame_index + 1) % image_count;

  // 等待当前帧槽位释放
  const auto &frame_fence = frame_fences[next_frame_index];
  vk::check_vk_result(
    vulkan_context->logic_device.waitForFences(
      frame_fence, true, std::numeric_limits<std::uint64_t>::max()
    ),
    "等待帧完成 Fence"
  );

  // 槽位已空闲，可以读取上一轮写入的 GPU 耗时；没有监控者时跳过
  if (profiling::render_stats->monitoring()) {
    // 首次需要时才分配计时资源，交换链重建后同样在这里重新创建
    if (!gpu_timer_) {
      gpu_timer_ = std::make_unique<GpuFrameTimer>(image_count);
    }
    gpu_frame_ms_ = gpu_timer_->take_frame_ms(next_frame_index).value_or(-1.0f);
  } else {
    gpu_frame_ms_ = -1.0f;
  }

  // 拿到所需image_index
  std::uint32_t image_index = 0;
  const auto result = vulkan_context->logic_device.acquireNextImageKHR(
    swapchain,
    std::numeric_limits<std::uint64_t>::max(),
    image_available_semaphores[next_frame_index],
    nullptr,
    &image_index
  );

  if (result == vk::Result::eErrorOutOfDateKHR) {
    return nullptr;
  }

  // 只有能提交这一帧时才重置 Fence。
  vk::check_vk_result(vulkan_context->logic_device.resetFences(frame_fence), "重置帧完成 Fence");
  current_frame_index = next_frame_index;

  // 更新当前帧数据
  current_frame->image_index = image_index;
  current_frame->image = &images[image_index];
  current_frame->render_finished = &render_finished_semaphores[image_index];
  current_frame->image_available = &image_available_semaphores[current_frame_index];
  current_frame->frame_fence = &frame_fences[current_frame_index];
  current_frame->sk_surface = sk_surfaces[image_index].get();
  current_frame->suboptimal = result == vk::Result::eSuboptimalKHR;
  current_frame->gpu_timer = gpu_timer_.get();
  current_frame->gpu_slot = static_cast<std::uint32_t>(next_frame_index);

  return current_frame.get();
}

float WindowContext::take_gpu_frame_ms() noexcept {
  return std::exchange(gpu_frame_ms_, -1.0f);
}
