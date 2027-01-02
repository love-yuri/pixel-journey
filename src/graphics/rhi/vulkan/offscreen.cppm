//
// Vulkan 离屏 GPU 渲染目标实现（支持多帧飞行无锁基准测试与 CPU 像素读回）
//

export module yuri.graphics.rhi.vulkan:offscreen;

import :device;
import yuri.graphics.rhi.core;
import yuri.graphics.canvas;
import yuri.vulkan;
import std;

export namespace yuri::graphics::rhi::vulkan {

/** 基于 Vulkan 离屏 BGRA8 图像的渲染目标，支持三缓冲基准测试与同步像素读回。 */
class VulkanOffscreenTarget final : public OffscreenTarget {
public:
  /**
   * 创建离屏 GPU 渲染目标。
   * @param core 共享 Vulkan 设备核心
   * @param width 宽度（像素）
   * @param height 高度（像素）
   * @param frames_in_flight 飞行帧槽位数
   */
  VulkanOffscreenTarget(
    VulkanDeviceCore &core,
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t frames_in_flight
  );

  /** 等待所有飞行帧完成并释放离屏图像与同步资源。 */
  ~VulkanOffscreenTarget() override;

  VulkanOffscreenTarget(const VulkanOffscreenTarget &) = delete;
  VulkanOffscreenTarget &operator=(const VulkanOffscreenTarget &) = delete;

  [[nodiscard]] Canvas *begin_frame() override;
  void submit(bool enable_gpu_timing = false) override;
  void wait_idle() override;
  [[nodiscard]] bool readback_bgra(void *dst, std::size_t row_bytes) override;
  [[nodiscard]] bool readback_rgba(void *dst, std::size_t row_bytes) override;

  [[nodiscard]] std::uint32_t width() const noexcept override {
    return extent_.width;
  }

  [[nodiscard]] std::uint32_t height() const noexcept override {
    return extent_.height;
  }

  [[nodiscard]] float take_gpu_frame_ms() noexcept override;

private:
  /** 单个离屏帧槽位持有的 GPU 图像、命令池与同步对象。 */
  struct OffscreenSlot {
    vk::Image image {};          // 离屏颜色目标图像
    vk::DeviceMemory memory {};  // 图像设备显存
    vk::ImageView view {};       // 图像视图
    vk::Framebuffer fb {};       // 关联帧缓冲
    vk::CommandPool cmd_pool {}; // 槽位命令池
    vk::CommandBuffer cmd {};    // 槽位主命令缓冲
    vk::Fence fence {};          // 槽位完成栅栏
    FrameUploadRing upload {};   // 槽位持久化实例/顶点上传缓冲
    bool query_pending = false;  // 是否有待读取时间戳
  };

  /** 读取并清除指定槽位的时间戳结果。 */
  [[nodiscard]] std::optional<float> take_slot_gpu_ms(std::uint32_t slot);

  /** 将最近一次提交的离屏图像同步拷贝至主机可见读回缓冲。 */
  [[nodiscard]] bool copy_last_frame_to_readback();

  VulkanDeviceCore &core_;                 // 共享 Vulkan 设备核心
  vk::Extent2D extent_ {};                 // 离屏目标分辨率
  const PipelineSet *pipelines_ = nullptr; // BGRA8 -> TransferSrcOptimal 管线集合
  std::vector<OffscreenSlot> slots_;       // 多缓冲离屏槽位
  vk::QueryPool query_pool_ {};            // GPU 时间戳查询池
  std::uint32_t timestamp_valid_bits_ = 0; // 时间戳有效位数
  float timestamp_period_ns_ = 1.0f;       // 时间戳周期（纳秒）
  std::uint32_t next_slot_ = 0;            // 下一个待分配槽位
  std::uint32_t active_slot_ = 0;          // 当前 begin_frame 激活槽位
  std::uint32_t last_submitted_slot_ = 0;  // 最近一次 submit 的槽位
  bool has_submitted_ = false;             // 是否至少提交过一帧
  bool frame_active_ = false;              // 是否处于 begin_frame..submit 期间
  float gpu_frame_ms_ = -1.0f;             // 最近采集到的 GPU 耗时（毫秒）
  MappedBuffer readback_buffer_ {};        // 延迟创建的像素读回暂存缓冲
  vk::CommandPool readback_pool_ {};       // 像素读回专用命令池
  vk::CommandBuffer readback_cmd_ {};      // 像素读回命令缓冲
  vk::Fence readback_fence_ {};            // 像素读回同步栅栏
  Canvas canvas_;                          // 复用的 2D 画布
};

} // namespace yuri::graphics::rhi::vulkan

namespace yuri::graphics::rhi::vulkan {

VulkanOffscreenTarget::VulkanOffscreenTarget(
  VulkanDeviceCore &core,
  const std::uint32_t width,
  const std::uint32_t height,
  const std::uint32_t frames_in_flight
) : core_(core), extent_ { std::max(1u, width), std::max(1u, height) } {
  auto &ctx = core_.context();
  auto &dev = ctx.logic_device;

  timestamp_valid_bits_ = std::min(ctx.timestamp_valid_bits, 64u);
  timestamp_period_ns_ = ctx.timestamp_period_ns;

  const auto slot_count = std::max(1u, frames_in_flight);
  pipelines_ = &core_.get_or_create_pipelines(
    vk::Format::eB8G8R8A8Unorm, vk::ImageLayout::eTransferSrcOptimal
  );

  slots_.resize(slot_count);
  for (std::uint32_t i = 0; i < slot_count; ++i) {
    auto &slot = slots_[i];

    const vk::ImageCreateInfo img_info {
      {},
      vk::ImageType::e2D,
      vk::Format::eB8G8R8A8Unorm,
      vk::Extent3D { extent_.width, extent_.height, 1 },
      1,
      1,
      vk::SampleCountFlagBits::e1,
      vk::ImageTiling::eOptimal,
      vk::ImageUsageFlagBits::eColorAttachment | vk::ImageUsageFlagBits::eTransferSrc,
      vk::SharingMode::eExclusive,
      0,
      nullptr,
      vk::ImageLayout::eUndefined,
    };
    slot.image = vk::check_vk_result(dev.createImage(img_info), "创建离屏颜色图像");

    const auto reqs = dev.getImageMemoryRequirements(slot.image);
    const auto mem_type = vk::find_memory_type(
      ctx.physical_device, reqs.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal
    );
    slot.memory =
      vk::check_vk_result(dev.allocateMemory({ reqs.size, mem_type }), "分配离屏图像显存");
    vk::check_vk_result(dev.bindImageMemory(slot.image, slot.memory, 0), "绑定离屏图像显存");

    const vk::ImageViewCreateInfo view_info {
      {},
      slot.image,
      vk::ImageViewType::e2D,
      vk::Format::eB8G8R8A8Unorm,
      vk::ComponentMapping {},
      vk::defaults::default_color_2d_range,
    };
    slot.view = vk::check_vk_result(dev.createImageView(view_info), "创建离屏图像视图");

    const vk::FramebufferCreateInfo fb_info {
      {}, pipelines_->render_pass, 1, &slot.view, extent_.width, extent_.height, 1
    };
    slot.fb = vk::check_vk_result(dev.createFramebuffer(fb_info), "创建离屏帧缓冲");

    slot.cmd_pool = vk::check_vk_result(
      dev.createCommandPool({ vk::CommandPoolCreateFlagBits::eTransient, ctx.queue_family_index }),
      "创建离屏命令池"
    );
    const auto cmds = vk::check_vk_result(
      dev.allocateCommandBuffers({ slot.cmd_pool, vk::CommandBufferLevel::ePrimary, 1 }),
      "分配离屏命令缓冲"
    );
    slot.cmd = cmds[0];
    slot.fence = ctx.create_fence();
  }

  if (timestamp_valid_bits_ > 0) {
    query_pool_ = vk::check_vk_result(
      dev.createQueryPool({ {}, vk::QueryType::eTimestamp, slot_count * 2 }), "创建离屏时间戳查询池"
    );
  }
}

VulkanOffscreenTarget::~VulkanOffscreenTarget() {
  auto &dev = core_.context().logic_device;
  if (!dev) {
    return;
  }
  wait_idle();

  core_.destroy_mapped_buffer(readback_buffer_);
  if (readback_fence_) {
    dev.destroyFence(readback_fence_);
  }
  if (readback_pool_) {
    dev.destroyCommandPool(readback_pool_);
  }
  if (query_pool_) {
    dev.destroyQueryPool(query_pool_);
  }

  for (auto &slot : slots_) {
    core_.destroy_upload_ring(slot.upload);
    if (slot.fence) {
      dev.destroyFence(slot.fence);
    }
    if (slot.cmd_pool) {
      dev.destroyCommandPool(slot.cmd_pool);
    }
    if (slot.fb) {
      dev.destroyFramebuffer(slot.fb);
    }
    if (slot.view) {
      dev.destroyImageView(slot.view);
    }
    if (slot.image) {
      dev.destroyImage(slot.image);
    }
    if (slot.memory) {
      dev.freeMemory(slot.memory);
    }
  }
  slots_.clear();
}

std::optional<float> VulkanOffscreenTarget::take_slot_gpu_ms(const std::uint32_t slot_index) {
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

Canvas *VulkanOffscreenTarget::begin_frame() {
  auto &dev = core_.context().logic_device;
  active_slot_ = next_slot_;
  next_slot_ = (next_slot_ + 1) % static_cast<std::uint32_t>(slots_.size());
  auto &slot = slots_[active_slot_];

  vk::check_vk_result(
    dev.waitForFences(slot.fence, true, std::numeric_limits<std::uint64_t>::max()),
    "等待离屏帧 Fence"
  );
  gpu_frame_ms_ = take_slot_gpu_ms(active_slot_).value_or(-1.0f);
  vk::check_vk_result(dev.resetFences(slot.fence), "重置离屏帧 Fence");

  frame_active_ = true;
  canvas_.begin(static_cast<float>(extent_.width), static_cast<float>(extent_.height));
  return &canvas_;
}

void VulkanOffscreenTarget::submit(const bool enable_gpu_timing) {
  if (!frame_active_) {
    return;
  }
  frame_active_ = false;

  auto &ctx = core_.context();
  auto &dev = ctx.logic_device;
  auto &slot = slots_[active_slot_];

  vk::check_vk_result(dev.resetCommandPool(slot.cmd_pool), "重置离屏命令池");
  const vk::CommandBufferBeginInfo begin_info { vk::CommandBufferUsageFlagBits::eOneTimeSubmit };
  vk::check_vk_result(slot.cmd.begin(begin_info), "开始录制离屏命令");

  const bool record_ts = enable_gpu_timing && query_pool_;
  if (record_ts) {
    slot.cmd.resetQueryPool(query_pool_, active_slot_ * 2, 2);
    slot.cmd.writeTimestamp(vk::PipelineStageFlagBits::eTopOfPipe, query_pool_, active_slot_ * 2);
  }

  core_.record_draw_list(slot.cmd, *pipelines_, slot.fb, extent_, canvas_.draw_list(), slot.upload);

  if (record_ts) {
    slot.cmd.writeTimestamp(
      vk::PipelineStageFlagBits::eBottomOfPipe, query_pool_, active_slot_ * 2 + 1
    );
    slot.query_pending = true;
  }

  vk::check_vk_result(slot.cmd.end(), "结束录制离屏命令");

  const vk::SubmitInfo submit_info { 0, nullptr, nullptr, 1, &slot.cmd, 0, nullptr };
  vk::check_vk_result(ctx.queue.submit(1, &submit_info, slot.fence), "提交离屏渲染命令");
  last_submitted_slot_ = active_slot_;
  has_submitted_ = true;
}

void VulkanOffscreenTarget::wait_idle() {
  auto &dev = core_.context().logic_device;
  for (std::uint32_t i = 0; i < slots_.size(); ++i) {
    if (slots_[i].fence) {
      vk::check_vk_result(
        dev.waitForFences(slots_[i].fence, true, std::numeric_limits<std::uint64_t>::max()),
        "等待离屏尾帧 Fence"
      );
      if (const auto ms = take_slot_gpu_ms(i); ms.has_value()) {
        gpu_frame_ms_ = *ms;
      }
    }
  }
}

bool VulkanOffscreenTarget::copy_last_frame_to_readback() {
  if (!has_submitted_) {
    return false;
  }
  auto &ctx = core_.context();
  auto &dev = ctx.logic_device;
  auto &slot = slots_[last_submitted_slot_];

  vk::check_vk_result(
    dev.waitForFences(slot.fence, true, std::numeric_limits<std::uint64_t>::max()),
    "等待离屏帧完成以读回像素"
  );

  const std::size_t total_bytes = static_cast<std::size_t>(extent_.width) * extent_.height * 4u;
  core_.ensure_mapped_buffer(readback_buffer_, total_bytes, vk::BufferUsageFlagBits::eTransferDst);

  if (!readback_pool_) {
    readback_pool_ = vk::check_vk_result(
      dev.createCommandPool({ vk::CommandPoolCreateFlagBits::eTransient, ctx.queue_family_index }),
      "创建像素读回命令池"
    );
    const auto cmds = vk::check_vk_result(
      dev.allocateCommandBuffers({ readback_pool_, vk::CommandBufferLevel::ePrimary, 1 }),
      "分配像素读回命令缓冲"
    );
    readback_cmd_ = cmds[0];
    readback_fence_ = ctx.create_fence();
  }

  vk::check_vk_result(dev.resetFences(readback_fence_), "重置像素读回 Fence");
  vk::check_vk_result(dev.resetCommandPool(readback_pool_), "重置像素读回命令池");

  const vk::CommandBufferBeginInfo begin_info { vk::CommandBufferUsageFlagBits::eOneTimeSubmit };
  vk::check_vk_result(readback_cmd_.begin(begin_info), "开始录制像素读回");

  const vk::BufferImageCopy region {
    0,
    0,
    0,
    vk::ImageSubresourceLayers { vk::ImageAspectFlagBits::eColor, 0, 0, 1 },
    vk::Offset3D { 0, 0, 0 },
    vk::Extent3D { extent_.width, extent_.height, 1 },
  };
  readback_cmd_.copyImageToBuffer(
    slot.image, vk::ImageLayout::eTransferSrcOptimal, readback_buffer_.buffer, 1, &region
  );
  vk::check_vk_result(readback_cmd_.end(), "结束录制像素读回");

  const vk::SubmitInfo submit_info { 0, nullptr, nullptr, 1, &readback_cmd_, 0, nullptr };
  vk::check_vk_result(ctx.queue.submit(1, &submit_info, readback_fence_), "提交像素读回");
  vk::check_vk_result(
    dev.waitForFences(readback_fence_, true, std::numeric_limits<std::uint64_t>::max()),
    "等待像素读回完成"
  );
  return true;
}

bool VulkanOffscreenTarget::readback_bgra(void *const dst, const std::size_t row_bytes) {
  const std::size_t src_stride = static_cast<std::size_t>(extent_.width) * 4u;
  if (dst == nullptr || row_bytes < src_stride || !copy_last_frame_to_readback()) {
    return false;
  }
  const auto *const src = static_cast<const std::uint8_t *>(readback_buffer_.mapped);
  auto *const out = static_cast<std::uint8_t *>(dst);
  for (std::uint32_t y = 0; y < extent_.height; ++y) {
    std::memcpy(out + y * row_bytes, src + y * src_stride, src_stride);
  }
  return true;
}

bool VulkanOffscreenTarget::readback_rgba(void *const dst, const std::size_t row_bytes) {
  const std::size_t src_stride = static_cast<std::size_t>(extent_.width) * 4u;
  if (dst == nullptr || row_bytes < src_stride || !copy_last_frame_to_readback()) {
    return false;
  }
  const auto *const src = static_cast<const std::uint8_t *>(readback_buffer_.mapped);
  auto *const out = static_cast<std::uint8_t *>(dst);
  for (std::uint32_t y = 0; y < extent_.height; ++y) {
    const auto *const srow = src + y * src_stride;
    auto *const drow = out + y * row_bytes;
    for (std::uint32_t x = 0; x < extent_.width; ++x) {
      const std::size_t i = static_cast<std::size_t>(x) * 4u;
      drow[i + 0] = srow[i + 2]; // R <- B
      drow[i + 1] = srow[i + 1]; // G <- G
      drow[i + 2] = srow[i + 0]; // B <- R
      drow[i + 3] = srow[i + 3]; // A <- A
    }
  }
  return true;
}

float VulkanOffscreenTarget::take_gpu_frame_ms() noexcept {
  return std::exchange(gpu_frame_ms_, -1.0f);
}

} // namespace yuri::graphics::rhi::vulkan
