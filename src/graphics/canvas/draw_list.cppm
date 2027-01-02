//
// 零分配复用的 2D 绘制命令列表（64 字节单缓存行实例布局，Vulkan 与 DX11 共享完全一致的契约）
//

export module yuri.graphics.canvas:draw_list;

import yuri.graphics.types;
import yuri.graphics.scene;
import std;

export namespace yuri::graphics {

/** 实例化 2D 图元类型枚举（与着色器 v_type 数值严格对应）。 */
enum class PrimitiveType : std::uint32_t {
  FilledRect = 0,     // 实心矩形 / 圆角矩形
  StrokedRect = 1,    // 描边矩形 / 圆角边框
  Glyph = 2,          // R8 字形图集文本
  Image = 3,          // 预乘 RGBA8 纹理图片
  Circle = 4,         // 实心或描边圆
  Line = 5,           // 圆头抗锯齿线段
  RotatedRect = 6,    // 旋转的实心或描边圆角矩形
  Ellipse = 7,        // 实心或描边椭圆
  LinearGradient = 8, // 任意仿射变换的线性渐变圆角矩形（纹理为色标查找表）
  RadialImage = 9,    // 圆形图片遮罩，支持保留圆内或圆外
};

/** 将像素浮点半径/线宽量化为 12.4 定点 16 位无符号整数（支持 0~4095.9375 px）。 */
constexpr std::uint32_t pack_fixed16(const float pixels) noexcept {
  if (pixels <= 0.0f) {
    return 0u;
  }
  const float scaled = pixels * 16.0f + 0.5f;
  return scaled >= 65535.0f ? 65535u : static_cast<std::uint32_t>(scaled);
}

/**
 * 打包两个 12.4 定点参数到单个 32 位整数。
 * @param radius 圆角半径（像素），占低 16 位
 * @param stroke_width 描边宽度（像素），占高 16 位
 */
constexpr std::uint32_t pack_radius_stroke(const float radius, const float stroke_width) noexcept {
  return pack_fixed16(radius) | (pack_fixed16(stroke_width) << 16u);
}

/**
 * 打包图元类型（低 8 位）与圆角裁剪半径（高 16 位）。
 * @param type 图元类型
 * @param clip_radius 圆角裁剪半径（像素）
 */
constexpr std::uint32_t pack_type_clip(const PrimitiveType type, const float clip_radius) noexcept {
  return static_cast<std::uint32_t>(type) | (pack_fixed16(clip_radius) << 16u);
}

/** 四角圆角裁剪半径，顺序为左上、右上、右下、左下。 */
using ClipCornerRadii = std::array<float, 4>;

/**
 * 打包非均匀的圆角裁剪半径：四角相等时返回 0，着色器直接使用最大半径。
 * 否则以最大半径对应的 12.4 定点值为基准，把其余圆角按比例量化为每角 8 位。
 * @param radii 四角圆角半径（像素）
 * @param max_radius 四角中的最大半径（像素）
 * @return 每角 8 位的相对半径标志
 */
constexpr std::uint32_t
pack_clip_corner_radii(const ClipCornerRadii &radii, const float max_radius) noexcept {
  if (max_radius <= 0.0f) {
    return 0u;
  }
  bool uniform = true;
  for (const float radius : radii) {
    if (std::abs(radius - max_radius) > 1.0e-4f) {
      uniform = false;
      break;
    }
  }
  if (uniform) {
    return 0u;
  }
  std::uint32_t flags = 0u;
  for (std::size_t index = 0; index < radii.size(); ++index) {
    const float ratio = std::clamp(radii[index] / max_radius, 0.0f, 1.0f);
    const auto byte = static_cast<std::uint32_t>(ratio * 255.0f + 0.5f);
    flags |= byte << (index * 8u);
  }
  return flags;
}

/**
 * GPU 实例化 2D 图元结构（精确 64 字节 = 1 个 CPU 缓存行 = 4 个 vec4）。
 * 与 Vulkan VK_VERTEX_INPUT_RATE_INSTANCE 和 DX11 D3D11_INPUT_PER_INSTANCE_DATA 完全对应。
 * 旋转矩形与椭圆复用同一布局：bounds 存放 (中心 x, 中心 y, 半宽, 半高)，uv_rect 存放局部坐标轴。
 */
struct alignas(16) QuadInstance {
  float bounds[4] {};      // location 0: (x0, y0, x1, y1) 像素空间逻辑包围盒
  float clip_rect[4] {};   // location 1: (cx0, cy0, cx1, cy1) 像素空间裁剪矩形
  float uv_rect[4] {};     // location 2: (u0, v0, u1, v1) 纹理坐标或线段端点 (ax, ay, bx, by)
  std::uint32_t color = 0; // location 3.x: 打包 0xAARRGGBB 颜色
  std::uint32_t radius_stroke = 0; // location 3.y: low16=radius*16, high16=stroke_width*16
  std::uint32_t type_clip = 0;     // location 3.z: low8=PrimitiveType, high16=clip_radius*16
  std::uint32_t flags = 0;         // location 3.w: 非均匀圆角裁剪的四角相对半径
};

static_assert(sizeof(QuadInstance) == 64, "QuadInstance 必须精确为 64 字节以对齐单缓存行");

/**
 * 填充三角形顶点（精确 48 字节）。
 * edge 为本顶点处各条轮廓边距函数的取值，片元着色器据此做解析抗锯齿。
 */
struct PathVertex {
  float x = 0.0f;          // location 0.x: 像素 X 坐标
  float y = 0.0f;          // location 0.y: 像素 Y 坐标
  std::uint32_t color = 0; // location 1: 打包 0xAARRGGBB 颜色
  float clip_rect[4] {};   // location 2: 像素空间裁剪矩形
  float edge[5] {};        // location 3、4: 各条轮廓边的边距函数在本顶点的取值
};

static_assert(sizeof(PathVertex) == 48, "PathVertex 必须精确为 48 字节以匹配 GPU 管线步长");

/** 绘制批次类型。 */
enum class BatchKind : std::uint8_t {
  QuadAtlas,    // SDF 形状与 R8 字形图集（默认单次合批）
  QuadScene,    // 在当前设备预先渲染的三维场景，按原提交顺序采样
  QuadImage,    // 绑定指定 RGBA8 纹理图片的批次
  QuadGradient, // 绑定线性渐变色标查找表的实例批次
  Mesh,         // 抗锯齿填充三角形网格
  BeginLayer,   // 开始离屏图层，其后的内容先绘制到图层纹理
  EndLayer,     // 结束离屏图层，按透明度与模糊参数合成到当前目标
  Erase,        // 擦除：把已绘制的像素连同 alpha 清零，半透明窗口在此露出下层合成内容
};

/** 单个 GPU 绘制批次，按提交顺序保持严格的画家顺序（Painter's Order）。 */
struct DrawBatch {
  BatchKind kind = BatchKind::QuadAtlas; // 批次管线与纹理类型
  std::uint32_t first = 0;               // 在对应缓冲中的起始索引（实例偏移或顶点偏移）
  std::uint32_t count = 0;               // 实例数量或顶点数量
  Rect bounds {};                        // 图层范围（设备像素），仅 BeginLayer 使用
  Rect clip {};                          // 图层合成时的裁剪矩形（设备像素），仅 BeginLayer 使用
  float sigma = 0.0f;                    // 图层高斯模糊半径（像素），0 表示不模糊
  float alpha = 1.0f;                    // 图层整体不透明度
  float clip_radius = 0.0f;              // 图层合成时的最大圆角裁剪半径（像素）
  std::uint32_t clip_flags = 0;          // 图层合成时的四角相对圆角半径
  scene::FramePtr scene_frame {};
  ImagePtr image {}; // QuadImage 批次引用的图片对象
};

/** 每帧复用的 2D 绘制列表：只重置长度、不释放内存，消除热路径堆分配。 */
class DrawList final {
public:
  DrawList() {
    quads_.reserve(2048);
    batches_.reserve(32);
    mesh_vertices_.reserve(1024);
  }

  /** 清空本帧数据并保留已分配容量。 */
  void reset(const float width, const float height) noexcept {
    viewport_width_ = width;
    viewport_height_ = height;
    clear_color_ = colors::transparent;
    has_clear_ = false;
    quads_.clear();
    mesh_vertices_.clear();
    batches_.clear();
  }

  /** 设置清屏颜色。 */
  void set_clear_color(const Color color) noexcept {
    clear_color_ = color;
    has_clear_ = true;
  }

  /** 获取清屏颜色。 */
  [[nodiscard]] Color clear_color() const noexcept {
    return clear_color_;
  }

  /** 是否显式调用过 clear。 */
  [[nodiscard]] bool has_clear() const noexcept {
    return has_clear_;
  }

  /** 目标视口宽度。 */
  [[nodiscard]] float viewport_width() const noexcept {
    return viewport_width_;
  }

  /** 目标视口高度。 */
  [[nodiscard]] float viewport_height() const noexcept {
    return viewport_height_;
  }

  /**
   * 追加一个 SDF 形状或字形图集实例，自动与末尾同类批次合并。
   * @param quad 实例化图元数据
   */
  inline void push_quad(const QuadInstance &quad) {
    QuadInstance *const out = allocate_atlas_quads(1);
    *out = quad;
  }

  /**
   * 预留连续图集/形状实例空间并返回可写首地址，供批量热循环直接写入。
   * @param count 准备写入的实例数量
   * @return 连续 QuadInstance 写入指针，数量为零时为空指针
   */
  [[nodiscard]] QuadInstance *allocate_atlas_quads(const std::uint32_t count) {
    if (count == 0) {
      return nullptr;
    }
    const auto first = static_cast<std::uint32_t>(quads_.size());
    quads_.resize(first + count);
    if (!batches_.empty() && batches_.back().kind == BatchKind::QuadAtlas) {
      batches_.back().count += count;
    } else {
      batches_.push_back(
        DrawBatch { .kind = BatchKind::QuadAtlas, .first = first, .count = count }
      );
    }
    return quads_.data() + first;
  }

  /**
   * 追加一个图片纹理实例，相邻引用同一张图片时自动合并批次。
   * @param quad 图片实例数据
   * @param image 图片资源指针
   */
  void push_image_quad(const QuadInstance &quad, const ImagePtr &image) {
    const auto index = static_cast<std::uint32_t>(quads_.size());
    quads_.push_back(quad);
    if (
      !batches_.empty() && batches_.back().kind == BatchKind::QuadImage && batches_.back().image
      && image && batches_.back().image->id() == image->id()
    ) {
      ++batches_.back().count;
    } else {
      batches_.push_back(
        DrawBatch { .kind = BatchKind::QuadImage, .first = index, .count = 1, .image = image }
      );
    }
  }

  /**
   * 追加一个擦除图元，与末尾同类批次合并。覆盖到的像素被清为全透明，颜色字段不参与计算。
   * @param quad 图元数据
   */
  void push_erase_quad(const QuadInstance &quad) {
    const auto index = static_cast<std::uint32_t>(quads_.size());
    quads_.push_back(quad);
    if (!batches_.empty() && batches_.back().kind == BatchKind::Erase) {
      ++batches_.back().count;
    } else {
      batches_.push_back(DrawBatch { .kind = BatchKind::Erase, .first = index, .count = 1 });
    }
  }

  /**
   * 追加一个线性渐变实例，相邻引用同一张色标查找表时自动合并批次。
   * @param quad 渐变实例数据
   * @param lut 色标查找表图像（预乘 RGBA8）
   */
  void push_gradient_quad(const QuadInstance &quad, const ImagePtr &lut) {
    const auto index = static_cast<std::uint32_t>(quads_.size());
    quads_.push_back(quad);
    if (
      !batches_.empty() && batches_.back().kind == BatchKind::QuadGradient && batches_.back().image
      && lut && batches_.back().image->id() == lut->id()
    ) {
      ++batches_.back().count;
    } else {
      batches_.push_back(
        DrawBatch { .kind = BatchKind::QuadGradient, .first = index, .count = 1, .image = lut }
      );
    }
  }

  void push_scene_quad(const QuadInstance &quad, const scene::FramePtr &frame, Rect mapped) {
    const auto index = static_cast<std::uint32_t>(quads_.size());
    quads_.push_back(quad);
    batches_.push_back(
      { .kind = BatchKind::QuadScene,
        .first = index,
        .count = 1,
        .bounds = mapped,
        .scene_frame = frame }
    );
  }

  /**
   * 追加一组抗锯齿填充三角形顶点，数量应为 3 的倍数。
   * @param vertices 顶点列表
   */
  void push_triangles(const std::span<const PathVertex> vertices) {
    append_triangles(vertices);
  }

  /** 将惰性变换的顶点流直接写入当前批次。 */
  template <std::ranges::sized_range R>
    requires std::same_as<std::ranges::range_value_t<R>, PathVertex>
  void append_triangles(R &&vertices) {
    auto output = allocate_triangles(std::ranges::size(vertices));
    std::ranges::copy(vertices, output.begin());
  }

  /**
   * 让路径和 SVG 直接写入当前帧，省去临时顶点数组和整段复制。
   * @param size 三角形顶点数
   * @return 本次追加的可写区间，下次追加前完成写入
   */
  [[nodiscard]] std::span<PathVertex> allocate_triangles(const std::size_t size) {
    if (size == 0) {
      return {};
    }
    const auto first = static_cast<std::uint32_t>(mesh_vertices_.size());
    mesh_vertices_.resize(mesh_vertices_.size() + size);
    const auto count = static_cast<std::uint32_t>(size);
    if (!batches_.empty() && batches_.back().kind == BatchKind::Mesh) {
      batches_.back().count += count;
    } else {
      batches_.push_back(DrawBatch { .kind = BatchKind::Mesh, .first = first, .count = count });
    }
    return std::span(mesh_vertices_).last(size);
  }

  /**
   * 开始一个离屏图层：后续绘制先进入图层纹理，直到对应的结束批次。
   * @param bounds 图层范围（设备像素）
   * @param clip 图层合成时的裁剪矩形（设备像素）
   * @param sigma 高斯模糊半径（像素），0 表示不模糊
   * @param alpha 图层整体不透明度
   * @param clip_radius 图层合成时的最大圆角裁剪半径（像素）
   * @param clip_flags 图层合成时的四角相对圆角半径
   */
  void push_begin_layer(
    const Rect &bounds,
    const Rect &clip,
    const float sigma,
    const float alpha,
    const float clip_radius,
    const std::uint32_t clip_flags
  ) {
    batches_.push_back(
      DrawBatch {
        .kind = BatchKind::BeginLayer,
        .bounds = bounds,
        .clip = clip,
        .sigma = sigma,
        .alpha = alpha,
        .clip_radius = clip_radius,
        .clip_flags = clip_flags,
      }
    );
  }

  /** 结束最近开始的离屏图层。 */
  void push_end_layer(const bool first_layer = false) {
    // 在不透明实色窗口上，整页先绘制再覆盖 1-alpha 的底色，与独立图层淡入等价。
    // 前面有内容、局部裁剪、模糊、擦除或透明窗口时保留原合成路径。
    if (first_layer && has_clear_ && color_alpha(clear_color_) == 255u && !batches_.empty()) {
      const auto &layer = batches_.front();
      const auto &b = layer.bounds;
      if (
        layer.kind == BatchKind::BeginLayer && layer.sigma == 0.f && layer.clip_radius == 0.f
        && b.left == 0.f && b.top == 0.f && b.right == viewport_width_
        && b.bottom == viewport_height_ && layer.clip == b
        && !std::ranges::contains(batches_, BatchKind::Erase, &DrawBatch::kind)
      ) {
        const auto color = with_alpha_f(clear_color_, 1.f - layer.alpha);
        batches_.erase(batches_.begin());
        if (!batches_.empty() && color_alpha(color)) {
          push_quad(
            QuadInstance { .bounds = { -1.f, -1.f, viewport_width_ + 1.f, viewport_height_ + 1.f },
                           .clip_rect = { 0.f, 0.f, viewport_width_, viewport_height_ },
                           .color = color,
                           .type_clip = pack_type_clip(PrimitiveType::FilledRect, 0.f) }
          );
        }
        return;
      }
    }
    batches_.push_back(DrawBatch { .kind = BatchKind::EndLayer });
  }

  /** 只读访问全部实例数据。 */
  [[nodiscard]] std::span<const QuadInstance> quads() const noexcept {
    return quads_;
  }

  /** 只读访问全部三角形顶点。 */
  [[nodiscard]] std::span<const PathVertex> mesh_vertices() const noexcept {
    return mesh_vertices_;
  }

  /** 只读访问全部绘制批次。 */
  [[nodiscard]] std::span<const DrawBatch> batches() const noexcept {
    return batches_;
  }

private:
  float viewport_width_ = 0.0f;           // 目标视口宽度
  float viewport_height_ = 0.0f;          // 目标视口高度
  Color clear_color_ = colors::white;     // 清屏颜色
  bool has_clear_ = false;                // 是否已设置清屏色
  std::vector<QuadInstance> quads_;       // 实例化图元数组
  std::vector<PathVertex> mesh_vertices_; // 填充三角形顶点数组
  std::vector<DrawBatch> batches_;        // 顺序绘制批次数组
};

} // namespace yuri::graphics
