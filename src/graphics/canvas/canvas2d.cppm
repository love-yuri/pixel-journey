//
// 面向 UI 控件的 2D 绘图画布（维护变换、裁剪、透明度与图层栈，将绘制编译至 DrawList）
//

export module yuri.graphics.canvas:canvas;

import :draw_list;
import yuri.graphics.scene;
import yuri.graphics.types;
import yuri.graphics.text;
import yuri.graphics.geometry;
import yuri.graphics.svg;
import std;

namespace yuri::graphics {

// 曲线展平、描边展开与三角化
using namespace geometry;

} // namespace yuri::graphics

namespace yuri::graphics {

/** 按累计图层不透明度缩放颜色 Alpha。 */
constexpr Color apply_layer_opacity(const Color color, const float opacity) noexcept {
  if (opacity >= 0.9999f) {
    return color;
  }
  const auto alpha = static_cast<float>(color_alpha(color)) * std::clamp(opacity, 0.0f, 1.0f);
  return with_alpha(color, static_cast<Channel>(alpha + 0.5f));
}

} // namespace yuri::graphics

export namespace yuri::graphics {

/**
 * 控件持有的路径网格。颜色、透明度、裁剪和平移可变，不重复细分曲线。
 * 缩放、旋转、描边参数或路径变化时自动重建，不使用全局缓存。
 */
class CachedPath {
public:
  CachedPath() = default;

  explicit CachedPath(Path path) : path_(std::move(path)) {
  }

  /** 更换几何，下一次绘制时再按当前 DPI 生成网格。 */
  void reset(Path path) {
    path_ = std::move(path);
    key_.reset();
  }

private:
  friend class Canvas;

  struct Key {
    float sx, sy, kx, ky, width; // 变换的线性部分与描边宽度
    StrokeCap cap;
    StrokeJoin join;
    bool operator==(const Key &) const = default;
  };

  Path path_;
  std::optional<Key> key_;
  std::vector<geometry::FillVertex> vertices_;
};

/** 2D 矢量与文本绘图画布，后端无关，所有绘制均录制至 DrawList。 */
class Canvas final {
public:
  /** 构造空画布，使用前需调用 begin 绑定目标尺寸。 */
  Canvas();

  /**
   * 开始新一帧录制，清空上一帧绘制列表并初始化状态栈。
   * @param width 目标画布宽度（像素）
   * @param height 目标画布高度（像素）
   */
  void begin(float width, float height);

  /** 访问本帧录制完成的绘制列表。 */
  [[nodiscard]] const DrawList &draw_list() const noexcept {
    return draw_list_;
  }

  /** 访问可写绘制列表。 */
  [[nodiscard]] DrawList &draw_list() noexcept {
    return draw_list_;
  }

  /** 清空整个画布为指定颜色。 */
  void clear(Color color) noexcept;

  /** 保存当前变换、裁剪与透明度状态，返回保存前栈深度。 */
  int save();

  /** 弹出最近一次 save 保存的状态，自动闭合其间打开的图层。 */
  void restore();

  /** 恢复到指定的保存深度。 */
  void restore_to_count(int save_count);

  /**
   * 开启不透明度图层，图层内的内容作为整体按指定透明度合成。
   * 透明度接近 1 时退化为普通的 save。
   * @param alpha 图层整体不透明度
   * @return 保存前栈深度
   */
  int save_layer_alpha(float alpha);

  /**
   * 只在指定范围合成透明图层，调用方须计入阴影和动画溢出。
   * @param bounds 当前坐标系中的绘制范围
   * @param alpha 图层整体不透明度
   */
  int save_layer_alpha(const Rect &bounds, float alpha);

  /**
   * 开启图层：图层内容先绘制到离屏纹理，按画笔的不透明度与模糊半径合成到当前目标。
   * 不带透明度与模糊时退化为普通的 save。
   * @param bounds 可选图层范围，超出部分的内容被裁掉
   * @param paint 可选图层画笔，使用其透明度与 blur_sigma
   * @return 保存前栈深度
   */
  int save_layer(const Rect *bounds, const Paint *paint);

  /** 在当前局部坐标系下平移。 */
  void translate(float dx, float dy) noexcept;

  /** 在当前局部坐标系下缩放。 */
  void scale(float sx, float sy) noexcept;

  /**
   * 在当前局部坐标系下绕原点旋转，正角度在屏幕坐标中为顺时针。
   * @param degrees 旋转角度
   */
  void rotate(float degrees) noexcept;

  /**
   * 右乘一个矩阵。
   * @param matrix 右乘的矩阵
   */
  void concat(const Matrix &matrix) noexcept;

  /** 获取当前局部坐标到设备像素坐标的 2D 仿射矩阵。 */
  [[nodiscard]] inline const Matrix &total_matrix() const noexcept {
    return current_.matrix;
  }

  /** 与当前裁剪矩形求交。 */
  void clip_rect(const Rect &rect) noexcept;

  /** 使用圆角矩形裁剪后续绘制内容，与已有裁剪区域求交并按角保留圆角。 */
  void clip_rrect(const RRect &rrect) noexcept;

  /** 绘制矩形（填充或描边）。 */
  void draw_rect(const Rect &rect, const Paint &paint);

  /** 绘制圆角矩形（填充或描边）。 */
  void draw_round_rect(const Rect &rect, float rx, float ry, const Paint &paint);

  /**
   * 把一块圆角矩形内的已绘制像素清为全透明；窗口半透明时在此露出下层合成内容。
   * 只支持轴对齐变换；不透明窗口的后端按普通填充处理。
   * @param rect 逻辑坐标下的矩形
   * @param radius 圆角半径（逻辑像素）
   */
  void erase_round_rect(const Rect &rect, float radius);

  /** 绘制圆形（填充或描边）。 */
  void draw_circle(float cx, float cy, float radius, const Paint &paint);

  /**
   * 绘制外接矩形确定的椭圆（填充或描边）。
   * @param rect 椭圆的外接矩形
   * @param paint 画笔
   */
  void draw_oval(const Rect &rect, const Paint &paint);

  /** 绘制抗锯齿线段。 */
  void draw_line(float x0, float y0, float x1, float y1, const Paint &paint);

  /**
   * 绘制路径：填充时把各子路径当作闭合多边形，描边时按画笔的端点与拐角样式展开。
   * 路径与三角形网格不支持圆角裁剪，裁剪取当前裁剪矩形。
   * @param path 路径
   * @param paint 画笔
   */
  void draw_path(const Path &path, const Paint &paint);

  /** 重用控件持有的几何网格。一个缓存只在同一绘制线程使用。 */
  void draw_path(CachedPath &path, const Paint &paint);

  /**
   * 在指定基线原点绘制预烘焙文本块，画笔为描边样式时沿字形轮廓描边。
   * @param blob 文本块
   * @param x 基线原点横坐标
   * @param y 基线原点纵坐标
   * @param paint 画笔
   */
  void draw_text_blob(const TextBlobPtr &blob, float x, float y, const Paint &paint);

  /**
   * 绘制线性渐变圆角矩形，支持任意仿射变换；色标由 GPU 根据查找表插值。
   * @param rect 本地坐标矩形
   * @param rx 水平圆角半径
   * @param ry 垂直圆角半径
   * @param angle_degrees CSS 角度，0 朝上、90 朝右
   * @param stops 色标列表
   * @param opacity 整体不透明度
   */
  void draw_linear_gradient(
    const Rect &rect,
    float rx,
    float ry,
    float angle_degrees,
    std::span<const GradientStop> stops,
    float opacity = 1.0f
  );

  /** 在 UI 中绘制独立的 GPU 三维目标，尺寸取映射到设备像素后的矩形。 */
  void draw_scene(const scene::FramePtr &frame, const Rect &dst, float opacity = 1.f);

  /** 在目标矩形绘制栅格图像。 */
  void draw_image_rect(const ImagePtr &image, const Rect &dst, float opacity = 1.0f);

  /** 在现有裁剪范围内保留圆内或圆外的图片，圆心和半径均使用画布坐标。 */
  void draw_radial_image(
    const ImagePtr &image,
    const Rect &dst,
    Point center,
    float radius,
    bool outside = false
  );

  /**
   * 在目标矩形绘制带色调的栅格图像。
   * @param image 图像
   * @param dst 本地坐标目标矩形
   * @param tint 直接 Alpha 色调，白色表示保持原色
   * @param opacity 额外不透明度
   */
  void draw_image_rect(const ImagePtr &image, const Rect &dst, Color tint, float opacity);

  /** 以归一化的源纹理区域绘制一个切片。相邻同图切片由 DrawList 合为一个批次。 */
  void draw_image_uv(
    const ImagePtr &image,
    const Rect &uv,
    const Rect &dst,
    Color tint,
    float opacity = 1.f
  );

  /**
   * 用独立的圆角矩形遮罩绘制图像。矩形视口内只提交一个纹理实例，
   * 遮罩可越过视口边界，适用于圆形揭示与窗口转场。
   */
  void
  draw_masked_image(const ImagePtr &image, const Rect &dst, const RRect &mask, float opacity = 1.f);

  /**
   * 把 SVG 文档等比缩放并居中绘制到目标矩形，目标矩形没有有效尺寸时按原始尺寸绘制。
   * @param document SVG 文档
   * @param dst 目标矩形
   * @param current_color 替换文档中 currentColor 的颜色
   * @param opacity 整体不透明度
   */
  void draw_svg(
    const svg::SvgDocument &document,
    const Rect &dst,
    Color current_color = colors::black,
    float opacity = 1.0f
  );

private:
  /** 画布状态栈帧。 */
  struct State {
    Matrix matrix = Matrix::identity(); // 局部到设备像素变换矩阵
    Rect clip_rect {};                  // 设备像素空间裁剪矩形
    ClipCornerRadii clip_radii {};      // 设备像素空间四角圆角裁剪半径（0 表示直角）
    float opacity = 1.0f;               // 累计图层不透明度
    bool layer_open = false;            // 本层是否打开了需要合成回去的离屏图层
    bool first_layer = false;           // 图层之前只有窗口清屏色
  };

  /** 写入一个图元实例的公共裁剪信息。 */
  void fill_clip(QuadInstance &quad) const noexcept;

  /** 当前四角裁剪半径中的最大值。 */
  [[nodiscard]] float max_clip_radius() const noexcept {
    return std::ranges::max(current_.clip_radii);
  }

  /**
   * 写入一个旋转矩形或椭圆实例：bounds 存中心与半轴，uv 存由当前矩阵得到的局部坐标轴。
   * @param color 颜色
   * @param cx 中心横坐标（设备像素）
   * @param cy 中心纵坐标（设备像素）
   * @param ex 沿局部 x 轴的半长（像素）
   * @param ey 沿局部 y 轴的半长（像素）
   * @param radius 圆角半径（像素），椭圆传 0
   * @param stroke 描边宽度（像素），填充传 0
   * @param type 图元类型，取 RotatedRect 或 Ellipse
   */
  void push_rotated(
    Color color,
    float cx,
    float cy,
    float ex,
    float ey,
    float radius,
    float stroke,
    PrimitiveType type
  );

  /** 把带抗锯齿边距的三角形写入绘制列表。 */
  void push_fill_triangles(
    const std::span<const FillVertex> vertices,
    float dx = 0.f,
    float dy = 0.f,
    std::optional<Color> tint = {}
  );

  /** 曲线展平、描边与三角化共用一条路径，缓存与直接绘制使用同一套边缘覆盖率。 */
  void build_path_mesh(
    const Path &path,
    const Paint &paint,
    Color color,
    const Matrix &m,
    std::vector<FillVertex> &out
  );

  /** 当前的等比缩放因子。 */
  [[nodiscard]] float current_scale() const noexcept {
    return current_.matrix.uniform_scale();
  }

  DrawList draw_list_;                // 本帧绘制命令列表
  State current_ {};                  // 当前激活状态
  std::vector<State> state_stack_;    // 保存的状态栈
  std::vector<Contour> tmp_contours_; // 复用的路径展平缓冲
  std::vector<Contour> tmp_outlines_; // 复用的描边展开缓冲
  std::vector<FillVertex> tmp_fill_;  // 复用的三角化缓冲
};

} // namespace yuri::graphics

namespace yuri::graphics {

/** 将直通 Alpha 的 ARGB 颜色转为预乘浮点分量。 */
std::array<float, 4> premult_components(const Color color) noexcept {
  const float a = static_cast<float>(color_alpha(color)) / 255.0f;
  return {
    static_cast<float>(color_red(color)) / 255.0f * a,
    static_cast<float>(color_green(color)) / 255.0f * a,
    static_cast<float>(color_blue(color)) / 255.0f * a,
    a,
  };
}

/** 生成或取得线性渐变的 256x1 预乘 RGBA 色标查找表。 */
ImagePtr gradient_lut_image(const std::span<const GradientStop> stops) {
  if (stops.empty()) {
    return nullptr;
  }

  std::uint64_t hash = 1469598103934665603ull;
  const auto mix = [&hash](const std::uint64_t value) {
    hash ^= value;
    hash *= 1099511628211ull;
  };
  for (const auto &stop : stops) {
    mix(static_cast<std::uint64_t>(std::bit_cast<std::uint32_t>(stop.position)));
    mix(stop.color);
    mix(stop.color >> 16u);
  }

  struct LutCacheEntry {
    std::vector<GradientStop> stops;
    ImagePtr image;
  };

  thread_local std::unordered_map<std::uint64_t, std::vector<LutCacheEntry>> cache;
  for (const auto &entry : cache[hash]) {
    if (entry.stops.size() != stops.size()) {
      continue;
    }
    bool same = true;
    for (std::size_t i = 0; i < stops.size(); ++i) {
      if (
        entry.stops[i].color != stops[i].color
        || std::bit_cast<std::uint32_t>(entry.stops[i].position)
             != std::bit_cast<std::uint32_t>(stops[i].position)
      ) {
        same = false;
        break;
      }
    }
    if (same && entry.image) {
      return entry.image;
    }
  }

  constexpr int kWidth = 256;
  std::vector<GradientStop> sorted(stops.begin(), stops.end());
  std::ranges::stable_sort(sorted, [](const GradientStop &a, const GradientStop &b) {
    return a.position < b.position;
  });

  std::vector<std::array<float, 4>> colors;
  colors.reserve(sorted.size());
  for (const auto &stop : sorted) {
    colors.push_back(premult_components(stop.color));
  }

  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * 4u);
  for (int i = 0; i < kWidth; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(kWidth - 1);
    std::array<float, 4> color = colors.front();
    if (t >= sorted.back().position) {
      color = colors.back();
    } else if (t > sorted.front().position) {
      for (std::size_t s = 0; s + 1 < sorted.size(); ++s) {
        const float p0 = sorted[s].position;
        const float p1 = sorted[s + 1].position;
        if (t > p1) {
          continue;
        }
        const float span = p1 - p0;
        const float local = span > 1.0e-6f ? std::clamp((t - p0) / span, 0.0f, 1.0f) : 1.0f;
        for (std::size_t c = 0; c < 4; ++c) {
          color[c] = std::lerp(colors[s][c], colors[s + 1][c], local);
        }
        break;
      }
    }
    for (std::size_t c = 0; c < 4; ++c) {
      pixels[static_cast<std::size_t>(i) * 4u + c] =
        static_cast<std::uint8_t>(std::clamp(std::round(color[c] * 255.0f), 0.0f, 255.0f));
    }
  }

  auto image = Image::from_rgba(kWidth, 1, pixels, true);
  if (!image) {
    return nullptr;
  }
  if (cache.size() > 512) {
    cache.clear();
  }
  cache[hash].push_back(LutCacheEntry { .stops = sorted, .image = image });
  return image;
}

/**
 * 求交两个裁剪区域的四角圆角半径。
 * 只有当结果角仍落在原裁剪区域的对应角上时才保留圆角，被切出的直边不继承圆角。
 * @param old_rect 原裁剪矩形
 * @param old_radii 原裁剪四角半径
 * @param new_rect 新裁剪矩形
 * @param new_radii 新裁剪四角半径
 * @param result 两个矩形的交集
 * @return 交集矩形的四角半径
 */
ClipCornerRadii intersect_clip_radii(
  const Rect &old_rect,
  const ClipCornerRadii &old_radii,
  const Rect &new_rect,
  const ClipCornerRadii &new_radii,
  const Rect &result
) noexcept {
  ClipCornerRadii radii {};
  if (result.is_empty()) {
    return radii;
  }
  for (std::size_t index = 0; index < radii.size(); ++index) {
    const bool at_left = index == 0 || index == 3;
    const bool at_top = index == 0 || index == 1;
    const auto keeps_corner = [&](const Rect &rect) {
      const bool x_match = at_left ? result.left == rect.left : result.right == rect.right;
      const bool y_match = at_top ? result.top == rect.top : result.bottom == rect.bottom;
      return x_match && y_match;
    };
    const bool old_corner = keeps_corner(old_rect);
    const bool new_corner = keeps_corner(new_rect);
    if (old_corner && new_corner) {
      const float old_radius = old_radii[index];
      const float new_radius = new_radii[index];
      radii[index] = old_radius > 0.0f && new_radius > 0.0f ? std::min(old_radius, new_radius) :
                                                              std::max(old_radius, new_radius);
    } else if (old_corner) {
      radii[index] = old_radii[index];
    } else if (new_corner) {
      radii[index] = new_radii[index];
    }
  }
  return radii;
}

Canvas::Canvas() {
  state_stack_.reserve(32);
  tmp_fill_.reserve(256);
}

void Canvas::begin(const float width, const float height) {
  draw_list_.reset(width, height);
  state_stack_.clear();
  current_ = State {
    .matrix = Matrix::identity(),
    .clip_rect = Rect::make_wh(width, height),
    .clip_radii = {},
    .opacity = 1.0f,
    .layer_open = false,
  };
}

void Canvas::clear(const Color color) noexcept {
  draw_list_.set_clear_color(color);
}

inline int Canvas::save() {
  const auto count = static_cast<int>(state_stack_.size()) + 1;
  state_stack_.push_back(current_);
  // 图层只由打开它的栈帧结束，子控件的普通 save/restore 不能提前合成父图层。
  current_.layer_open = false;
  return count;
}

inline void Canvas::restore() {
  if (state_stack_.empty()) {
    return;
  }
  if (current_.layer_open) {
    draw_list_.push_end_layer(current_.first_layer);
  }
  current_ = state_stack_.back();
  state_stack_.pop_back();
}

void Canvas::restore_to_count(const int save_count) {
  while (static_cast<int>(state_stack_.size()) >= std::max(1, save_count)) {
    restore();
  }
}

int Canvas::save_layer_alpha(const float alpha) {
  Paint paint;
  paint.set_alpha_f(alpha);
  return save_layer(nullptr, &paint);
}

int Canvas::save_layer_alpha(const Rect &bounds, const float alpha) {
  Paint paint;
  paint.set_alpha_f(alpha);
  return save_layer(&bounds, &paint);
}

int Canvas::save_layer(const Rect *const bounds, const Paint *const paint) {
  const int count = save();
  if (bounds != nullptr) {
    clip_rect(*bounds);
  }
  if (paint == nullptr) {
    return count;
  }
  const float alpha = std::clamp(static_cast<float>(paint->alpha()) / 255.0f, 0.0f, 1.0f);
  const float sigma = paint->blur_sigma();
  if (alpha >= 0.9999f && sigma <= 0.0f) {
    return count;
  }
  if (alpha <= 0.0001f || current_.clip_rect.is_empty()) {
    // 图层完全不可见：清空裁剪，跳过其后的全部绘制
    current_.clip_rect = Rect::make_empty();
    return count;
  }
  // 图层范围与合成裁剪都取当前裁剪矩形，其内容已被裁剪到这个范围内
  const float clip_radius = max_clip_radius();
  current_.first_layer = draw_list_.batches().empty();
  draw_list_.push_begin_layer(
    current_.clip_rect,
    current_.clip_rect,
    sigma,
    alpha,
    clip_radius,
    pack_clip_corner_radii(current_.clip_radii, clip_radius)
  );
  current_.layer_open = true;
  return count;
}

inline void Canvas::translate(const float dx, const float dy) noexcept {
  current_.matrix.pre_translate(dx, dy);
}

void Canvas::scale(const float sx, const float sy) noexcept {
  current_.matrix.pre_scale(sx, sy);
}

void Canvas::rotate(const float degrees) noexcept {
  current_.matrix.pre_concat(Matrix::make_rotate(degrees));
}

void Canvas::concat(const Matrix &matrix) noexcept {
  current_.matrix.pre_concat(matrix);
}

inline void Canvas::clip_rect(const Rect &rect) noexcept {
  const Rect mapped = current_.matrix.map_rect(rect);
  const Rect next = current_.clip_rect.intersect(mapped);
  current_.clip_radii =
    intersect_clip_radii(current_.clip_rect, current_.clip_radii, mapped, ClipCornerRadii {}, next);
  current_.clip_rect = next;
}

inline void Canvas::clip_rrect(const RRect &rrect) noexcept {
  const Rect mapped = current_.matrix.map_rect(rrect.rect);
  const Rect next = current_.clip_rect.intersect(mapped);
  const float radius = std::max(rrect.rx, rrect.ry) * current_scale();
  const ClipCornerRadii radii { radius, radius, radius, radius };
  current_.clip_radii =
    intersect_clip_radii(current_.clip_rect, current_.clip_radii, mapped, radii, next);
  current_.clip_rect = next;
}

void Canvas::fill_clip(QuadInstance &quad) const noexcept {
  quad.clip_rect[0] = current_.clip_rect.left;
  quad.clip_rect[1] = current_.clip_rect.top;
  quad.clip_rect[2] = current_.clip_rect.right;
  quad.clip_rect[3] = current_.clip_rect.bottom;
  quad.flags = pack_clip_corner_radii(current_.clip_radii, max_clip_radius());
}

void Canvas::push_rotated(
  const Color color,
  const float cx,
  const float cy,
  const float ex,
  const float ey,
  const float radius,
  const float stroke,
  const PrimitiveType type
) {
  const Matrix &m = current_.matrix;
  const float len0 = std::sqrt(m.scale_x * m.scale_x + m.skew_y * m.skew_y);
  const float len1 = std::sqrt(m.skew_x * m.skew_x + m.scale_y * m.scale_y);
  if (len0 < 1.0e-6f || len1 < 1.0e-6f || ex <= 0.0f || ey <= 0.0f) {
    return;
  }
  const float axis0_x = m.scale_x / len0;
  const float axis0_y = m.skew_y / len0;
  const float axis1_x = m.skew_x / len1;
  const float axis1_y = m.scale_y / len1;
  const float pad = stroke * 0.5f + radius + 2.0f;
  const auto &clip = current_.clip_rect;
  const float half_x = std::abs(ex * axis0_x) + std::abs(ey * axis1_x) + pad;
  const float half_y = std::abs(ex * axis0_y) + std::abs(ey * axis1_y) + pad;
  if (
    cx + half_x < clip.left || cx - half_x > clip.right || cy + half_y < clip.top
    || cy - half_y > clip.bottom
  ) {
    return;
  }

  QuadInstance quad {};
  quad.bounds[0] = cx;
  quad.bounds[1] = cy;
  quad.bounds[2] = ex;
  quad.bounds[3] = ey;
  fill_clip(quad);
  quad.uv_rect[0] = axis0_x;
  quad.uv_rect[1] = axis0_y;
  quad.uv_rect[2] = axis1_x;
  quad.uv_rect[3] = axis1_y;
  quad.color = color;
  quad.radius_stroke = pack_radius_stroke(radius, stroke);
  quad.type_clip = pack_type_clip(type, max_clip_radius());
  draw_list_.push_quad(quad);
}

inline void Canvas::draw_rect(const Rect &rect, const Paint &paint) {
  draw_round_rect(rect, 0.0f, 0.0f, paint);
}

void Canvas::draw_round_rect(const Rect &rect, const float rx, const float ry, const Paint &paint) {
  if (rect.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }

  const bool is_stroke = paint.style() == PaintStyle::Stroke;
  if (is_stroke && paint.stroke_width() <= 0.0f) {
    return;
  }

  const Matrix &m = current_.matrix;
  const float s = current_scale();
  const float radius = std::max(0.0f, std::max(rx, ry)) * s;
  const float stroke_w = is_stroke ? paint.stroke_width() * s : 0.0f;

  // 带旋转的相似变换：用局部坐标轴描述的旋转矩形
  if (!m.is_axis_aligned() && m.is_similarity()) {
    const Point center = m.map_point(rect.center_x(), rect.center_y());
    push_rotated(
      color,
      center.x,
      center.y,
      rect.width() * 0.5f * s,
      rect.height() * 0.5f * s,
      radius,
      stroke_w,
      PrimitiveType::RotatedRect
    );
    return;
  }

  const Rect mapped = m.map_rect(rect);
  const float margin = is_stroke ? stroke_w * 0.5f + 1.0f : 1.0f;
  const auto &clip = current_.clip_rect;
  if (
    mapped.right + margin <= clip.left || mapped.left - margin >= clip.right
    || mapped.bottom + margin <= clip.top || mapped.top - margin >= clip.bottom
  ) {
    return;
  }

  const auto rs_packed = pack_radius_stroke(radius, stroke_w);
  const auto tc_packed = pack_type_clip(
    is_stroke ? PrimitiveType::StrokedRect : PrimitiveType::FilledRect, max_clip_radius()
  );

  // 大面积空心描边边框（无圆角裁剪时）拆成 4 条互不重叠的边带，跳过中心空洞的光栅化
  if (is_stroke && max_clip_radius() <= 0.0f) {
    const float half_s = stroke_w * 0.5f + 1.0f;
    const float hole_pad = std::ceil(0.30f * radius + half_s + 1.0f);
    const float hx0 = mapped.left + hole_pad;
    const float hy0 = mapped.top + hole_pad;
    const float hx1 = mapped.right - hole_pad;
    const float hy1 = mapped.bottom - hole_pad;
    if (hx1 > hx0 && hy1 > hy0 && (hx1 - hx0) * (hy1 - hy0) >= 768.0f) {
      const float ox0 = std::max(mapped.left - half_s, clip.left);
      const float oy0 = std::max(mapped.top - half_s, clip.top);
      const float ox1 = std::min(mapped.right + half_s, clip.right);
      const float oy1 = std::min(mapped.bottom + half_s, clip.bottom);
      const float c_hx0 = std::clamp(hx0, ox0, ox1);
      const float c_hx1 = std::clamp(hx1, ox0, ox1);
      const float c_hy0 = std::clamp(hy0, oy0, oy1);
      const float c_hy1 = std::clamp(hy1, oy0, oy1);

      QuadInstance *const out = draw_list_.allocate_atlas_quads(4);
      QuadInstance base {};
      base.bounds[0] = mapped.left;
      base.bounds[1] = mapped.top;
      base.bounds[2] = mapped.right;
      base.bounds[3] = mapped.bottom;
      base.clip_rect[0] = ox0;
      base.clip_rect[1] = oy0;
      base.clip_rect[2] = ox1;
      base.clip_rect[3] = oy1;
      base.color = color;
      base.radius_stroke = rs_packed;
      base.type_clip = tc_packed;
      // 顶边带、底边带，以及夹在中间的左右边带
      out[0] = base;
      out[0].clip_rect[3] = c_hy0;
      out[1] = base;
      out[1].clip_rect[1] = c_hy1;
      out[2] = base;
      out[2].clip_rect[1] = c_hy0;
      out[2].clip_rect[2] = c_hx0;
      out[2].clip_rect[3] = c_hy1;
      out[3] = base;
      out[3].clip_rect[0] = c_hx1;
      out[3].clip_rect[1] = c_hy0;
      out[3].clip_rect[3] = c_hy1;
      return;
    }
  }

  QuadInstance quad {};
  quad.bounds[0] = mapped.left;
  quad.bounds[1] = mapped.top;
  quad.bounds[2] = mapped.right;
  quad.bounds[3] = mapped.bottom;
  fill_clip(quad);
  quad.color = color;
  quad.radius_stroke = rs_packed;
  quad.type_clip = tc_packed;
  draw_list_.push_quad(quad);
}

void Canvas::erase_round_rect(const Rect &rect, const float radius) {
  if (rect.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const Matrix &m = current_.matrix;
  if (!m.is_axis_aligned()) {
    return;
  }
  const Rect mapped = m.map_rect(rect);
  const auto &clip = current_.clip_rect;
  if (
    mapped.right <= clip.left || mapped.left >= clip.right || mapped.bottom <= clip.top
    || mapped.top >= clip.bottom
  ) {
    return;
  }
  QuadInstance quad {};
  quad.bounds[0] = mapped.left;
  quad.bounds[1] = mapped.top;
  quad.bounds[2] = mapped.right;
  quad.bounds[3] = mapped.bottom;
  fill_clip(quad);
  // 擦除批次的着色器只取覆盖度，颜色任意；仍沿用当前圆角裁剪，不会擦到卡片圆角之外。
  quad.color = 0xffffffff;
  quad.radius_stroke = pack_radius_stroke(std::max(0.0f, radius) * current_scale(), 0.0f);
  quad.type_clip = pack_type_clip(PrimitiveType::FilledRect, max_clip_radius());
  draw_list_.push_erase_quad(quad);
}

void Canvas::draw_circle(const float cx, const float cy, const float radius, const Paint &paint) {
  if (radius <= 0.0f || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }
  const bool is_stroke = paint.style() == PaintStyle::Stroke;
  if (is_stroke && paint.stroke_width() <= 0.0f) {
    return;
  }

  const Matrix &m = current_.matrix;
  const float s = current_scale();
  const float stroke_w = is_stroke ? paint.stroke_width() * s : 0.0f;
  const Point center = m.map_point(cx, cy);

  if (!m.is_similarity()) {
    // 非等比缩放下圆变成椭圆
    const float len0 = std::sqrt(m.scale_x * m.scale_x + m.skew_y * m.skew_y);
    const float len1 = std::sqrt(m.skew_x * m.skew_x + m.scale_y * m.scale_y);
    push_rotated(
      color,
      center.x,
      center.y,
      radius * len0,
      radius * len1,
      0.0f,
      stroke_w,
      PrimitiveType::Ellipse
    );
    return;
  }

  const float r = radius * s;
  QuadInstance quad {};
  quad.bounds[0] = center.x - r;
  quad.bounds[1] = center.y - r;
  quad.bounds[2] = center.x + r;
  quad.bounds[3] = center.y + r;
  fill_clip(quad);
  quad.color = color;
  quad.radius_stroke = pack_radius_stroke(0.0f, stroke_w);
  quad.type_clip = pack_type_clip(PrimitiveType::Circle, max_clip_radius());
  draw_list_.push_quad(quad);
}

void Canvas::draw_oval(const Rect &rect, const Paint &paint) {
  if (rect.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }
  const bool is_stroke = paint.style() == PaintStyle::Stroke;
  if (is_stroke && paint.stroke_width() <= 0.0f) {
    return;
  }
  const Matrix &m = current_.matrix;
  const float s = current_scale();
  const float stroke_w = is_stroke ? paint.stroke_width() * s : 0.0f;
  const float len0 = std::sqrt(m.scale_x * m.scale_x + m.skew_y * m.skew_y);
  const float len1 = std::sqrt(m.skew_x * m.skew_x + m.scale_y * m.scale_y);
  const float ex = rect.width() * 0.5f * len0;
  const float ey = rect.height() * 0.5f * len1;
  if (ex <= 0.0f || ey <= 0.0f) {
    return;
  }
  const Point center = m.map_point(rect.center_x(), rect.center_y());

  if (std::abs(ex - ey) < 1.0e-3f && m.is_similarity()) {
    draw_circle(rect.center_x(), rect.center_y(), rect.width() * 0.5f, paint);
    return;
  }
  push_rotated(color, center.x, center.y, ex, ey, 0.0f, stroke_w, PrimitiveType::Ellipse);
}

void Canvas::draw_line(
  const float x0,
  const float y0,
  const float x1,
  const float y1,
  const Paint &paint
) {
  if (current_.clip_rect.is_empty() || paint.stroke_width() <= 0.0f) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }

  const Point p0 = current_.matrix.map_point(x0, y0);
  const Point p1 = current_.matrix.map_point(x1, y1);
  const float stroke_w = paint.stroke_width() * current_scale();
  const auto &clip = current_.clip_rect;

  QuadInstance quad {};
  quad.bounds[0] = std::min(p0.x, p1.x);
  quad.bounds[1] = std::min(p0.y, p1.y);
  quad.bounds[2] = std::max(p0.x, p1.x);
  quad.bounds[3] = std::max(p0.y, p1.y);
  fill_clip(quad);
  quad.uv_rect[0] = p0.x;
  quad.uv_rect[1] = p0.y;
  quad.uv_rect[2] = p1.x;
  quad.uv_rect[3] = p1.y;
  quad.color = color;
  quad.radius_stroke = pack_radius_stroke(0.0f, stroke_w);
  quad.type_clip = pack_type_clip(PrimitiveType::Line, max_clip_radius());
  draw_list_.push_quad(quad);
}

void Canvas::push_fill_triangles(
  const std::span<const FillVertex> vertices,
  const float dx,
  const float dy,
  const std::optional<Color> tint
) {
  const auto &clip = current_.clip_rect;
  draw_list_.append_triangles(vertices | std::views::transform([&](const FillVertex &vertex) {
                                PathVertex out {};
                                out.x = vertex.x + dx;
                                out.y = vertex.y + dy;
                                out.color = tint.value_or(vertex.color);
                                out.clip_rect[0] = clip.left;
                                out.clip_rect[1] = clip.top;
                                out.clip_rect[2] = clip.right;
                                out.clip_rect[3] = clip.bottom;
                                for (std::size_t k = 0; k < 5; ++k) {
                                  out.edge[k] = vertex.edge[k];
                                }
                                return out;
                              }));
}

void Canvas::draw_path(const Path &path, const Paint &paint) {
  if (path.empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }
  const bool is_stroke = paint.style() == PaintStyle::Stroke;
  if (is_stroke && paint.stroke_width() <= 0.0f) {
    return;
  }

  build_path_mesh(path, paint, color, current_.matrix, tmp_fill_);
  if (!tmp_fill_.empty()) {
    push_fill_triangles(tmp_fill_);
  }
}

void Canvas::draw_path(CachedPath &cache, const Paint &paint) {
  if (cache.path_.empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }
  const bool stroke = paint.style() == PaintStyle::Stroke;
  if (stroke && paint.stroke_width() <= 0.f) {
    return;
  }
  const auto &m = current_.matrix;
  const CachedPath::Key key {
    m.scale_x,          m.scale_y,          m.skew_x, m.skew_y, stroke ? paint.stroke_width() : 0.f,
    paint.stroke_cap(), paint.stroke_join()
  };
  if (cache.key_ != key) {
    auto linear = m;
    linear.trans_x = linear.trans_y = 0.f;
    build_path_mesh(cache.path_, paint, color, linear, cache.vertices_);
    cache.key_ = key;
  }
  if (!cache.vertices_.empty()) {
    push_fill_triangles(cache.vertices_, m.trans_x, m.trans_y, color);
  }
}

void Canvas::build_path_mesh(
  const Path &path,
  const Paint &paint,
  Color color,
  const Matrix &m,
  std::vector<FillVertex> &out
) {
  const float tolerance = 0.1f / std::max(current_scale(), 1.0e-4f);
  tmp_contours_ = flatten_path(path, tolerance);
  out.clear();
  if (paint.style() != PaintStyle::Stroke) {
    tessellate_fill(tmp_contours_, color, m, out);
  } else {
    const StrokeOptions options {
      .width = paint.stroke_width(),
      .cap = paint.stroke_cap(),
      .join = paint.stroke_join(),
    };
    for (const auto &contour : tmp_contours_) {
      tmp_outlines_ = stroke_contour(contour, options, tolerance);
      tessellate_fill(tmp_outlines_, color, m, out);
    }
  }
}

void Canvas::draw_text_blob(
  const TextBlobPtr &blob,
  const float x,
  const float y,
  const Paint &paint
) {
  if (!blob || current_.clip_rect.is_empty()) {
    return;
  }
  const Color color = apply_layer_opacity(paint.color(), current_.opacity);
  if (color_alpha(color) == 0u) {
    return;
  }

  blob->ensure_fresh();
  const Font &font = blob->font();
  const bool stroke = paint.style() == PaintStyle::Stroke && paint.stroke_width() > 0.0f;
  const Matrix &m = current_.matrix;
  // 窗口 DPI 是等比缩放，直接按物理字号取图集，避免再次放大低分辨率字形。
  const bool upright =
    m.skew_x == 0.f && m.skew_y == 0.f && m.scale_x == m.scale_y && m.scale_x > 0.f
    && font.size() * m.scale_x <= GlyphAtlas::kAtlasHeight / 2;
  const float scale = upright ? m.scale_x : 1.f;
  float origin_x = m.scale_x * x + m.skew_x * y + m.trans_x;
  float origin_y = m.skew_y * x + m.scale_y * y + m.trans_y;
  int phase = 0;

  if (upright) {
    // 纵向始终吸附到整数像素；横向仅在字体未启用亚像素定位时吸附
    origin_y = std::round(origin_y);
    if (font.subpixel()) {
      const float quantized = std::round(origin_x * 4.0f) * 0.25f;
      origin_x = std::floor(quantized);
      phase = static_cast<int>(std::lround((quantized - origin_x) * 4.0f)) & 0x7;
    } else {
      origin_x = std::round(origin_x);
    }
  }

  const std::vector<PositionedGlyph> &glyphs =
    stroke ? blob->stroked_glyphs(paint.stroke_width(), phase, scale) : blob->glyphs(phase, scale);
  if (glyphs.empty()) {
    return;
  }

  const auto tc_packed = pack_type_clip(PrimitiveType::Glyph, max_clip_radius());
  const float sx = upright ? 1.f : m.scale_x;
  const float sy = upright ? 1.f : m.scale_y;

  QuadInstance *const out =
    draw_list_.allocate_atlas_quads(static_cast<std::uint32_t>(glyphs.size()));
  for (std::size_t i = 0; i < glyphs.size(); ++i) {
    const auto &g = glyphs[i];
    const float gx0 = origin_x + g.x * sx;
    const float gy0 = origin_y + g.y * sy;
    QuadInstance &quad = out[i];
    quad = QuadInstance {};
    quad.bounds[0] = gx0;
    quad.bounds[1] = gy0;
    quad.bounds[2] = gx0 + g.w * sx;
    quad.bounds[3] = gy0 + g.h * sy;
    fill_clip(quad);
    quad.uv_rect[0] = g.u0;
    quad.uv_rect[1] = g.v0;
    quad.uv_rect[2] = g.u1;
    quad.uv_rect[3] = g.v1;
    quad.color = color;
    quad.type_clip = tc_packed;
  }
}

void Canvas::draw_linear_gradient(
  const Rect &rect,
  const float rx,
  const float ry,
  const float angle_degrees,
  const std::span<const GradientStop> stops,
  const float opacity
) {
  if (rect.is_empty() || stops.empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const float alpha = std::clamp(opacity * current_.opacity, 0.0f, 1.0f);
  if (alpha <= 0.0f) {
    return;
  }

  const Matrix &m = current_.matrix;
  const Point center = m.map_point(rect.center_x(), rect.center_y());
  const Point ax = m.map_vector(rect.width() * 0.5f, 0.0f);
  const Point ay = m.map_vector(0.0f, rect.height() * 0.5f);
  const float reach_x = std::abs(ax.x) + std::abs(ay.x) + 2.0f;
  const float reach_y = std::abs(ax.y) + std::abs(ay.y) + 2.0f;
  const Rect &clip = current_.clip_rect;
  if (
    center.x + reach_x < clip.left || center.x - reach_x > clip.right
    || center.y + reach_y < clip.top || center.y - reach_y > clip.bottom
  ) {
    return;
  }

  constexpr float kDegToRad = 0.017453292519943295f;
  const float rad = angle_degrees * kDegToRad;
  const float dir_x = std::sin(rad);
  const float dir_y = -std::cos(rad);
  const float width = rect.width();
  const float height = rect.height();
  const float length = std::abs(width * dir_x) + std::abs(height * dir_y);
  float gx = 0.0f;
  float gy = 0.0f;
  if (length > 1.0e-6f) {
    gx = width * dir_x / length;
    gy = height * dir_y / length;
  }

  const ImagePtr lut = gradient_lut_image(stops);
  if (!lut) {
    return;
  }

  const float radius = std::max(0.0f, std::max(rx, ry)) * current_scale();
  QuadInstance quad {};
  quad.bounds[0] = center.x;
  quad.bounds[1] = center.y;
  quad.bounds[2] = ax.x;
  quad.bounds[3] = ax.y;
  fill_clip(quad);
  quad.uv_rect[0] = ay.x;
  quad.uv_rect[1] = ay.y;
  quad.uv_rect[2] = gx;
  quad.uv_rect[3] = gy;
  quad.color = with_alpha_f(colors::white, alpha);
  quad.radius_stroke = pack_radius_stroke(radius, 0.0f);
  quad.type_clip = pack_type_clip(PrimitiveType::LinearGradient, max_clip_radius());
  draw_list_.push_gradient_quad(quad, lut);
}

void Canvas::draw_scene(const scene::FramePtr &frame, const Rect &dst, const float opacity) {
  if (!frame || dst.is_empty()) {
    return;
  }
  const Rect mapped = current_.matrix.map_rect(dst);
  const float alpha = std::clamp(opacity * current_.opacity, 0.f, 1.f);
  if (mapped.intersect(current_.clip_rect).is_empty() || !(alpha > 0.f)) {
    return;
  }
  QuadInstance quad { .bounds = { mapped.left, mapped.top, mapped.right, mapped.bottom },
                      .uv_rect = { 0, 0, 1, 1 },
                      .color = with_alpha_f(colors::white, alpha),
                      .type_clip = pack_type_clip(PrimitiveType::Image, max_clip_radius()) };
  fill_clip(quad);
  draw_list_.push_scene_quad(quad, frame, mapped);
}

void Canvas::draw_image_rect(const ImagePtr &image, const Rect &dst, const float opacity) {
  draw_image_rect(image, dst, colors::white, opacity);
}

void Canvas::draw_image_rect(
  const ImagePtr &image,
  const Rect &dst,
  const Color tint,
  const float opacity
) {
  draw_image_uv(image, Rect::make_wh(1.f, 1.f), dst, tint, opacity);
}

void Canvas::draw_image_uv(
  const ImagePtr &image,
  const Rect &uv,
  const Rect &dst,
  const Color tint,
  const float opacity
) {
  if (!image || uv.is_empty() || dst.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  const float alpha = std::clamp(
    opacity * current_.opacity * static_cast<float>(color_alpha(tint)) / 255.0f, 0.0f, 1.0f
  );
  if (alpha <= 0.0f) {
    return;
  }

  const Rect mapped = current_.matrix.map_rect(dst);
  QuadInstance quad {};
  quad.bounds[0] = mapped.left;
  quad.bounds[1] = mapped.top;
  quad.bounds[2] = mapped.right;
  quad.bounds[3] = mapped.bottom;
  fill_clip(quad);
  quad.uv_rect[0] = uv.left;
  quad.uv_rect[1] = uv.top;
  quad.uv_rect[2] = uv.right;
  quad.uv_rect[3] = uv.bottom;
  quad.color = with_alpha_f(tint, alpha);
  quad.type_clip = pack_type_clip(PrimitiveType::Image, max_clip_radius());
  draw_list_.push_image_quad(quad, image);
}

void Canvas::draw_radial_image(
  const ImagePtr &image,
  const Rect &dst,
  const Point center,
  const float radius,
  const bool outside
) {
  if (!image || dst.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  if (radius <= 0.f) {
    if (outside) {
      draw_image_rect(image, dst);
    }
    return;
  }
  const auto mapped = current_.matrix.map_rect(dst);
  if (mapped.intersect(current_.clip_rect).is_empty()) {
    return;
  }
  const auto origin = current_.matrix.map_point(center.x, center.y);
  QuadInstance quad { .bounds = { mapped.left, mapped.top, mapped.right, mapped.bottom },
                      .uv_rect = { origin.x - mapped.left,
                                   origin.y - mapped.top,
                                   radius * current_scale(),
                                   outside ? -1.f : 1.f },
                      .color = with_alpha_f(colors::white, current_.opacity),
                      .type_clip = pack_type_clip(PrimitiveType::RadialImage, max_clip_radius()) };
  fill_clip(quad);
  draw_list_.push_image_quad(quad, image);
}

void Canvas::draw_masked_image(
  const ImagePtr &image,
  const Rect &dst,
  const RRect &mask,
  const float opacity
) {
  if (!image || dst.is_empty() || mask.rect.is_empty() || current_.clip_rect.is_empty()) {
    return;
  }
  if (max_clip_radius() > 0.f) {
    // 已有圆角裁剪时走与其他嵌套圆角相同的交集规则。
    save();
    clip_rrect(mask);
    draw_image_rect(image, dst, opacity);
    restore();
    return;
  }
  const auto mapped = current_.matrix.map_rect(dst);
  const auto clipped = mapped.intersect(current_.clip_rect);
  const auto shape = current_.matrix.map_rect(mask.rect);
  if (clipped.is_empty() || clipped.intersect(shape).is_empty()) {
    return;
  }
  // 将原有矩形裁剪移入顶点和纹理坐标，给着色器保留完整遮罩中心和半径。
  QuadInstance quad {};
  quad.bounds[0] = clipped.left;
  quad.bounds[1] = clipped.top;
  quad.bounds[2] = clipped.right;
  quad.bounds[3] = clipped.bottom;
  quad.uv_rect[0] = (clipped.left - mapped.left) / mapped.width();
  quad.uv_rect[1] = (clipped.top - mapped.top) / mapped.height();
  quad.uv_rect[2] = (clipped.right - mapped.left) / mapped.width();
  quad.uv_rect[3] = (clipped.bottom - mapped.top) / mapped.height();
  quad.clip_rect[0] = shape.left;
  quad.clip_rect[1] = shape.top;
  quad.clip_rect[2] = shape.right;
  quad.clip_rect[3] = shape.bottom;
  quad.color = with_alpha_f(colors::white, std::clamp(opacity * current_.opacity, 0.f, 1.f));
  quad.type_clip =
    pack_type_clip(PrimitiveType::Image, std::max(mask.rx, mask.ry) * current_scale());
  draw_list_.push_image_quad(quad, image);
}

void Canvas::draw_svg(
  const svg::SvgDocument &document,
  const Rect &dst,
  Color current_color,
  const float opacity
) {
  if (document.empty() || current_.clip_rect.is_empty() || opacity <= 0.0f) {
    return;
  }
  const float document_width = std::max(document.width(), 1.0e-3f);
  const float document_height = std::max(document.height(), 1.0e-3f);
  const float box_width = dst.width() > 0.0f ? dst.width() : document_width;
  const float box_height = dst.height() > 0.0f ? dst.height() : document_height;
  const float fit = std::min(box_width / document_width, box_height / document_height);
  Matrix local = Matrix::make_scale(fit, fit);
  local.trans_x = dst.left + (box_width - document_width * fit) * 0.5f;
  local.trans_y = dst.top + (box_height - document_height * fit) * 0.5f;
  local.pre_concat(Matrix::make_translate(-document.view_box().left, -document.view_box().top));

  Matrix total = current_.matrix;
  total.pre_concat(local);
  document.visit_mesh(
    total,
    current_color,
    opacity * current_.opacity,
    [this,
     x = total.trans_x,
     y = total.trans_y](std::span<const FillVertex> vertices, Color color) {
      if (color_alpha(color)) {
        push_fill_triangles(vertices, x, y, color);
      }
    }
  );
}

} // namespace yuri::graphics
