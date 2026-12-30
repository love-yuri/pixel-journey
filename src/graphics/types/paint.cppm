//
// 2D 绘制画笔样式与链式构造器
//

export module yuri.graphics.types:paint;

import :color;
import std;

export namespace yuri::graphics {

/** 线性渐变的一个色标。 */
struct GradientStop {
  float position = 0.0f;             // 沿渐变线的位置，0 为起点，1 为终点
  Color color = colors::transparent; // 该位置的颜色（直通 Alpha ARGB）
};

/** 图元绘制样式。 */
enum class PaintStyle : std::uint8_t {
  Fill,   // 实心填充
  Stroke, // 轮廓描边
};

/** 线段端点样式。 */
enum class StrokeCap : std::uint8_t {
  Butt,   // 平头端点
  Round,  // 圆形端点
  Square, // 方形端点
};

/** 折线拐角连接样式。 */
enum class StrokeJoin : std::uint8_t {
  Miter, // 尖角连接
  Round, // 圆角连接
  Bevel, // 斜切连接
};

/** 描述图元颜色、描边宽度、抗锯齿与混合属性的画笔对象。 */
class Paint {
public:
  /** 获取颜色值。 */
  [[nodiscard]] constexpr Color color() const noexcept {
    return color_;
  }

  /** 设置颜色值。 */
  constexpr void set_color(const Color color) noexcept {
    color_ = color;
  }

  /** 获取 8 位透明度通道。 */
  [[nodiscard]] constexpr Channel alpha() const noexcept {
    return color_alpha(color_);
  }

  /** 设置 8 位透明度通道。 */
  constexpr void set_alpha(const Channel alpha) noexcept {
    color_ = with_alpha(color_, alpha);
  }

  /** 按 [0, 1] 浮点透明度更新颜色 Alpha。 */
  constexpr void set_alpha_f(const float alpha) noexcept {
    color_ = with_alpha_f(color_, alpha);
  }

  /** 获取描边宽度（像素）。 */
  [[nodiscard]] constexpr float stroke_width() const noexcept {
    return stroke_width_;
  }

  /** 设置描边宽度（像素）。 */
  constexpr void set_stroke_width(const float width) noexcept {
    stroke_width_ = std::max(0.0f, width);
  }

  /** 获取绘制样式（填充或描边）。 */
  [[nodiscard]] constexpr PaintStyle style() const noexcept {
    return style_;
  }

  /** 设置绘制样式。 */
  constexpr void set_style(const PaintStyle style) noexcept {
    style_ = style;
  }

  /** 是否启用抗锯齿。 */
  [[nodiscard]] constexpr bool anti_alias() const noexcept {
    return anti_alias_;
  }

  /** 设置是否启用抗锯齿。 */
  constexpr void set_anti_alias(const bool enabled) noexcept {
    anti_alias_ = enabled;
  }

  /** 获取线段端点样式。 */
  [[nodiscard]] constexpr StrokeCap stroke_cap() const noexcept {
    return stroke_cap_;
  }

  /** 设置线段端点样式。 */
  constexpr void set_stroke_cap(const StrokeCap cap) noexcept {
    stroke_cap_ = cap;
  }

  /** 获取折线拐角样式。 */
  [[nodiscard]] constexpr StrokeJoin stroke_join() const noexcept {
    return stroke_join_;
  }

  /** 设置折线拐角样式。 */
  constexpr void set_stroke_join(const StrokeJoin join) noexcept {
    stroke_join_ = join;
  }

  /** 获取柔和阴影/模糊半径（0 表示无模糊，供后续扩展滤镜使用）。 */
  [[nodiscard]] constexpr float blur_sigma() const noexcept {
    return blur_sigma_;
  }

  /** 设置阴影/模糊半径。 */
  constexpr void set_blur_sigma(const float sigma) noexcept {
    blur_sigma_ = std::max(0.0f, sigma);
  }

private:
  Color color_ = colors::black;                // 绘制颜色
  float stroke_width_ = 1.0f;                  // 描边宽度
  float blur_sigma_ = 0.0f;                    // 模糊半径（预留）
  PaintStyle style_ = PaintStyle::Fill;        // 绘制样式
  StrokeCap stroke_cap_ = StrokeCap::Butt;     // 端点样式
  StrokeJoin stroke_join_ = StrokeJoin::Miter; // 拐角样式
  bool anti_alias_ = true;                     // 抗锯齿开关
};

/** 链式画笔构造器，仅允许在右值上调用 build。 */
class PaintBuilder {
public:
  PaintBuilder() = default;

  PaintBuilder &&set_color(const Color color) && noexcept {
    paint_.set_color(color);
    return std::move(*this);
  }

  PaintBuilder &&set_anti_alias(const bool enabled) && noexcept {
    paint_.set_anti_alias(enabled);
    return std::move(*this);
  }

  PaintBuilder &&set_stroke_width(const float width) && noexcept {
    paint_.set_stroke_width(width);
    return std::move(*this);
  }

  PaintBuilder &&set_style(const PaintStyle style) && noexcept {
    paint_.set_style(style);
    return std::move(*this);
  }

  PaintBuilder &&set_alpha(const Channel alpha) && noexcept {
    paint_.set_alpha(alpha);
    return std::move(*this);
  }

  PaintBuilder &&set_stroke_cap(const StrokeCap cap) && noexcept {
    paint_.set_stroke_cap(cap);
    return std::move(*this);
  }

  PaintBuilder &&set_stroke_join(const StrokeJoin join) && noexcept {
    paint_.set_stroke_join(join);
    return std::move(*this);
  }

  Paint build() && noexcept {
    return paint_;
  }

  Paint build() & = delete;

private:
  Paint paint_ {}; // 待构造画笔
};

} // namespace yuri::graphics
