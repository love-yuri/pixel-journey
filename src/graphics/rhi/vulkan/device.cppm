//
// Vulkan 2D 渲染设备核心：管线缓存、持久化映射上传缓冲、字形图集与图片纹理、离屏图层与模糊
//

export module yuri.graphics.rhi.vulkan:device;

import :shaders;
import yuri.graphics.types;
import yuri.graphics.text;
import yuri.graphics.canvas;
import yuri.vulkan;
import yuri.log;
import std;
import yuri.profiling;

export namespace yuri::graphics::rhi::vulkan {

/** 着色器视口变换推送常量（Vulkan 与 DX11 通用的 16 字节布局）。 */
struct ViewportPushConstants {
  float scale_x = 2.0f;   // 2 / 视口宽度
  float scale_y = 2.0f;   // 2 / 视口高度
  float offset_x = -1.0f; // -1 - 视口原点横坐标 * scale_x
  float offset_y = -1.0f; // -1 - 视口原点纵坐标 * scale_y
};

/** 模糊着色器的推送常量。 */
struct BlurPushConstants {
  float texel_width = 0.0f;  // 1 / 纹理宽度
  float texel_height = 0.0f; // 1 / 纹理高度
  float direction_x = 1.0f;  // 模糊方向的横向分量
  float direction_y = 0.0f;  // 模糊方向的纵向分量
  float radius = 1.0f;       // 单侧采样数
  float sigma = 1.0f;        // 高斯标准差（纹素）
  float reserved_0 = 0.0f;   // 对齐保留
  float reserved_1 = 0.0f;   // 对齐保留
};

/** 单个可写持久化主机可见 GPU 缓冲。 */
struct MappedBuffer {
  vk::Buffer buffer {};       // Vulkan 缓冲句柄
  vk::DeviceMemory memory {}; // 关联显存句柄
  void *mapped = nullptr;     // 持久映射主机指针
  std::size_t capacity = 0;   // 当前字节容量
};

/** GPU 端驻留的 2D 纹理资源及其采样描述符集。 */
struct GpuTexture {
  vk::Image image {};              // 纹理图像
  vk::DeviceMemory memory {};      // 显存句柄
  vk::ImageView view {};           // 图像视图
  vk::DescriptorSet descriptor {}; // 绑定到 set 0 binding 0 的描述符集
  std::uint32_t width = 0;         // 纹理宽度
  std::uint32_t height = 0;        // 纹理高度
  std::uint32_t mip_levels = 1;    // mipmap 层数
  std::weak_ptr<Image> owner;      // 所属图像，过期后纹理可回收；图层纹理为空
};

/** 可作为渲染目标的纹理及其帧缓冲。 */
struct LayerTarget {
  GpuTexture texture {};                 // 纹理
  vk::Framebuffer framebuffer = nullptr; // 帧缓冲
};

/** 某个嵌套深度上的一对图层纹理：color 保存图层内容与最终模糊结果，temp 保存中间结果。 */
struct LayerSlot {
  LayerTarget color;            // 图层颜色
  LayerTarget temp;             // 中间结果
  std::uint32_t width = 0;      // 纹理宽度
  std::uint32_t height = 0;     // 纹理高度
  bool active = false;          // 本帧是否正被一个打开的图层占用
  bool used_last_frame = false; // 上一次录制是否用到，决定下次录制前是否回收
  bool used_this_frame = false; // 本次录制是否用到
};

/** 每个飞行帧槽位独享的上传缓冲与图层纹理，避免帧间竞争与重建开销。 */
struct FrameUploadRing {
  MappedBuffer quad_buffer {};      // QuadInstance 实例数据缓冲
  MappedBuffer mesh_buffer {};      // PathVertex 路径顶点缓冲
  MappedBuffer composite_buffer {}; // 图层合成实例，帧内按图层依次追加
  MappedBuffer image_staging {};    // 图片上传暂存缓冲
  MappedBuffer glyph_staging {};    // 当前帧的字形上传区
  std::vector<ImagePtr> images;     // 保留纹理所有者，直到本帧的围栏完成
  std::vector<LayerSlot> layers;    // 图层纹理池，按需创建，复用尺寸匹配且空闲的条目
};

/** 按目标像素格式与最终图像布局缓存的 RenderPass 与图形管线组合。 */
struct PipelineSet {
  vk::RenderPass render_pass {};      // 主目标首段：清屏
  vk::RenderPass render_pass_load {}; // 主目标续段：保留已有内容
  vk::Pipeline quad_pipeline {};      // 实例化 SDF + 字形 + 图片管线
  vk::Pipeline mesh_pipeline {};      // 抗锯齿填充三角形管线
};

/**
 * Vulkan 渲染设备内部核心：统一管理着色器、管线、纹理与 DrawList 命令录制。
 */
class VulkanDeviceCore final {
public:
  /** 初始化描述符布局、采样器、着色器模块、模糊管线与 R8 字形图集纹理。 */
  VulkanDeviceCore();

  /** 释放全部 Vulkan 管线、纹理、缓冲与描述符资源。 */
  ~VulkanDeviceCore();

  VulkanDeviceCore(const VulkanDeviceCore &) = delete;
  VulkanDeviceCore &operator=(const VulkanDeviceCore &) = delete;

  /** 获取底层 Vulkan 上下文。 */
  [[nodiscard]] yuri::vulkan::VulkanContext &context() const noexcept {
    return *ctx_;
  }

  /**
   * 获取或按需创建匹配 (format, final_layout) 的 RenderPass 与图形管线。
   * @param format 颜色附件格式
   * @param final_layout 主目标最后一段渲染流程结束后的图像布局
   * @return 管线集合引用
   */
  [[nodiscard]] const PipelineSet &
  get_or_create_pipelines(vk::Format format, vk::ImageLayout final_layout);

  /**
   * 创建或扩容持久化映射缓冲（仅在容量不足时重建）。
   * @param buf 目标缓冲结构
   * @param min_bytes 所需最小字节数
   * @param usage Vulkan 缓冲用途标志
   */
  void ensure_mapped_buffer(MappedBuffer &buf, std::size_t min_bytes, vk::BufferUsageFlags usage);

  /** 释放单个持久化映射缓冲。 */
  void destroy_mapped_buffer(MappedBuffer &buf) noexcept;

  /** 释放整个帧上传缓冲及其图层纹理。 */
  void destroy_upload_ring(FrameUploadRing &ring) noexcept;

  /** 返回上次录制的后端命令和上传统计。 */
  [[nodiscard]] const profiling::FrameCounters &counters() const noexcept {
    return counters_;
  }

  /**
   * 把一个 DrawList 完整录制到主命令缓冲，遇到图层批次时切换到离屏目标并在结束时合成。
   * @param cmd 已开始录制的主命令缓冲
   * @param pipelines 对应主目标格式的管线集合
   * @param framebuffer 主目标帧缓冲
   * @param extent 主目标分辨率
   * @param draw_list 本帧 2D 绘制列表
   * @param ring 本帧槽位专用的持久化上传缓冲
   */
  void record_draw_list(
    vk::CommandBuffer cmd,
    const PipelineSet &pipelines,
    vk::Framebuffer framebuffer,
    vk::Extent2D extent,
    const DrawList &draw_list,
    FrameUploadRing &ring
  );

  /**
   * 确保指定 Image 已上传为 GPU 纹理并返回其采样描述符集。
   * @param image CPU 侧图像对象
   * @param cmd 当前正在录制的主命令缓冲，用于记录首次纹理上传拷贝
   * @param ring 本帧槽位的上传缓冲，图片像素经其暂存后拷贝到显存
   * @param offset 本帧下一张图片的写入偏移
   */
  [[nodiscard]] vk::DescriptorSet ensure_image_texture(
    const ImagePtr &image,
    vk::CommandBuffer cmd,
    FrameUploadRing &ring,
    std::size_t &offset
  );

  /** 等待 Vulkan 逻辑设备空闲。 */
  void wait_idle() const noexcept;

private:
  /** 图形管线的创建参数。 */
  struct PipelineDesc {
    vk::PipelineLayout layout {};                                          // 管线布局
    vk::RenderPass render_pass {};                                         // 兼容的渲染流程
    vk::ShaderModule vertex {};                                            // 顶点着色器
    vk::ShaderModule fragment {};                                          // 片元着色器
    vk::PrimitiveTopology topology = vk::PrimitiveTopology::eTriangleList; // 图元拓扑
    std::span<const vk::VertexInputAttributeDescription> attributes;       // 顶点属性
    std::uint32_t stride = 0;  // 顶点步长，0 表示不绑定顶点缓冲
    bool per_instance = false; // 是否按实例步进
    bool blend = true;         // 是否启用预乘 Alpha 混合
  };

  /** 录制期间当前渲染目标。 */
  struct Target {
    vk::Framebuffer framebuffer = nullptr;  // 帧缓冲
    const PipelineSet *pipelines = nullptr; // 与帧缓冲所在渲染流程兼容的管线集合
    std::uint32_t width = 0;                // 视口宽度（像素）
    std::uint32_t height = 0;               // 视口高度（像素）
    float origin_x = 0.0f;                  // 视口左上角在设备像素坐标中的横坐标
    float origin_y = 0.0f;                  // 视口左上角在设备像素坐标中的纵坐标
    float downscale = 1.0f;                 // 一个视口像素覆盖的设备像素数
  };

  /** 录制期间已打开的离屏图层。 */
  struct ActiveLayer {
    std::size_t slot_index = 0;   // 图层纹理在帧槽位纹理池中的下标
    Rect bounds {};               // 图层在主目标上的范围（设备像素）
    Rect clip {};                 // 合成时的裁剪矩形
    float sigma = 0.0f;           // 模糊半径（设备像素）
    float alpha = 1.0f;           // 整体不透明度
    float clip_radius = 0.0f;     // 合成时的最大圆角裁剪半径
    std::uint32_t clip_flags = 0; // 合成时的四角相对圆角半径
    float uv_width = 1.0f;        // 实际使用区域占纹理宽度的比例
    float uv_height = 1.0f;       // 实际使用区域占纹理高度的比例
    std::uint32_t width = 0;      // 实际使用区域的宽度
    std::uint32_t height = 0;     // 实际使用区域的高度
  };

  /** 创建单附件渲染流程，颜色写入与传输写入对后续的颜色写入和着色器读取可见。 */
  [[nodiscard]] vk::RenderPass make_render_pass(
    vk::Format format,
    vk::ImageLayout initial_layout,
    vk::ImageLayout final_layout,
    vk::AttachmentLoadOp load_op,
    vk::AccessFlags source_access
  ) const;

  /** 按描述创建带动态视口与裁剪的预乘 Alpha 混合图形管线。 */
  [[nodiscard]] vk::Pipeline create_pipeline(const PipelineDesc &desc) const;

  /** 创建线性过滤采样器，可选择对 mipmap 层级做线性过渡。 */
  [[nodiscard]] vk::Sampler create_sampler(bool mipmap) const;

  /** 创建 2D 纹理及绑定的描述符集。 */
  [[nodiscard]] GpuTexture create_texture_2d(
    std::uint32_t width,
    std::uint32_t height,
    vk::Format format,
    std::uint32_t mip_levels,
    vk::ImageUsageFlags usage,
    vk::ImageLayout layout,
    vk::Sampler sampler
  );

  /** 销毁单个 GPU 纹理。 */
  void destroy_texture(GpuTexture &texture) noexcept;

  /** 编译 SPIR-V 字节码数组为 VkShaderModule。 */
  [[nodiscard]] vk::ShaderModule create_shader_module(std::span<const std::uint32_t> spirv) const;

  /** 如有新栅格化字形，增量上传脏行带到 GPU R8 字形图集纹理。 */
  void sync_glyph_atlas(vk::CommandBuffer cmd, MappedBuffer &staging);

  /** 在纹理的全部 mipmap 层级上插入布局与访问屏障。 */
  void transition(
    vk::CommandBuffer cmd,
    const GpuTexture &texture,
    vk::AccessFlags source_access,
    vk::AccessFlags target_access,
    vk::ImageLayout old_layout,
    vk::ImageLayout new_layout,
    vk::PipelineStageFlags source_stage,
    vk::PipelineStageFlags target_stage
  ) const;

  /** 回收上一次录制中没有用到的图层纹理，必须在所属帧槽位的栅栏等待之后调用。 */
  void retire_unused_layers(FrameUploadRing &ring) noexcept;

  /** 取得一对尺寸匹配且空闲的图层纹理，没有则新建；录制期间不销毁任何图层纹理。 */
  [[nodiscard]] LayerSlot &acquire_layer_slot(
    FrameUploadRing &ring,
    std::uint32_t width,
    std::uint32_t height,
    vk::CommandBuffer cmd
  );

  /** 记录本帧图层纹理的使用情况，供下次录制前回收。 */
  static void finish_layers(FrameUploadRing &ring) noexcept;

  /** 对图层颜色纹理做两次可分离高斯模糊，结果写回颜色纹理。 */
  void record_blur(vk::CommandBuffer cmd, LayerSlot &slot, float sigma);

  /** 透明度合成仅用颜色目标，模糊时再按需创建中间纹理。 */
  void init_layer_target(
    vk::CommandBuffer cmd,
    LayerTarget &target,
    std::uint32_t texture_width,
    std::uint32_t texture_height
  );

  /** 回收所属图像已被销毁的图片纹理。 */
  void prune_image_textures() noexcept;

  profiling::FrameCounters counters_ {}; // 当前绘制列表的命令和上传量

  yuri::vulkan::VulkanContext *ctx_ = nullptr;   // 全局 Vulkan 上下文指针
  vk::DescriptorSetLayout descriptor_layout_ {}; // set 0 纹理采样描述符布局
  vk::DescriptorPool descriptor_pool_ {};        // 纹理采样描述符池
  vk::PipelineLayout quad_pipeline_layout_ {};   // Quad 管线布局（含描述符与推送常量）
  vk::PipelineLayout mesh_pipeline_layout_ {};   // Mesh 管线布局（仅含推送常量）
  vk::PipelineLayout blur_pipeline_layout_ {};   // 模糊管线布局（含描述符与推送常量）
  vk::Sampler linear_sampler_ {};                // 线性过滤、边缘钳制采样器
  vk::Sampler mipmap_sampler_ {};                // 带 mipmap 三线性过滤的采样器
  vk::ShaderModule quad_vert_ {};                // Quad 顶点着色器模块
  vk::ShaderModule quad_frag_ {};                // Quad 片元着色器模块
  vk::ShaderModule mesh_vert_ {};                // Mesh 顶点着色器模块
  vk::ShaderModule mesh_frag_ {};                // Mesh 片元着色器模块
  vk::ShaderModule blur_vert_ {};                // 模糊顶点着色器模块
  vk::ShaderModule blur_frag_ {};                // 模糊片元着色器模块
  PipelineSet layer_pipelines_;    // 离屏图层的渲染流程与管线，固定 BGRA8 与 GENERAL 布局
  vk::Pipeline blur_pipeline_ {};  // 全屏高斯模糊管线
  GpuTexture atlas_texture_ {};    // 2048x2048 R8 字形图集纹理
  bool atlas_initialized_ = false; // 首次上传后图集处于只读布局
  std::unordered_map<std::uint64_t, PipelineSet> pipelines_; // (format, layout) -> 管线集合
  std::unordered_map<std::uint64_t, GpuTexture> images_;     // Image::id -> GPU 纹理缓存
};

} // namespace yuri::graphics::rhi::vulkan

namespace yuri::graphics::rhi::vulkan {

namespace {

constexpr vk::Format kLayerFormat = vk::Format::eB8G8R8A8Unorm; // 离屏图层纹理格式，与交换链一致
constexpr std::uint32_t kLayerAlignment = 64; // 图层纹理尺寸对齐，减少动画中的重复分配
constexpr std::size_t kMaxLayerDepth = 4;     // 离屏图层的最大嵌套深度
constexpr float kMaxBlurSigma = 6.0f;         // 图层纹理上允许的最大模糊标准差
constexpr float kMaxBlurRadius = 32.0f;       // 单侧最大采样数

/** 把 0xAARRGGBB 转换为预乘 Alpha 的清屏颜色。 */
vk::ClearColorValue to_premul_clear_color(const Color color) noexcept {
  const float a = static_cast<float>(color_alpha(color)) / 255.0f;
  const float r = static_cast<float>(color_red(color)) / 255.0f * a;
  const float g = static_cast<float>(color_green(color)) / 255.0f * a;
  const float b = static_cast<float>(color_blue(color)) / 255.0f * a;
  return vk::ClearColorValue { std::array<float, 4> { r, g, b, a } };
}

/** 构造管线缓存复合键。 */
constexpr std::uint64_t
pipeline_cache_key(const vk::Format format, const vk::ImageLayout layout) noexcept {
  return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(format)) << 32u)
         | static_cast<std::uint64_t>(static_cast<std::uint32_t>(layout));
}

/**
 * 判断以 start 处 BeginLayer 开始的图层到对应的 EndLayer 之间是否有实际绘制。
 * @param batches 全部批次
 * @param start BeginLayer 批次下标
 */
bool is_empty_layer(const std::span<const DrawBatch> batches, const std::size_t start) noexcept {
  std::size_t depth = 0;
  for (std::size_t i = start + 1; i < batches.size(); ++i) {
    switch (batches[i].kind) {
      case BatchKind::BeginLayer: ++depth; break;
      case BatchKind::EndLayer:
        if (depth == 0) {
          return true;
        }
        --depth;
        break;
      default: return false;
    }
  }
  return false;
}

/** 预乘 Alpha 混合：Out = Src + Dst * (1 - Src.a)，所有管线共用。 */
constexpr vk::PipelineColorBlendAttachmentState kPremultipliedBlend {
  true,
  vk::BlendFactor::eOne,
  vk::BlendFactor::eOneMinusSrcAlpha,
  vk::BlendOp::eAdd,
  vk::BlendFactor::eOne,
  vk::BlendFactor::eOneMinusSrcAlpha,
  vk::BlendOp::eAdd,
  vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB
    | vk::ColorComponentFlagBits::eA,
};

/** 与 DX11 D3D11_INPUT_PER_INSTANCE_DATA 一一对应的 64 字节单缓存行实例顶点属性。 */
constexpr std::array<vk::VertexInputAttributeDescription, 4> kQuadAttributes {
  vk::VertexInputAttributeDescription { 0, 0, vk::Format::eR32G32B32A32Sfloat, 0 },
  vk::VertexInputAttributeDescription { 1, 0, vk::Format::eR32G32B32A32Sfloat, 16 },
  vk::VertexInputAttributeDescription { 2, 0, vk::Format::eR32G32B32A32Sfloat, 32 },
  vk::VertexInputAttributeDescription { 3, 0, vk::Format::eR32G32B32A32Uint, 48 },
};

/** 填充三角形的顶点属性：位置、颜色、裁剪矩形与五条轮廓边的边距。 */
constexpr std::array<vk::VertexInputAttributeDescription, 5> kMeshAttributes {
  vk::VertexInputAttributeDescription { 0, 0, vk::Format::eR32G32Sfloat, 0 },
  vk::VertexInputAttributeDescription { 1, 0, vk::Format::eR32Uint, 8 },
  vk::VertexInputAttributeDescription { 2, 0, vk::Format::eR32G32B32A32Sfloat, 12 },
  vk::VertexInputAttributeDescription { 3, 0, vk::Format::eR32G32B32A32Sfloat, 28 },
  vk::VertexInputAttributeDescription { 4, 0, vk::Format::eR32Sfloat, 44 },
};

} // namespace

VulkanDeviceCore::VulkanDeviceCore() : ctx_(yuri::vulkan::vulkan_context()) {
  auto &dev = ctx_->logic_device;

  const vk::DescriptorSetLayoutBinding sampler_binding {
    0, vk::DescriptorType::eCombinedImageSampler, 1, vk::ShaderStageFlagBits::eFragment, nullptr,
  };
  descriptor_layout_ = vk::check_vk_result(
    dev.createDescriptorSetLayout({ {}, 1, &sampler_binding }), "创建纹理描述符集布局"
  );
  const vk::DescriptorPoolSize pool_size { vk::DescriptorType::eCombinedImageSampler, 1024 };
  descriptor_pool_ = vk::check_vk_result(
    dev.createDescriptorPool(
      { vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, 1024, 1, &pool_size }
    ),
    "创建纹理描述符池"
  );

  const vk::PushConstantRange viewport_range {
    vk::ShaderStageFlagBits::eVertex,
    0,
    sizeof(ViewportPushConstants),
  };
  quad_pipeline_layout_ = vk::check_vk_result(
    dev.createPipelineLayout({ {}, 1, &descriptor_layout_, 1, &viewport_range }),
    "创建 Quad 管线布局"
  );
  mesh_pipeline_layout_ = vk::check_vk_result(
    dev.createPipelineLayout({ {}, 0, nullptr, 1, &viewport_range }), "创建 Mesh 管线布局"
  );
  const vk::PushConstantRange blur_range {
    vk::ShaderStageFlagBits::eFragment,
    0,
    sizeof(BlurPushConstants),
  };
  blur_pipeline_layout_ = vk::check_vk_result(
    dev.createPipelineLayout({ {}, 1, &descriptor_layout_, 1, &blur_range }), "创建模糊管线布局"
  );

  linear_sampler_ = create_sampler(false);
  mipmap_sampler_ = create_sampler(true);

  quad_vert_ = create_shader_module(shaders::kQuadVertSpv);
  quad_frag_ = create_shader_module(shaders::kQuadFragSpv);
  mesh_vert_ = create_shader_module(shaders::kMeshVertSpv);
  mesh_frag_ = create_shader_module(shaders::kMeshFragSpv);
  blur_vert_ = create_shader_module(shaders::kBlurVertSpv);
  blur_frag_ = create_shader_module(shaders::kBlurFragSpv);

  // 图层纹理固定为 BGRA8 并始终处于 GENERAL 布局，读写之间不需要布局转换；
  // 它与交换链格式未必相同，因此配套一套独立的渲染流程与管线
  const vk::AccessFlags layer_source =
    vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eShaderRead;
  layer_pipelines_.render_pass = make_render_pass(
    kLayerFormat,
    vk::ImageLayout::eGeneral,
    vk::ImageLayout::eGeneral,
    vk::AttachmentLoadOp::eClear,
    layer_source
  );
  layer_pipelines_.render_pass_load = make_render_pass(
    kLayerFormat,
    vk::ImageLayout::eGeneral,
    vk::ImageLayout::eGeneral,
    vk::AttachmentLoadOp::eDontCare,
    layer_source
  );
  layer_pipelines_.quad_pipeline = create_pipeline(
    PipelineDesc {
      .layout = quad_pipeline_layout_,
      .render_pass = layer_pipelines_.render_pass,
      .vertex = quad_vert_,
      .fragment = quad_frag_,
      .topology = vk::PrimitiveTopology::eTriangleStrip,
      .attributes = kQuadAttributes,
      .stride = sizeof(QuadInstance),
      .per_instance = true,
    }
  );
  layer_pipelines_.mesh_pipeline = create_pipeline(
    PipelineDesc {
      .layout = mesh_pipeline_layout_,
      .render_pass = layer_pipelines_.render_pass,
      .vertex = mesh_vert_,
      .fragment = mesh_frag_,
      .attributes = kMeshAttributes,
      .stride = sizeof(PathVertex),
    }
  );
  blur_pipeline_ = create_pipeline(
    PipelineDesc {
      .layout = blur_pipeline_layout_,
      .render_pass = layer_pipelines_.render_pass_load,
      .vertex = blur_vert_,
      .fragment = blur_frag_,
      .blend = false,
    }
  );

  // R8 字形图集纹理及持久化暂存缓冲
  auto &atlas = global_glyph_atlas();
  atlas_texture_ = create_texture_2d(
    atlas.width(),
    atlas.height(),
    vk::Format::eR8Unorm,
    1,
    vk::ImageUsageFlagBits::eTransferDst,
    vk::ImageLayout::eShaderReadOnlyOptimal,
    linear_sampler_
  );
}

VulkanDeviceCore::~VulkanDeviceCore() {
  if (ctx_ == nullptr || !ctx_->logic_device) {
    return;
  }
  auto &dev = ctx_->logic_device;
  void(dev.waitIdle());

  destroy_texture(atlas_texture_);
  for (auto &[_, texture] : images_) {
    destroy_texture(texture);
  }
  images_.clear();

  for (auto &[_, set] : pipelines_) {
    dev.destroyPipeline(set.quad_pipeline);
    dev.destroyPipeline(set.mesh_pipeline);
    dev.destroyRenderPass(set.render_pass);
    dev.destroyRenderPass(set.render_pass_load);
  }
  pipelines_.clear();
  dev.destroyPipeline(blur_pipeline_);
  dev.destroyPipeline(layer_pipelines_.quad_pipeline);
  dev.destroyPipeline(layer_pipelines_.mesh_pipeline);
  dev.destroyRenderPass(layer_pipelines_.render_pass);
  dev.destroyRenderPass(layer_pipelines_.render_pass_load);
  dev.destroyShaderModule(quad_vert_);
  dev.destroyShaderModule(quad_frag_);
  dev.destroyShaderModule(mesh_vert_);
  dev.destroyShaderModule(mesh_frag_);
  dev.destroyShaderModule(blur_vert_);
  dev.destroyShaderModule(blur_frag_);
  dev.destroySampler(linear_sampler_);
  dev.destroySampler(mipmap_sampler_);
  dev.destroyPipelineLayout(quad_pipeline_layout_);
  dev.destroyPipelineLayout(mesh_pipeline_layout_);
  dev.destroyPipelineLayout(blur_pipeline_layout_);
  dev.destroyDescriptorPool(descriptor_pool_);
  dev.destroyDescriptorSetLayout(descriptor_layout_);
}

vk::ShaderModule
VulkanDeviceCore::create_shader_module(const std::span<const std::uint32_t> spirv) const {
  const vk::ShaderModuleCreateInfo info { {}, spirv.size_bytes(), spirv.data() };
  return vk::check_vk_result(
    ctx_->logic_device.createShaderModule(info), "创建 SPIR-V ShaderModule"
  );
}

vk::Sampler VulkanDeviceCore::create_sampler(const bool mipmap) const {
  const vk::SamplerCreateInfo info {
    {},
    vk::Filter::eLinear,
    vk::Filter::eLinear,
    mipmap ? vk::SamplerMipmapMode::eLinear : vk::SamplerMipmapMode::eNearest,
    vk::SamplerAddressMode::eClampToEdge,
    vk::SamplerAddressMode::eClampToEdge,
    vk::SamplerAddressMode::eClampToEdge,
    0.0f,
    false,
    1.0f,
    false,
    vk::CompareOp::eNever,
    0.0f,
    mipmap ? 16.0f : 0.0f,
    vk::BorderColor::eFloatTransparentBlack,
    false,
  };
  return vk::check_vk_result(ctx_->logic_device.createSampler(info), "创建采样器");
}

vk::RenderPass VulkanDeviceCore::make_render_pass(
  const vk::Format format,
  const vk::ImageLayout initial_layout,
  const vk::ImageLayout final_layout,
  const vk::AttachmentLoadOp load_op,
  const vk::AccessFlags source_access
) const {
  const vk::AttachmentDescription color_attachment {
    {},
    format,
    vk::SampleCountFlagBits::e1,
    load_op,
    vk::AttachmentStoreOp::eStore,
    vk::AttachmentLoadOp::eDontCare,
    vk::AttachmentStoreOp::eDontCare,
    initial_layout,
    final_layout,
  };
  const vk::AttachmentReference color_reference { 0, vk::ImageLayout::eColorAttachmentOptimal };
  const vk::SubpassDescription subpass {
    {},      vk::PipelineBindPoint::eGraphics, 0, nullptr, 1, &color_reference, nullptr, nullptr, 0,
    nullptr,
  };
  // 之前的传输写入、颜色写入以及着色器读取，对本流程的颜色写入和着色器读取可见
  const vk::SubpassDependency dependency {
    vk::kSubpassExternal,
    0,
    vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eTransfer
      | vk::PipelineStageFlagBits::eFragmentShader,
    vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eFragmentShader,
    vk::AccessFlagBits::eTransferWrite | source_access,
    vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eShaderRead,
    vk::DependencyFlagBits::eByRegion,
  };
  return vk::check_vk_result(
    ctx_->logic_device.createRenderPass({ {}, 1, &color_attachment, 1, &subpass, 1, &dependency }),
    "创建 RenderPass"
  );
}

vk::Pipeline VulkanDeviceCore::create_pipeline(const PipelineDesc &desc) const {
  const std::array<vk::PipelineShaderStageCreateInfo, 2> stages {
    vk::PipelineShaderStageCreateInfo { {}, vk::ShaderStageFlagBits::eVertex, desc.vertex, "main" },
    vk::PipelineShaderStageCreateInfo {
      {}, vk::ShaderStageFlagBits::eFragment, desc.fragment, "main" },
  };
  const vk::VertexInputBindingDescription binding {
    0,
    desc.stride,
    desc.per_instance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex,
  };
  const vk::PipelineVertexInputStateCreateInfo vertex_input {
    {},
    desc.stride > 0 ? 1u : 0u,
    &binding,
    static_cast<std::uint32_t>(desc.attributes.size()),
    desc.attributes.data(),
  };
  const vk::PipelineInputAssemblyStateCreateInfo input_assembly { {}, desc.topology, false };
  const vk::PipelineViewportStateCreateInfo viewport_state { {}, 1, nullptr, 1, nullptr };
  const vk::PipelineRasterizationStateCreateInfo raster {
    {},
    false,
    false,
    vk::PolygonMode::eFill,
    vk::CullModeFlagBits::eNone,
    vk::FrontFace::eClockwise,
    false,
    0.0f,
    0.0f,
    0.0f,
    1.0f,
  };
  const vk::PipelineMultisampleStateCreateInfo multisample {
    {}, vk::SampleCountFlagBits::e1, false
  };
  vk::PipelineColorBlendAttachmentState blend_state = kPremultipliedBlend;
  // 直接覆盖目标的管线（如模糊）关闭混合
  blend_state.blendEnable = desc.blend ? 1u : 0u;
  const vk::PipelineColorBlendStateCreateInfo color_blend {
    {}, false, vk::LogicOp::eCopy, 1, &blend_state,
  };
  constexpr std::array<vk::DynamicState, 2> dynamic_states {
    vk::DynamicState::eViewport,
    vk::DynamicState::eScissor,
  };
  const vk::PipelineDynamicStateCreateInfo dynamic_info {
    {},
    static_cast<std::uint32_t>(dynamic_states.size()),
    dynamic_states.data(),
  };
  const vk::GraphicsPipelineCreateInfo info {
    {},
    static_cast<std::uint32_t>(stages.size()),
    stages.data(),
    &vertex_input,
    &input_assembly,
    nullptr,
    &viewport_state,
    &raster,
    &multisample,
    nullptr,
    &color_blend,
    &dynamic_info,
    desc.layout,
    desc.render_pass,
    0,
  };
  return vk::check_vk_result(
    ctx_->logic_device.createGraphicsPipeline(nullptr, info), "创建 2D 图形管线"
  );
}

const PipelineSet &VulkanDeviceCore::get_or_create_pipelines(
  const vk::Format format,
  const vk::ImageLayout final_layout
) {
  const auto key = pipeline_cache_key(format, final_layout);
  if (const auto it = pipelines_.find(key); it != pipelines_.end()) {
    return it->second;
  }

  PipelineSet set;
  // 主目标首段清屏；之后每次从离屏图层返回时以保留内容的方式续画
  // 两个流程只有加载方式不同，依赖保持一致才视为兼容，同一套管线才能在两者间切换
  const vk::AccessFlags source =
    vk::AccessFlagBits::eColorAttachmentWrite | vk::AccessFlagBits::eShaderRead;
  set.render_pass = make_render_pass(
    format, vk::ImageLayout::eUndefined, final_layout, vk::AttachmentLoadOp::eClear, source
  );
  set.render_pass_load =
    make_render_pass(format, final_layout, final_layout, vk::AttachmentLoadOp::eLoad, source);
  // 实例布局与 DX11 的逐实例顶点输入一一对应
  set.quad_pipeline = create_pipeline(
    PipelineDesc {
      .layout = quad_pipeline_layout_,
      .render_pass = set.render_pass,
      .vertex = quad_vert_,
      .fragment = quad_frag_,
      .topology = vk::PrimitiveTopology::eTriangleStrip,
      .attributes = kQuadAttributes,
      .stride = sizeof(QuadInstance),
      .per_instance = true,
    }
  );
  set.mesh_pipeline = create_pipeline(
    PipelineDesc {
      .layout = mesh_pipeline_layout_,
      .render_pass = set.render_pass,
      .vertex = mesh_vert_,
      .fragment = mesh_frag_,
      .attributes = kMeshAttributes,
      .stride = sizeof(PathVertex),
    }
  );

  auto [it, _] = pipelines_.emplace(key, set);
  return it->second;
}

void VulkanDeviceCore::ensure_mapped_buffer(
  MappedBuffer &buf,
  const std::size_t min_bytes,
  const vk::BufferUsageFlags usage
) {
  if (min_bytes == 0 || buf.capacity >= min_bytes) {
    return;
  }

  ++counters_.buffer_reallocations;
  const std::size_t new_capacity =
    std::max(min_bytes, std::max<std::size_t>(buf.capacity * 2, 65536));
  destroy_mapped_buffer(buf);
  auto &dev = ctx_->logic_device;

  const vk::BufferCreateInfo create_info { {}, new_capacity, usage, vk::SharingMode::eExclusive };
  buf.buffer = vk::check_vk_result(dev.createBuffer(create_info), "创建持久化 GPU 缓冲");

  const auto requirements = dev.getBufferMemoryRequirements(buf.buffer);
  // 读回缓冲优先选带缓存的内存类型以加快 CPU 读取，其余取主机可见的一致性内存
  const auto properties = ctx_->physical_device.getMemoryProperties();
  std::optional<std::uint32_t> preferred;
  if (usage & vk::BufferUsageFlagBits::eTransferDst) {
    for (std::uint32_t i = 0; i < properties.memoryTypeCount; ++i) {
      const auto flags =
        vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent
        | vk::MemoryPropertyFlagBits::eHostCached;
      if (
        (requirements.memoryTypeBits & (1u << i)) != 0
        && (properties.memoryTypes[i].propertyFlags & flags) == flags
      ) {
        preferred = i;
        break;
      }
    }
  }
  const auto memory_type = preferred.value_or(
    vk::find_memory_type(
      ctx_->physical_device,
      requirements.memoryTypeBits,
      vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent
    )
  );
  buf.memory = vk::check_vk_result(
    dev.allocateMemory({ requirements.size, memory_type }), "分配持久化 GPU 缓冲显存"
  );
  vk::check_vk_result(dev.bindBufferMemory(buf.buffer, buf.memory, 0), "绑定缓冲显存");
  buf.mapped =
    vk::check_vk_result(dev.mapMemory(buf.memory, 0, new_capacity), "映射持久化 GPU 缓冲");
  buf.capacity = new_capacity;
}

void VulkanDeviceCore::destroy_mapped_buffer(MappedBuffer &buf) noexcept {
  if (ctx_ == nullptr || !ctx_->logic_device) {
    return;
  }
  auto &dev = ctx_->logic_device;
  if (buf.mapped != nullptr && buf.memory) {
    dev.unmapMemory(buf.memory);
    buf.mapped = nullptr;
  }
  if (buf.buffer) {
    dev.destroyBuffer(buf.buffer);
    buf.buffer = nullptr;
  }
  if (buf.memory) {
    dev.freeMemory(buf.memory);
    buf.memory = nullptr;
  }
  buf.capacity = 0;
}

void VulkanDeviceCore::destroy_upload_ring(FrameUploadRing &ring) noexcept {
  if (ctx_ == nullptr || !ctx_->logic_device) {
    return;
  }
  destroy_mapped_buffer(ring.quad_buffer);
  destroy_mapped_buffer(ring.mesh_buffer);
  destroy_mapped_buffer(ring.composite_buffer);
  destroy_mapped_buffer(ring.image_staging);
  destroy_mapped_buffer(ring.glyph_staging);
  ring.images.clear();
  for (auto &slot : ring.layers) {
    destroy_texture(slot.color.texture);
    destroy_texture(slot.temp.texture);
    if (slot.color.framebuffer) {
      ctx_->logic_device.destroyFramebuffer(slot.color.framebuffer);
    }
    if (slot.temp.framebuffer) {
      ctx_->logic_device.destroyFramebuffer(slot.temp.framebuffer);
    }
  }
  ring.layers.clear();
}

GpuTexture VulkanDeviceCore::create_texture_2d(
  const std::uint32_t width,
  const std::uint32_t height,
  const vk::Format format,
  const std::uint32_t mip_levels,
  const vk::ImageUsageFlags usage,
  const vk::ImageLayout layout,
  const vk::Sampler sampler
) {
  GpuTexture texture;
  auto &dev = ctx_->logic_device;
  texture.width = width;
  texture.height = height;
  texture.mip_levels = mip_levels;
  const vk::ImageCreateInfo image_info {
    {},
    vk::ImageType::e2D,
    format,
    vk::Extent3D { width, height, 1 },
    mip_levels,
    1,
    vk::SampleCountFlagBits::e1,
    vk::ImageTiling::eOptimal,
    usage | vk::ImageUsageFlagBits::eSampled,
    vk::SharingMode::eExclusive,
    0,
    nullptr,
    vk::ImageLayout::eUndefined,
  };
  texture.image = vk::check_vk_result(dev.createImage(image_info), "创建 2D 纹理图像");

  const auto requirements = dev.getImageMemoryRequirements(texture.image);
  const auto memory_type = vk::find_memory_type(
    ctx_->physical_device, requirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal
  );
  texture.memory =
    vk::check_vk_result(dev.allocateMemory({ requirements.size, memory_type }), "分配 2D 纹理显存");
  vk::check_vk_result(dev.bindImageMemory(texture.image, texture.memory, 0), "绑定 2D 纹理显存");

  const vk::ImageSubresourceRange range { vk::ImageAspectFlagBits::eColor, 0, mip_levels, 0, 1 };
  const vk::ImageViewCreateInfo view_info {
    {}, texture.image, vk::ImageViewType::e2D, format, vk::ComponentMapping {}, range,
  };
  texture.view = vk::check_vk_result(dev.createImageView(view_info), "创建 2D 纹理视图");

  const vk::DescriptorSetAllocateInfo allocate_info { descriptor_pool_, 1, &descriptor_layout_ };
  const auto sets =
    vk::check_vk_result(dev.allocateDescriptorSets(allocate_info), "分配纹理描述符集");
  texture.descriptor = sets.front();

  const vk::DescriptorImageInfo image_info_binding { sampler, texture.view, layout };
  const vk::WriteDescriptorSet write {
    texture.descriptor, 0, 0, 1, vk::DescriptorType::eCombinedImageSampler, &image_info_binding,
  };
  dev.updateDescriptorSets(1, &write, 0, nullptr);
  return texture;
}

void VulkanDeviceCore::destroy_texture(GpuTexture &texture) noexcept {
  if (ctx_ == nullptr || !ctx_->logic_device) {
    return;
  }
  auto &dev = ctx_->logic_device;
  if (texture.descriptor && descriptor_pool_) {
    // 描述符集随描述符池一并回收，这里只释放自己的引用
    void(dev.freeDescriptorSets(descriptor_pool_, 1, &texture.descriptor));
    texture.descriptor = nullptr;
  }
  if (texture.view) {
    dev.destroyImageView(texture.view);
    texture.view = nullptr;
  }
  if (texture.image) {
    dev.destroyImage(texture.image);
    texture.image = nullptr;
  }
  if (texture.memory) {
    dev.freeMemory(texture.memory);
    texture.memory = nullptr;
  }
}

void VulkanDeviceCore::transition(
  const vk::CommandBuffer cmd,
  const GpuTexture &texture,
  const vk::AccessFlags source_access,
  const vk::AccessFlags target_access,
  const vk::ImageLayout old_layout,
  const vk::ImageLayout new_layout,
  const vk::PipelineStageFlags source_stage,
  const vk::PipelineStageFlags target_stage
) const {
  const vk::ImageMemoryBarrier barrier {
    source_access,
    target_access,
    old_layout,
    new_layout,
    vk::QueueFamilyIgnored,
    vk::QueueFamilyIgnored,
    texture.image,
    vk::ImageSubresourceRange { vk::ImageAspectFlagBits::eColor, 0, texture.mip_levels, 0, 1 },
  };
  cmd.pipelineBarrier(source_stage, target_stage, {}, 0, nullptr, 0, nullptr, 1, &barrier);
}

void VulkanDeviceCore::sync_glyph_atlas(const vk::CommandBuffer cmd, MappedBuffer &staging) {
  auto &atlas = global_glyph_atlas();
  if (!atlas_initialized_) {
    atlas.mark_all_dirty();
  }
  const auto dirty = atlas.take_dirty_band();
  if (!dirty.has_value()) {
    return;
  }

  const std::uint32_t width = atlas.width();
  const std::size_t row_offset = static_cast<std::size_t>(dirty->y) * width;
  const std::size_t byte_count = static_cast<std::size_t>(dirty->height) * width;
  counters_.upload_bytes += byte_count;
  ensure_mapped_buffer(staging, byte_count, vk::BufferUsageFlagBits::eTransferSrc);
  std::memcpy(staging.mapped, atlas.pixels().data() + row_offset, byte_count);

  transition(
    cmd,
    atlas_texture_,
    atlas_initialized_ ? vk::AccessFlags(vk::AccessFlagBits::eShaderRead) : vk::AccessFlags {},
    vk::AccessFlagBits::eTransferWrite,
    atlas_initialized_ ? vk::ImageLayout::eShaderReadOnlyOptimal : vk::ImageLayout::eUndefined,
    vk::ImageLayout::eTransferDstOptimal,
    atlas_initialized_ ? vk::PipelineStageFlagBits::eFragmentShader :
                         vk::PipelineStageFlagBits::eTopOfPipe,
    vk::PipelineStageFlagBits::eTransfer
  );
  atlas_initialized_ = true;
  const vk::BufferImageCopy copy_region {
    0,
    width,
    dirty->height,
    vk::ImageSubresourceLayers { vk::ImageAspectFlagBits::eColor, 0, 0, 1 },
    vk::Offset3D { 0, static_cast<std::int32_t>(dirty->y), 0 },
    vk::Extent3D { width, dirty->height, 1 },
  };
  cmd.copyBufferToImage(
    staging.buffer, atlas_texture_.image, vk::ImageLayout::eTransferDstOptimal, 1, &copy_region
  );
  transition(
    cmd,
    atlas_texture_,
    vk::AccessFlagBits::eTransferWrite,
    vk::AccessFlagBits::eShaderRead,
    vk::ImageLayout::eTransferDstOptimal,
    vk::ImageLayout::eShaderReadOnlyOptimal,
    vk::PipelineStageFlagBits::eTransfer,
    vk::PipelineStageFlagBits::eFragmentShader
  );
}

void VulkanDeviceCore::prune_image_textures() noexcept {
  // 帧槽位持有在途图片，弱引用过期时所有使用它的提交均已完成。
  for (auto it = images_.begin(); it != images_.end();) {
    if (it->second.owner.expired()) {
      destroy_texture(it->second);
      it = images_.erase(it);
    } else {
      ++it;
    }
  }
}

vk::DescriptorSet VulkanDeviceCore::ensure_image_texture(
  const ImagePtr &image,
  const vk::CommandBuffer cmd,
  FrameUploadRing &ring,
  std::size_t &offset
) {
  if (!image) {
    return atlas_texture_.descriptor;
  }
  if (const auto it = images_.find(image->id()); it != images_.end()) {
    return it->second.descriptor;
  }

  const auto levels = std::max(1u, image->level_count());
  ++counters_.texture_creations;
  auto texture = create_texture_2d(
    static_cast<std::uint32_t>(image->width()),
    static_cast<std::uint32_t>(image->height()),
    vk::Format::eR8G8B8A8Unorm,
    levels,
    vk::ImageUsageFlagBits::eTransferDst,
    vk::ImageLayout::eShaderReadOnlyOptimal,
    mipmap_sampler_
  );

  // RGBA8 每级字节数为 4 的倍数，连续追加时偏移保持对齐。
  std::vector<vk::BufferImageCopy> regions;
  regions.reserve(levels);
  for (std::uint32_t level = 0; level < levels; ++level) {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    const auto pixels = image->level(level, &width, &height);
    std::memcpy(
      static_cast<std::uint8_t *>(ring.image_staging.mapped) + offset, pixels.data(), pixels.size()
    );
    regions.push_back(
      vk::BufferImageCopy {
        offset,
        0,
        0,
        vk::ImageSubresourceLayers { vk::ImageAspectFlagBits::eColor, level, 0, 1 },
        vk::Offset3D { 0, 0, 0 },
        vk::Extent3D { width, height, 1 },
      }
    );
    offset += pixels.size();
  }

  transition(
    cmd,
    texture,
    {},
    vk::AccessFlagBits::eTransferWrite,
    vk::ImageLayout::eUndefined,
    vk::ImageLayout::eTransferDstOptimal,
    vk::PipelineStageFlagBits::eTopOfPipe,
    vk::PipelineStageFlagBits::eTransfer
  );
  cmd.copyBufferToImage(
    ring.image_staging.buffer,
    texture.image,
    vk::ImageLayout::eTransferDstOptimal,
    static_cast<std::uint32_t>(regions.size()),
    regions.data()
  );
  transition(
    cmd,
    texture,
    vk::AccessFlagBits::eTransferWrite,
    vk::AccessFlagBits::eShaderRead,
    vk::ImageLayout::eTransferDstOptimal,
    vk::ImageLayout::eShaderReadOnlyOptimal,
    vk::PipelineStageFlagBits::eTransfer,
    vk::PipelineStageFlagBits::eFragmentShader
  );

  texture.owner = image;
  const auto descriptor = texture.descriptor;
  images_.emplace(image->id(), std::move(texture));
  return descriptor;
}

void VulkanDeviceCore::retire_unused_layers(FrameUploadRing &ring) noexcept {
  auto &dev = ctx_->logic_device;
  // 调用前已等待本帧槽位的栅栏，上一帧不会再访问这些纹理
  std::erase_if(ring.layers, [&](LayerSlot &slot) {
    if (slot.used_last_frame) {
      slot.used_last_frame = false;
      return false;
    }
    if (slot.color.framebuffer) {
      dev.destroyFramebuffer(slot.color.framebuffer);
    }
    if (slot.temp.framebuffer) {
      dev.destroyFramebuffer(slot.temp.framebuffer);
    }
    destroy_texture(slot.color.texture);
    destroy_texture(slot.temp.texture);
    return true;
  });
}

LayerSlot &VulkanDeviceCore::acquire_layer_slot(
  FrameUploadRing &ring,
  const std::uint32_t width,
  const std::uint32_t height,
  const vk::CommandBuffer cmd
) {
  const auto round_up = [](const std::uint32_t value) {
    return ((std::max(value, 1u) + kLayerAlignment - 1u) / kLayerAlignment) * kLayerAlignment;
  };
  const std::uint32_t texture_width = round_up(width);
  const std::uint32_t texture_height = round_up(height);
  for (auto &slot : ring.layers) {
    if (!slot.active && slot.width == texture_width && slot.height == texture_height) {
      slot.used_this_frame = true;
      return slot;
    }
  }

  // 同一帧可能先后打开尺寸不同的图层，已录制命令引用的纹理不能销毁，只能追加新条目；
  // 没用到的条目留到下一次录制该帧槽位时回收
  ring.layers.emplace_back();
  LayerSlot &slot = ring.layers.back();
  slot.width = texture_width;
  slot.height = texture_height;
  slot.used_this_frame = true;

  init_layer_target(cmd, slot.color, texture_width, texture_height);
  return slot;
}

void VulkanDeviceCore::init_layer_target(
  vk::CommandBuffer cmd,
  LayerTarget &target,
  const std::uint32_t texture_width,
  const std::uint32_t texture_height
) {
  auto &dev = ctx_->logic_device;
  ++counters_.texture_creations;
  target.texture = create_texture_2d(
    texture_width,
    texture_height,
    kLayerFormat,
    1,
    vk::ImageUsageFlagBits::eColorAttachment,
    vk::ImageLayout::eGeneral,
    linear_sampler_
  );
  // 新建的图像处于 UNDEFINED 布局，先转换到图层纹理常驻的 GENERAL 布局
  transition(
    cmd,
    target.texture,
    {},
    {},
    vk::ImageLayout::eUndefined,
    vk::ImageLayout::eGeneral,
    vk::PipelineStageFlagBits::eTopOfPipe,
    vk::PipelineStageFlagBits::eColorAttachmentOutput | vk::PipelineStageFlagBits::eFragmentShader
  );
  const vk::FramebufferCreateInfo framebuffer_info {
    {}, layer_pipelines_.render_pass, 1, &target.texture.view, texture_width, texture_height, 1,
  };
  target.framebuffer =
    vk::check_vk_result(dev.createFramebuffer(framebuffer_info), "创建图层帧缓冲");
}

void VulkanDeviceCore::finish_layers(FrameUploadRing &ring) noexcept {
  for (auto &slot : ring.layers) {
    slot.used_last_frame = slot.used_this_frame;
    slot.used_this_frame = false;
    slot.active = false;
  }
}

void VulkanDeviceCore::record_blur(vk::CommandBuffer cmd, LayerSlot &slot, const float sigma) {
  if (!slot.temp.framebuffer) {
    init_layer_target(cmd, slot.temp, slot.width, slot.height);
  }
  auto &color = slot.color.texture;
  auto &temp = slot.temp.texture;
  // 图层颜色纹理刚作为渲染目标写入，之后要被采样；两次模糊依次在两张纹理之间往返
  const auto readable = [&](GpuTexture &texture) {
    transition(
      cmd,
      texture,
      vk::AccessFlagBits::eColorAttachmentWrite,
      vk::AccessFlagBits::eShaderRead,
      vk::ImageLayout::eGeneral,
      vk::ImageLayout::eGeneral,
      vk::PipelineStageFlagBits::eColorAttachmentOutput,
      vk::PipelineStageFlagBits::eFragmentShader
    );
  };
  const auto writable = [&](GpuTexture &texture) {
    transition(
      cmd,
      texture,
      vk::AccessFlagBits::eShaderRead,
      vk::AccessFlagBits::eColorAttachmentWrite,
      vk::ImageLayout::eGeneral,
      vk::ImageLayout::eGeneral,
      vk::PipelineStageFlagBits::eFragmentShader,
      vk::PipelineStageFlagBits::eColorAttachmentOutput
    );
  };
  if (sigma < 0.25f) {
    readable(color);
    return;
  }

  const float standard_deviation = std::max(sigma, 0.5f);
  const float radius = std::min(kMaxBlurRadius, std::ceil(2.5f * standard_deviation));
  const vk::Viewport viewport {
    0.0f, 0.0f, static_cast<float>(slot.width), static_cast<float>(slot.height), 0.0f, 1.0f,
  };
  const vk::Rect2D scissor { { 0, 0 }, { slot.width, slot.height } };
  const auto run_pass =
    [&](
      const vk::DescriptorSet source,
      const vk::Framebuffer target,
      const float direction_x,
      const float direction_y
    ) {
      cmd.setViewport(0, 1, &viewport);
      cmd.setScissor(0, 1, &scissor);
      cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, blur_pipeline_);
      cmd.bindDescriptorSets(
        vk::PipelineBindPoint::eGraphics, blur_pipeline_layout_, 0, 1, &source, 0, nullptr
      );
      const BlurPushConstants constants {
        1.0f / static_cast<float>(slot.width),
        1.0f / static_cast<float>(slot.height),
        direction_x,
        direction_y,
        radius,
        standard_deviation,
        0.0f,
        0.0f,
      };
      cmd.pushConstants(
        blur_pipeline_layout_, vk::ShaderStageFlagBits::eFragment, 0, sizeof(constants), &constants
      );
      const vk::RenderPassBeginInfo begin_info {
        layer_pipelines_.render_pass_load, target, scissor, 0, nullptr,
      };
      cmd.beginRenderPass(begin_info, vk::SubpassContents::eInline);
      // 单个过大三角形覆盖整个视口，不绑定顶点缓冲
      ++counters_.draw_calls;
      ++counters_.texture_switches;
      ++counters_.blur_passes;
      cmd.draw(3, 1, 0, 0);
      cmd.endRenderPass();
    };

  readable(color);
  run_pass(color.descriptor, slot.temp.framebuffer, 1.0f, 0.0f);
  readable(temp);
  writable(color);
  run_pass(temp.descriptor, slot.color.framebuffer, 0.0f, 1.0f);
  readable(color);
}

void VulkanDeviceCore::record_draw_list(
  const vk::CommandBuffer cmd,
  const PipelineSet &pipelines,
  const vk::Framebuffer framebuffer,
  const vk::Extent2D extent,
  const DrawList &draw_list,
  FrameUploadRing &ring
) {
  ring.images.clear();
  counters_ = {};
  prune_image_textures();
  retire_unused_layers(ring);
  sync_glyph_atlas(cmd, ring.glyph_staging);

  // 命令引用缓冲后不能再扩容，提前统计未缓存的图片和图层合成实例。
  const auto batches = draw_list.batches();
  std::size_t upload_bytes = 0;
  std::size_t layer_count = 0;
  std::unordered_set<std::uint64_t> pending;
  for (const auto &batch : batches) {
    if (batch.kind == BatchKind::BeginLayer) {
      ++layer_count;
    }
    if (
      (batch.kind != BatchKind::QuadImage && batch.kind != BatchKind::QuadGradient) || !batch.image
    ) {
      continue;
    }
    const auto &image = batch.image;
    ring.images.push_back(image);
    if (images_.contains(image->id()) || !pending.insert(image->id()).second) {
      continue;
    }
    for (std::uint32_t level = 0; level < image->level_count(); ++level) {
      upload_bytes += image->level(level).size();
    }
  }
  ensure_mapped_buffer(
    ring.composite_buffer,
    layer_count * sizeof(QuadInstance),
    vk::BufferUsageFlagBits::eVertexBuffer
  );
  if (upload_bytes != 0) {
    counters_.upload_bytes += upload_bytes;
    ensure_mapped_buffer(ring.image_staging, upload_bytes, vk::BufferUsageFlagBits::eTransferSrc);
    std::size_t offset = 0;
    for (const auto &image : ring.images) {
      static_cast<void>(ensure_image_texture(image, cmd, ring, offset));
    }
  }

  const auto quads = draw_list.quads();
  counters_.quad_count = static_cast<std::uint32_t>(quads.size());
  counters_.mesh_vertices = static_cast<std::uint32_t>(draw_list.mesh_vertices().size());
  counters_.upload_bytes += quads.size_bytes() + draw_list.mesh_vertices().size_bytes();
  if (!quads.empty()) {
    ensure_mapped_buffer(
      ring.quad_buffer, quads.size_bytes(), vk::BufferUsageFlagBits::eVertexBuffer
    );
    std::memcpy(ring.quad_buffer.mapped, quads.data(), quads.size_bytes());
  }
  const auto mesh_vertices = draw_list.mesh_vertices();
  if (!mesh_vertices.empty()) {
    ensure_mapped_buffer(
      ring.mesh_buffer, mesh_vertices.size_bytes(), vk::BufferUsageFlagBits::eVertexBuffer
    );
    std::memcpy(ring.mesh_buffer.mapped, mesh_vertices.data(), mesh_vertices.size_bytes());
  }

  constexpr vk::DeviceSize kZeroOffset = 0; // 顶点缓冲从偏移 0 开始绑定
  Target main { framebuffer, &pipelines, extent.width, extent.height, 0.0f, 0.0f, 1.0f };
  Target current = main;
  vk::Pipeline bound_pipeline {};
  vk::DescriptorSet bound_set {};
  bool quad_constants_pushed = false; // 当前流程内是否已写入 Quad 管线的视口常量
  bool mesh_constants_pushed = false; // 当前流程内是否已写入 Mesh 管线的视口常量
  bool quad_buffer_bound = false;     // 当前流程内是否已绑定实例缓冲
  bool mesh_buffer_bound = false;     // 当前流程内是否已绑定三角形顶点缓冲
  std::vector<bool> layer_stack;      // 图层嵌套栈，为 true 表示真实离屏图层
  std::vector<Target> targets;        // 每个真实离屏图层打开之前的渲染目标
  std::vector<ActiveLayer> active;    // 已打开的真实离屏图层

  // 传 clear 为 true 时清屏，否则保留已画内容
  const auto begin_target = [&](const Target &target, const bool clear) {
    const vk::Viewport viewport {
      0.0f, 0.0f, static_cast<float>(target.width), static_cast<float>(target.height), 0.0f, 1.0f,
    };
    const vk::Rect2D scissor { { 0, 0 }, { target.width, target.height } };
    cmd.setViewport(0, 1, &viewport);
    cmd.setScissor(0, 1, &scissor);
    // 主目标按绘制列表的清屏色清屏；离屏图层清成透明，合成时才只在画过的地方盖住下面的内容
    const vk::ClearValue clear_value {
      target.framebuffer == main.framebuffer ? to_premul_clear_color(draw_list.clear_color()) :
                                               vk::ClearColorValue { 0.f, 0.f, 0.f, 0.f },
    };
    const vk::RenderPassBeginInfo begin_info {
      clear ? target.pipelines->render_pass : target.pipelines->render_pass_load,
      target.framebuffer,
      scissor,
      clear ? 1u : 0u,
      clear ? &clear_value : nullptr,
    };
    cmd.beginRenderPass(begin_info, vk::SubpassContents::eInline);
    // 新的渲染流程实例之后重新绑定全部管线资源
    bound_pipeline = nullptr;
    bound_set = nullptr;
    quad_constants_pushed = false;
    mesh_constants_pushed = false;
    quad_buffer_bound = false;
    mesh_buffer_bound = false;
  };
  const auto push_viewport = [&](const vk::PipelineLayout layout) {
    ViewportPushConstants constants;
    constants.scale_x = 2.0f / (static_cast<float>(current.width) * current.downscale);
    constants.scale_y = 2.0f / (static_cast<float>(current.height) * current.downscale);
    constants.offset_x = -1.0f - current.origin_x * constants.scale_x;
    constants.offset_y = -1.0f - current.origin_y * constants.scale_y;
    cmd.pushConstants(layout, vk::ShaderStageFlagBits::eVertex, 0, sizeof(constants), &constants);
  };

  // 每个图层的合成实例在帧内占用独立下标：缓冲是持久映射的，
  // 同一帧里后面的合成会先于 GPU 执行前面的绘制命令覆盖数据
  std::uint32_t composite_count = 0; // 本帧已写入的合成实例数量
  const auto composite_layer = [&](const ActiveLayer &layer) {
    const LayerSlot &slot = ring.layers[layer.slot_index];
    QuadInstance instance {};
    instance.bounds[0] = layer.bounds.left;
    instance.bounds[1] = layer.bounds.top;
    instance.bounds[2] = layer.bounds.right;
    instance.bounds[3] = layer.bounds.bottom;
    instance.clip_rect[0] = layer.clip.left;
    instance.clip_rect[1] = layer.clip.top;
    instance.clip_rect[2] = layer.clip.right;
    instance.clip_rect[3] = layer.clip.bottom;
    instance.uv_rect[2] = layer.uv_width;
    instance.uv_rect[3] = layer.uv_height;
    instance.color = with_alpha_f(colors::white, layer.alpha);
    instance.type_clip = pack_type_clip(PrimitiveType::Image, layer.clip_radius);
    instance.flags = layer.clip_flags;
    std::memcpy(
      static_cast<std::uint8_t *>(ring.composite_buffer.mapped)
        + static_cast<std::size_t>(composite_count) * sizeof(QuadInstance),
      &instance,
      sizeof(instance)
    );

    // 把图层当作一张预乘纹理，按整体不透明度合成回当前目标：主目标，或者嵌套时的外层图层。
    // 两者的帧缓冲格式未必相同，要用与当前渲染流程兼容的管线
    cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, current.pipelines->quad_pipeline);
    bound_pipeline = current.pipelines->quad_pipeline;
    const vk::DescriptorSet descriptor = slot.color.texture.descriptor;
    cmd.bindDescriptorSets(
      vk::PipelineBindPoint::eGraphics, quad_pipeline_layout_, 0, 1, &descriptor, 0, nullptr
    );
    bound_set = descriptor;
    cmd.bindVertexBuffers(0, 1, &ring.composite_buffer.buffer, &kZeroOffset);
    ++counters_.draw_calls;
    ++counters_.texture_switches;
    counters_.upload_bytes += sizeof(QuadInstance);
    cmd.draw(4, 1, 0, composite_count);
    ++composite_count;
    // 顶点绑定被换成合成用的实例缓冲，后续绘制前需要重新绑定各自的顶点缓冲
    quad_buffer_bound = false;
    mesh_buffer_bound = false;
  };

  begin_target(current, true);

  for (std::size_t index = 0; index < batches.size(); ++index) {
    const auto &batch = batches[index];
    switch (batch.kind) {
      case BatchKind::QuadScene: break; // Vulkan 暂不提供三维场景能力，保留原 UI。
      case BatchKind::BeginLayer: {
        const Rect target_rect =
          Rect::make_wh(static_cast<float>(extent.width), static_cast<float>(extent.height));
        const Rect bounds = batch.bounds.intersect(target_rect);
        // 没有任何绘制的图层、超出嵌套深度或范围完全在目标外的图层直接跳过
        const bool real = layer_stack.size() < kMaxLayerDepth && !bounds.is_empty()
                          && !is_empty_layer(batches, index);
        layer_stack.push_back(real);
        if (!real) {
          break;
        }
        cmd.endRenderPass();
        // 记下这一层打开之前的目标，结束时合成回它，嵌套的图层才能逐层回到外层
        targets.push_back(current);
        // 模糊图层按模糊半径降低分辨率，纯透明度图层保持原分辨率
        float downscale = 1.0f;
        while (downscale < 8.0f && batch.sigma / downscale > kMaxBlurSigma) {
          downscale *= 2.0f;
        }
        const std::uint32_t width =
          std::max(1u, static_cast<std::uint32_t>(std::ceil(bounds.width() / downscale)));
        const std::uint32_t height =
          std::max(1u, static_cast<std::uint32_t>(std::ceil(bounds.height() / downscale)));
        // 引用在追加其他图层后可能失效，这里只保留下标并立即取出需要的数据
        LayerSlot &slot = acquire_layer_slot(ring, width, height, cmd);
        ++counters_.layer_count;
        counters_.layer_pixels += static_cast<std::uint64_t>(width) * height;
        slot.active = true;
        active.push_back(
          ActiveLayer {
            .slot_index = static_cast<std::size_t>(&slot - ring.layers.data()),
            .bounds = bounds,
            .clip = batch.clip.intersect(target_rect),
            .sigma = batch.sigma,
            .alpha = batch.alpha,
            .clip_radius = batch.clip_radius,
            .clip_flags = batch.clip_flags,
            .uv_width = static_cast<float>(width) / static_cast<float>(slot.width),
            .uv_height = static_cast<float>(height) / static_cast<float>(slot.height),
            .width = width,
            .height = height,
          }
        );
        current = Target {
          slot.color.framebuffer,
          &layer_pipelines_,
          width,
          height,
          bounds.left,
          bounds.top,
          downscale,
        };
        begin_target(current, true);
        break;
      }
      case BatchKind::EndLayer: {
        if (layer_stack.empty()) {
          break;
        }
        const bool real = layer_stack.back();
        layer_stack.pop_back();
        if (real) {
          ActiveLayer layer = active.back();
          active.pop_back();
          LayerSlot &slot = ring.layers[layer.slot_index];
          slot.active = false;
          cmd.endRenderPass();
          // 图层纹理上的模糊半径按降采样比例换算
          record_blur(
            cmd,
            slot,
            layer.sigma * static_cast<float>(layer.width) / std::max(layer.bounds.width(), 1.0f)
          );
          // 回到打开这一层时的目标：外层图层，或者主目标
          current = targets.back();
          targets.pop_back();
          begin_target(current, false);
          push_viewport(quad_pipeline_layout_);
          quad_constants_pushed = true;

          composite_layer(layer);
          // 顶点绑定被换成合成用的单个实例，后续绘制前需要重新绑定实例缓冲
          quad_buffer_bound = false;
        }
        break;
      }
      case BatchKind::Mesh: {
        if (batch.count == 0) {
          break;
        }
        if (bound_pipeline != current.pipelines->mesh_pipeline) {
          cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, current.pipelines->mesh_pipeline);
          bound_pipeline = current.pipelines->mesh_pipeline;
        }
        if (!mesh_constants_pushed) {
          push_viewport(mesh_pipeline_layout_);
          mesh_constants_pushed = true;
        }
        if (!mesh_buffer_bound) {
          cmd.bindVertexBuffers(0, 1, &ring.mesh_buffer.buffer, &kZeroOffset);
          mesh_buffer_bound = true;
          // 两条管线共用顶点绑定点 0，换成网格顶点后四边形实例需要重新绑定
          quad_buffer_bound = false;
        }
        ++counters_.draw_calls;
        cmd.draw(batch.count, 1, batch.first, 0);
        break;
      }
      default: {
        if (batch.count == 0) {
          break;
        }
        if (bound_pipeline != current.pipelines->quad_pipeline) {
          cmd.bindPipeline(vk::PipelineBindPoint::eGraphics, current.pipelines->quad_pipeline);
          bound_pipeline = current.pipelines->quad_pipeline;
        }
        if (!quad_constants_pushed) {
          push_viewport(quad_pipeline_layout_);
          quad_constants_pushed = true;
        }
        if (!quad_buffer_bound) {
          cmd.bindVertexBuffers(0, 1, &ring.quad_buffer.buffer, &kZeroOffset);
          quad_buffer_bound = true;
          mesh_buffer_bound = false;
        }
        const vk::DescriptorSet target_set =
          ((batch.kind == BatchKind::QuadImage || batch.kind == BatchKind::QuadGradient)
           && batch.image) ?
            images_.at(batch.image->id()).descriptor :
            atlas_texture_.descriptor;
        if (bound_set != target_set) {
          ++counters_.texture_switches;
          cmd.bindDescriptorSets(
            vk::PipelineBindPoint::eGraphics, quad_pipeline_layout_, 0, 1, &target_set, 0, nullptr
          );
          bound_set = target_set;
        }
        // 每次 DrawCall 以 4 顶点 TriangleStrip 实例化绘制整批图元
        ++counters_.draw_calls;
        cmd.draw(4, batch.count, 0, batch.first);
        break;
      }
    }
  }

  // 未闭合的图层在帧末尾统一合成
  while (!active.empty()) {
    ActiveLayer layer = active.back();
    active.pop_back();
    LayerSlot &slot = ring.layers[layer.slot_index];
    slot.active = false;
    cmd.endRenderPass();
    record_blur(cmd, slot, 0.0f);
    current = targets.back();
    targets.pop_back();
    begin_target(current, false);
    push_viewport(quad_pipeline_layout_);
    quad_constants_pushed = true;
    composite_layer(layer);
  }
  cmd.endRenderPass();
  finish_layers(ring);
}

void VulkanDeviceCore::wait_idle() const noexcept {
  if (ctx_ != nullptr && ctx_->logic_device) {
    void(ctx_->logic_device.waitIdle());
  }
}

} // namespace yuri::graphics::rhi::vulkan
