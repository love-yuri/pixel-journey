//
// 样式运行时工具：状态解析、过渡插值、关键帧采样、变换与伪元素布局。
//

export module yuri.ui.style:runtime;

import std;
import yuri.graphics;
import yuri.ui.animation;
import yuri.ui.layout.core;
import :types;

export namespace yuri::ui::style::detail {

using graphics::Color;
using graphics::Matrix;
using graphics::Rect;

/** 通过 AnimationManager 驱动的回调动画。 */
class CallbackAnimation final : public animation::IAnimation {
public:
  CallbackAnimation(
    const animation::AnimationTarget target,
    std::function<bool(std::uint64_t)> callback
  ) : target_(target), callback_(std::move(callback)) {
  }

  bool update(const std::uint64_t now) override {
    return callback_(now);
  }

  [[nodiscard]] animation::AnimationTarget target() const noexcept override {
    return target_;
  }

private:
  animation::AnimationTarget target_;           // 目标标识
  std::function<bool(std::uint64_t)> callback_; // 每帧回调
};

/** 属性过渡分组。 */
enum class PropertyGroup : std::uint8_t {
  Transform,
  BoxShadow,
  Filter,
  Background,
  BorderColor,
  Opacity,
  Radius,
  Left,
  Right,
  Top,
  Bottom,
  Width,
  Height,
  Count,
};

constexpr std::size_t kGroupCount = static_cast<std::size_t>(PropertyGroup::Count);

/** 运行时视觉状态。 */
struct VisualState {
  Color background = 0x00000000u;           // 纯色背景
  const LinearGradient *gradient = nullptr; // 渐变背景，空值使用纯色
  float radius = 0.0f;                      // 圆角
  float border_width = 0.0f;                // 边框宽度
  Color border_color = 0x00000000u;         // 边框颜色
  Transform transform {};                   // 变换
  std::vector<BoxShadow> shadows;           // 阴影列表
  float brightness = 1.0f;                  // 亮度
  float opacity = 1.0f;                     // 不透明度
  std::optional<Length> left;               // 定位
  std::optional<Length> right;
  std::optional<Length> top;
  std::optional<Length> bottom;
  std::optional<Length> width;
  std::optional<Length> height;
};

constexpr float kEpsilon = 0.0005f;

bool near(const float a, const float b) noexcept {
  return std::abs(a - b) <= kEpsilon;
}

bool near_color(const Color a, const Color b) noexcept {
  return a == b;
}

bool near_length(const std::optional<Length> &a, const std::optional<Length> &b) noexcept {
  if (a.has_value() != b.has_value()) {
    return false;
  }
  if (!a) {
    return true;
  }
  return a->percent == b->percent && near(a->value, b->value);
}

bool near_transform(const Transform &a, const Transform &b) noexcept {
  return near(a.translate_x, b.translate_x) && near(a.translate_y, b.translate_y)
         && near(a.scale_x, b.scale_x) && near(a.scale_y, b.scale_y) && near(a.rotate, b.rotate)
         && near(a.skew_x, b.skew_x);
}

bool near_shadows(const std::vector<BoxShadow> &a, const std::vector<BoxShadow> &b) noexcept {
  if (a.size() != b.size()) {
    return false;
  }
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (
      !near(a[i].offset_x, b[i].offset_x) || !near(a[i].offset_y, b[i].offset_y)
      || !near(a[i].blur, b[i].blur) || !near(a[i].spread, b[i].spread)
      || !near_color(a[i].color, b[i].color)
    ) {
      return false;
    }
  }
  return true;
}

bool near_visual(const VisualState &a, const VisualState &b) noexcept {
  return a.gradient == b.gradient && near_color(a.background, b.background)
         && near(a.radius, b.radius) && near(a.border_width, b.border_width)
         && near_color(a.border_color, b.border_color) && near_transform(a.transform, b.transform)
         && near_shadows(a.shadows, b.shadows) && near(a.brightness, b.brightness)
         && near(a.opacity, b.opacity) && near_length(a.left, b.left)
         && near_length(a.right, b.right) && near_length(a.top, b.top)
         && near_length(a.bottom, b.bottom) && near_length(a.width, b.width)
         && near_length(a.height, b.height);
}

float lerp_float(const float a, const float b, const float t) noexcept {
  return a + (b - a) * t;
}

Color lerp_color(const Color a, const Color b, const float t) noexcept {
  if (t <= 0.0f) {
    return a;
  }
  if (t >= 1.0f) {
    return b;
  }
  const auto channel = [t](const float x, const float y) -> std::uint8_t {
    return static_cast<std::uint8_t>(std::clamp(x + (y - x) * t, 0.0f, 255.0f));
  };
  const float ar = static_cast<float>(graphics::color_red(a));
  const float ag = static_cast<float>(graphics::color_green(a));
  const float ab = static_cast<float>(graphics::color_blue(a));
  const float aa = static_cast<float>(graphics::color_alpha(a));
  const float br = static_cast<float>(graphics::color_red(b));
  const float bg = static_cast<float>(graphics::color_green(b));
  const float bb = static_cast<float>(graphics::color_blue(b));
  const float ba = static_cast<float>(graphics::color_alpha(b));
  return (static_cast<std::uint32_t>(channel(aa, ba)) << 24u)
         | (static_cast<std::uint32_t>(channel(ar, br)) << 16u)
         | (static_cast<std::uint32_t>(channel(ag, bg)) << 8u)
         | static_cast<std::uint32_t>(channel(ab, bb));
}

Transform lerp_transform(const Transform &a, const Transform &b, const float t) noexcept {
  Transform out;
  out.translate_x = lerp_float(a.translate_x, b.translate_x, t);
  out.translate_y = lerp_float(a.translate_y, b.translate_y, t);
  out.scale_x = lerp_float(a.scale_x, b.scale_x, t);
  out.scale_y = lerp_float(a.scale_y, b.scale_y, t);
  out.rotate = lerp_float(a.rotate, b.rotate, t);
  out.skew_x = lerp_float(a.skew_x, b.skew_x, t);
  return out;
}

std::vector<BoxShadow>
lerp_shadows(const std::vector<BoxShadow> &a, const std::vector<BoxShadow> &b, const float t) {
  const std::size_t count = std::max(a.size(), b.size());
  std::vector<BoxShadow> out;
  out.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    const BoxShadow empty {};
    const BoxShadow &sa = i < a.size() ? a[i] : empty;
    const BoxShadow &sb = i < b.size() ? b[i] : empty;
    out.push_back(
      BoxShadow {
        .offset_x = lerp_float(sa.offset_x, sb.offset_x, t),
        .offset_y = lerp_float(sa.offset_y, sb.offset_y, t),
        .blur = lerp_float(sa.blur, sb.blur, t),
        .spread = lerp_float(sa.spread, sb.spread, t),
        .color = lerp_color(sa.color, sb.color, t),
      }
    );
  }
  return out;
}

std::optional<Length>
lerp_length(const std::optional<Length> &a, const std::optional<Length> &b, const float t) {
  if (!a || !b || a->percent != b->percent) {
    return b;
  }
  return Length { .value = lerp_float(a->value, b->value, t), .percent = b->percent };
}

Color brighten_color(const Color color, const float factor) noexcept {
  if (near(factor, 1.0f)) {
    return color;
  }
  const auto channel = [factor](const std::uint8_t value) -> std::uint8_t {
    return static_cast<std::uint8_t>(std::clamp(static_cast<float>(value) * factor, 0.0f, 255.0f));
  };
  return (static_cast<std::uint32_t>(graphics::color_alpha(color)) << 24u)
         | (static_cast<std::uint32_t>(channel(graphics::color_red(color))) << 16u)
         | (static_cast<std::uint32_t>(channel(graphics::color_green(color))) << 8u)
         | static_cast<std::uint32_t>(channel(graphics::color_blue(color)));
}

Color scale_alpha(const Color color, const float factor) noexcept {
  if (near(factor, 1.0f)) {
    return color;
  }
  const float alpha =
    static_cast<float>(graphics::color_alpha(color)) * std::clamp(factor, 0.0f, 1.0f);
  return graphics::with_alpha(
    color, static_cast<graphics::Channel>(std::clamp(alpha + 0.5f, 0.0f, 255.0f))
  );
}

/** 两张表：宿主与两个伪元素各自的过渡时序，按属性分组。 */
using TimingTable = std::array<std::optional<Transition>, kGroupCount>;

void fill_timings(const Transitions &source, TimingTable &out) noexcept {
  out[static_cast<std::size_t>(PropertyGroup::Transform)] = source.transform;
  out[static_cast<std::size_t>(PropertyGroup::BoxShadow)] = source.box_shadow;
  out[static_cast<std::size_t>(PropertyGroup::Filter)] = source.filter;
  out[static_cast<std::size_t>(PropertyGroup::Background)] = source.background;
  out[static_cast<std::size_t>(PropertyGroup::BorderColor)] = source.border_color;
  out[static_cast<std::size_t>(PropertyGroup::Opacity)] = source.opacity;
  out[static_cast<std::size_t>(PropertyGroup::Radius)] = source.radius;
  out[static_cast<std::size_t>(PropertyGroup::Left)] = source.left;
  out[static_cast<std::size_t>(PropertyGroup::Right)] = source.right;
  out[static_cast<std::size_t>(PropertyGroup::Top)] = source.top;
  out[static_cast<std::size_t>(PropertyGroup::Bottom)] = source.bottom;
  out[static_cast<std::size_t>(PropertyGroup::Width)] = source.width;
  out[static_cast<std::size_t>(PropertyGroup::Height)] = source.height;
}

float transition_factor(
  const std::optional<Transition> &transition,
  const std::uint64_t elapsed_us
) noexcept {
  if (!transition || transition->duration_ms <= 0.0f) {
    return 1.0f;
  }
  const float elapsed_ms = static_cast<float>(elapsed_us) / 1000.0f;
  if (elapsed_ms <= transition->delay_ms) {
    return 0.0f;
  }
  const float progress = (elapsed_ms - transition->delay_ms) / transition->duration_ms;
  if (progress >= 1.0f) {
    return 1.0f;
  }
  return transition->easing.solve(progress);
}

VisualState blend_visual(
  const VisualState &from,
  const VisualState &to,
  const TimingTable &timings,
  const std::uint64_t elapsed_us
) {
  const auto factor = [&timings, elapsed_us](const PropertyGroup group) {
    return transition_factor(timings[static_cast<std::size_t>(group)], elapsed_us);
  };
  VisualState out = to;
  out.background = lerp_color(from.background, to.background, factor(PropertyGroup::Background));
  out.gradient = to.gradient;
  out.radius = lerp_float(from.radius, to.radius, factor(PropertyGroup::Radius));
  out.border_width =
    lerp_float(from.border_width, to.border_width, factor(PropertyGroup::BorderColor));
  out.border_color =
    lerp_color(from.border_color, to.border_color, factor(PropertyGroup::BorderColor));
  out.transform = lerp_transform(from.transform, to.transform, factor(PropertyGroup::Transform));
  out.shadows = lerp_shadows(from.shadows, to.shadows, factor(PropertyGroup::BoxShadow));
  out.brightness = lerp_float(from.brightness, to.brightness, factor(PropertyGroup::Filter));
  out.opacity = lerp_float(from.opacity, to.opacity, factor(PropertyGroup::Opacity));
  out.left = lerp_length(from.left, to.left, factor(PropertyGroup::Left));
  out.right = lerp_length(from.right, to.right, factor(PropertyGroup::Right));
  out.top = lerp_length(from.top, to.top, factor(PropertyGroup::Top));
  out.bottom = lerp_length(from.bottom, to.bottom, factor(PropertyGroup::Bottom));
  out.width = lerp_length(from.width, to.width, factor(PropertyGroup::Width));
  out.height = lerp_length(from.height, to.height, factor(PropertyGroup::Height));
  return out;
}

void apply_state(VisualState &visual, const StateStyle &state) {
  if (state.bg) {
    visual.gradient = nullptr;
    visual.background = *state.bg;
  }
  if (state.bg_gradient) {
    visual.gradient = &*state.bg_gradient;
  }
  if (state.radius_px) {
    visual.radius = *state.radius_px;
  }
  if (state.border_w) {
    visual.border_width = *state.border_w;
  }
  if (state.border_c) {
    visual.border_color = *state.border_c;
  }
  if (state.tf) {
    visual.transform = *state.tf;
  }
  if (state.shadows) {
    visual.shadows = *state.shadows;
  }
  if (state.bright) {
    visual.brightness = *state.bright;
  }
  if (state.alpha) {
    visual.opacity = *state.alpha;
  }
  if (state.left_pos) {
    visual.left = *state.left_pos;
  }
  if (state.right_pos) {
    visual.right = *state.right_pos;
  }
  if (state.top_pos) {
    visual.top = *state.top_pos;
  }
  if (state.bottom_pos) {
    visual.bottom = *state.bottom_pos;
  }
  if (state.width_len) {
    visual.width = *state.width_len;
  }
  if (state.height_len) {
    visual.height = *state.height_len;
  }
}

struct ActiveFlags {
  bool hovered = false;  // 指针悬停
  bool pressed = false;  // 左键按下
  bool disabled = false; // 禁用
};

VisualState resolve_host(const Style &style, const ActiveFlags flags) {
  VisualState visual;
  apply_state(visual, style.base);
  if (flags.hovered) {
    apply_state(visual, style.hover_state);
  }
  if (flags.pressed) {
    apply_state(visual, style.active_state);
  }
  if (flags.disabled) {
    apply_state(visual, style.disabled_state);
  }
  return visual;
}

VisualState resolve_decoration(const DecorationStyle &decoration, const ActiveFlags flags) {
  VisualState visual;
  apply_state(visual, decoration.base);
  if (flags.hovered) {
    apply_state(visual, decoration.hover);
  }
  if (flags.pressed) {
    apply_state(visual, decoration.active);
  }
  if (flags.disabled) {
    apply_state(visual, decoration.disabled);
  }
  return visual;
}

bool resolve_animation_paused(const Style &style, const ActiveFlags flags) noexcept {
  bool paused = style.base.paused.value_or(false);
  if (flags.hovered && style.hover_state.paused) {
    paused = *style.hover_state.paused;
  }
  if (flags.pressed && style.active_state.paused) {
    paused = *style.active_state.paused;
  }
  if (flags.disabled && style.disabled_state.paused) {
    paused = *style.disabled_state.paused;
  }
  return paused;
}

TimingTable
effective_timings(const Transitions &base, const Style &style, const ActiveFlags flags) noexcept {
  TimingTable table {};
  fill_timings(base, table);
  const auto apply_override = [&table](const StateStyle &state) {
    for (auto &entry : table) {
      if (!entry) {
        continue;
      }
      if (state.transition_duration) {
        entry->duration_ms = *state.transition_duration;
      }
      if (state.transition_delay) {
        entry->delay_ms = *state.transition_delay;
      }
    }
  };
  if (flags.hovered) {
    apply_override(style.hover_state);
  }
  if (flags.pressed) {
    apply_override(style.active_state);
  }
  if (flags.disabled) {
    apply_override(style.disabled_state);
  }
  return table;
}

float max_timing_ms(const TimingTable &table) noexcept {
  float result = 0.0f;
  for (const auto &entry : table) {
    if (entry) {
      result = std::max(result, entry->delay_ms + entry->duration_ms);
    }
  }
  return result;
}

bool timings_have_transition(const TimingTable &table) noexcept {
  for (const auto &entry : table) {
    if (entry && entry->duration_ms > 0.0f) {
      return true;
    }
  }
  return false;
}

/** 应用 CSS 变换，原点为元素中心。 */
void apply_css_transform(graphics::Canvas &canvas, const Rect &rect, const Transform &transform) {
  if (transform.is_identity()) {
    return;
  }
  const bool only_translate = transform.scale_x == 1.0f && transform.scale_y == 1.0f
                              && transform.rotate == 0.0f && transform.skew_x == 0.0f;
  if (only_translate) {
    canvas.translate(transform.translate_x, transform.translate_y);
    return;
  }
  const float cx = rect.center_x();
  const float cy = rect.center_y();
  canvas.translate(cx + transform.translate_x, cy + transform.translate_y);
  if (transform.rotate != 0.0f) {
    canvas.rotate(transform.rotate);
  }
  if (transform.skew_x != 0.0f) {
    constexpr float kDegToRad = 0.017453292519943295f;
    graphics::Matrix matrix {};
    matrix.skew_x = std::tan(transform.skew_x * kDegToRad);
    canvas.concat(matrix);
  }
  if (transform.scale_x != 1.0f || transform.scale_y != 1.0f) {
    canvas.scale(transform.scale_x, transform.scale_y);
  }
  canvas.translate(-cx, -cy);
}

/** 解析绝对定位尺寸与位置。 */
float resolve_length(const std::optional<Length> &length, const float base, const float fallback) {
  if (!length) {
    return fallback;
  }
  return length->percent ? base * length->value / 100.0f : length->value;
}

Rect resolve_decoration_rect(
  const VisualState &visual,
  const float parent_width,
  const float parent_height
) {
  const float left = resolve_length(visual.left, parent_width, 0.0f);
  const float right = resolve_length(visual.right, parent_width, 0.0f);
  const float top = resolve_length(visual.top, parent_height, 0.0f);
  const float bottom = resolve_length(visual.bottom, parent_height, 0.0f);
  const bool auto_width = !visual.width;
  const bool auto_height = !visual.height;
  float width =
    auto_width ?
      (visual.left && visual.right ? std::max(0.0f, parent_width - left - right) : 0.0f) :
      resolve_length(visual.width, parent_width, 0.0f);
  float height =
    auto_height ?
      (visual.top && visual.bottom ? std::max(0.0f, parent_height - top - bottom) : 0.0f) :
      resolve_length(visual.height, parent_height, 0.0f);
  float x = 0.0f;
  float y = 0.0f;
  if (visual.left) {
    x = left;
  } else if (visual.right) {
    x = parent_width - right - width;
  }
  if (visual.top) {
    y = top;
  } else if (visual.bottom) {
    y = parent_height - bottom - height;
  }
  return Rect::make_xywh(x, y, std::max(0.0f, width), std::max(0.0f, height));
}

/** 单帧关键帧采样结果。 */
struct KeySample {
  bool has_transform = false;  // 是否采样到变换
  Transform transform {};      // 变换值
  bool has_opacity = false;    // 是否采样到不透明度
  float opacity = 1.0f;        // 不透明度值
  bool has_brightness = false; // 是否采样到亮度
  float brightness = 1.0f;     // 亮度值
};

/**
 * 按已流逝时间采样关键帧，暂停或结束后不覆盖任何属性。
 * @param spec 动画描述
 * @param elapsed_us 动画已流逝时间（微秒）
 * @param paused 是否暂停
 * @param finished 是否已结束
 * @param out 采样输出
 */
void sample_keyframes(
  const Animation &spec,
  const std::uint64_t elapsed_us,
  const bool paused,
  const bool finished,
  KeySample &out
) noexcept {
  out = KeySample {};
  if (!spec.active || spec.duration_ms <= 0.0f || spec.frames.empty() || paused || finished) {
    return;
  }
  const float elapsed_ms = static_cast<float>(elapsed_us) / 1000.0f;
  const float active_ms = elapsed_ms - spec.delay_ms;
  if (active_ms < 0.0f) {
    return;
  }
  if (spec.iterations >= 0) {
    const float total_ms = spec.duration_ms * static_cast<float>(spec.iterations);
    if (active_ms >= total_ms) {
      return;
    }
  }
  const float cycle = std::fmod(active_ms, spec.duration_ms);
  const float progress = std::clamp(cycle / spec.duration_ms, 0.0f, 1.0f);
  const auto &frames = spec.frames;
  const Keyframe *first = &frames.front();
  const Keyframe *second = &frames.front();
  if (progress <= frames.front().offset) {
    first = second = &frames.front();
  } else if (progress >= frames.back().offset) {
    first = second = &frames.back();
  } else {
    for (std::size_t i = 0; i + 1 < frames.size(); ++i) {
      if (progress >= frames[i].offset && progress <= frames[i + 1].offset) {
        first = &frames[i];
        second = &frames[i + 1];
        break;
      }
    }
  }
  float local = 0.0f;
  if (second->offset > first->offset + 1.0e-6f) {
    local = (progress - first->offset) / (second->offset - first->offset);
  }
  local = spec.easing.solve(std::clamp(local, 0.0f, 1.0f));

  if (first->transform || second->transform) {
    const auto a = first->transform.value_or(Transform {});
    const auto b = second->transform.value_or(a);
    out.transform = first->transform && second->transform ? lerp_transform(a, b, local) :
                    first->transform                      ? a :
                                                            b;
    out.has_transform = true;
  }
  if (first->opacity || second->opacity) {
    const float a = first->opacity.value_or(1.0f);
    const float b = second->opacity.value_or(a);
    out.opacity = lerp_float(a, b, local);
    out.has_opacity = true;
  }
  if (first->brightness || second->brightness) {
    const float a = first->brightness.value_or(1.0f);
    const float b = second->brightness.value_or(a);
    out.brightness = lerp_float(a, b, local);
    out.has_brightness = true;
  }
}

} // namespace yuri::ui::style::detail
