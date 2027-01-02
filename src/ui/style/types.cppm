//
// 统一原生样式描述：状态样式、过渡、关键帧动画与伪元素的数据定义。
//

export module yuri.ui.style:types;

import std;
import yuri.graphics.types;
import yuri.ui.layout.core;
import yuri.ui.animation;
import yuri.platform;

export namespace yuri::ui::style {

using graphics::Color;
using graphics::GradientStop;

/** 长度值，支持像素与百分比。 */
struct Length {
  float value = 0.0f;   // 数值
  bool percent = false; // 是否为百分比

  bool operator==(const Length &) const = default;
};

/** CSS 变换参数，原点为元素中心。 */
struct Transform {
  float translate_x = 0.0f; // 水平位移
  float translate_y = 0.0f; // 垂直位移
  float scale_x = 1.0f;     // 水平缩放
  float scale_y = 1.0f;     // 垂直缩放
  float rotate = 0.0f;      // 顺时针旋转角度
  float skew_x = 0.0f;      // 水平错切角度

  /** 是否为单位变换。 */
  [[nodiscard]] bool is_identity() const noexcept {
    return translate_x == 0.0f && translate_y == 0.0f && scale_x == 1.0f && scale_y == 1.0f
           && rotate == 0.0f && skew_x == 0.0f;
  }

  bool operator==(const Transform &) const = default;
};

/** 外阴影描述。 */
struct BoxShadow {
  float offset_x = 0.0f;     // 水平偏移
  float offset_y = 0.0f;     // 垂直偏移
  float blur = 0.0f;         // 模糊半径
  float spread = 0.0f;       // 扩散半径
  Color color = 0x00000000u; // 阴影颜色

  bool operator==(const BoxShadow &) const = default;
};

/** 线性渐变描述，角度沿用 CSS 约定：0 度朝上、90 度朝右。 */
struct LinearGradient {
  float angle = 180.0f;            // 渐变角度
  std::vector<GradientStop> stops; // 色标

  bool operator==(const LinearGradient &) const = default;
};

/** 属性过渡时序。 */
struct Transition {
  float duration_ms = 0.0f;                                       // 持续时间（毫秒）
  float delay_ms = 0.0f;                                          // 延迟（毫秒）
  animation::CubicBezier easing = animation::CubicBezier::Ease(); // 缓动曲线

  bool operator==(const Transition &other) const noexcept {
    return duration_ms == other.duration_ms && delay_ms == other.delay_ms
           && easing.x1 == other.easing.x1 && easing.y1 == other.easing.y1
           && easing.x2 == other.easing.x2 && easing.y2 == other.easing.y2;
  }
};

/** 所有可过渡属性的时序描述。 */
struct Transitions {
  std::optional<Transition> transform;
  std::optional<Transition> box_shadow;
  std::optional<Transition> filter;
  std::optional<Transition> background;
  std::optional<Transition> border_color;
  std::optional<Transition> opacity;
  std::optional<Transition> radius;
  std::optional<Transition> left;
  std::optional<Transition> right;
  std::optional<Transition> top;
  std::optional<Transition> bottom;
  std::optional<Transition> width;
  std::optional<Transition> height;
};

/** 关键帧中的一个时间点。 */
struct Keyframe {
  float offset = 0.0f;                // 0~1 时间位置
  std::optional<Transform> transform; // 变换
  std::optional<float> opacity;       // 不透明度
  std::optional<float> brightness;    // 亮度倍数
};

/** 关键帧动画描述。帧列表由编译期按 offset 排好序。 */
struct Animation {
  bool active = false;                                              // 是否启用
  std::vector<Keyframe> frames;                                     // 关键帧
  float duration_ms = 0.0f;                                         // 单轮时长
  float delay_ms = 0.0f;                                            // 延迟
  animation::CubicBezier easing = animation::CubicBezier::Linear(); // 缓动
  int iterations = 1;                                               // 迭代次数，-1 无限循环
};

/**
 * 单个交互状态下的样式覆盖。未设置的字段沿用下层状态。
 *
 * 支持需求中的链式写法：
 * @code
 * style.hover().translate_y(-6).scale(1.03).brightness(1.08);
 * @endcode
 */
struct StateStyle {
  std::optional<Color> bg;                       // 纯色背景
  std::optional<LinearGradient> bg_gradient;     // 渐变背景
  std::optional<float> radius_px;                // 圆角半径
  std::optional<float> border_w;                 // 边框宽度
  std::optional<Color> border_c;                 // 边框颜色
  std::optional<Transform> tf;                   // 变换
  std::optional<std::vector<BoxShadow>> shadows; // 阴影列表
  std::optional<float> bright;                   // 亮度滤镜
  std::optional<float> alpha;                    // 元素不透明度
  std::optional<Length> left_pos;                // 绝对定位左边距（伪元素）
  std::optional<Length> right_pos;               // 绝对定位右边距
  std::optional<Length> top_pos;                 // 绝对定位上边距
  std::optional<Length> bottom_pos;              // 绝对定位下边距
  std::optional<Length> width_len;               // 宽度（伪元素）
  std::optional<Length> height_len;              // 高度（伪元素）
  std::optional<bool> paused;                    // 关键帧动画暂停状态
  std::optional<float> transition_duration;      // 覆盖所有过渡的持续时间
  std::optional<float> transition_delay;         // 覆盖所有过渡的延迟

  StateStyle &background(Color color) noexcept {
    bg = color;
    bg_gradient.reset();
    return *this;
  }

  StateStyle &gradient(LinearGradient gradient) {
    bg_gradient = std::move(gradient);
    return *this;
  }

  StateStyle &radius(float value) noexcept {
    radius_px = value;
    return *this;
  }

  StateStyle &border(Color color, float width) noexcept {
    border_c = color;
    border_w = width;
    return *this;
  }

  StateStyle &transform(Transform value) noexcept {
    tf = value;
    return *this;
  }

  StateStyle &translate(float x, float y) noexcept {
    tf = tf.value_or(Transform {});
    tf->translate_x = x;
    tf->translate_y = y;
    return *this;
  }

  StateStyle &translate_x(float value) noexcept {
    tf = tf.value_or(Transform {});
    tf->translate_x = value;
    return *this;
  }

  StateStyle &translate_y(float value) noexcept {
    tf = tf.value_or(Transform {});
    tf->translate_y = value;
    return *this;
  }

  StateStyle &scale(float value) noexcept {
    return scale(value, value);
  }

  StateStyle &scale(float x, float y) noexcept {
    tf = tf.value_or(Transform {});
    tf->scale_x = x;
    tf->scale_y = y;
    return *this;
  }

  StateStyle &rotate(float degrees) noexcept {
    tf = tf.value_or(Transform {});
    tf->rotate = degrees;
    return *this;
  }

  StateStyle &skew_x(float degrees) noexcept {
    tf = tf.value_or(Transform {});
    tf->skew_x = degrees;
    return *this;
  }

  StateStyle &box_shadow(std::vector<BoxShadow> list) {
    shadows = std::move(list);
    return *this;
  }

  StateStyle &brightness(float value) noexcept {
    bright = value;
    return *this;
  }

  StateStyle &opacity(float value) noexcept {
    alpha = value;
    return *this;
  }

  StateStyle &position_left(Length value) noexcept {
    left_pos = value;
    return *this;
  }

  StateStyle &position_right(Length value) noexcept {
    right_pos = value;
    return *this;
  }

  StateStyle &position_top(Length value) noexcept {
    top_pos = value;
    return *this;
  }

  StateStyle &position_bottom(Length value) noexcept {
    bottom_pos = value;
    return *this;
  }

  StateStyle &width(Length value) noexcept {
    width_len = value;
    return *this;
  }

  StateStyle &height(Length value) noexcept {
    height_len = value;
    return *this;
  }

  StateStyle &animation_paused(bool value) noexcept {
    paused = value;
    return *this;
  }

  StateStyle &transition_duration_override(float ms) noexcept {
    transition_duration = ms;
    return *this;
  }

  StateStyle &transition_delay_override(float ms) noexcept {
    transition_delay = ms;
    return *this;
  }
};

/** 伪元素样式（::before / ::after）。 */
struct DecorationStyle {
  bool present = false;        // content 是否声明
  StateStyle base;             // 默认样式
  StateStyle hover;            // 宿主悬停样式
  StateStyle active;           // 宿主按下样式
  StateStyle disabled;         // 宿主禁用样式
  bool inherit_radius = false; // border-radius: inherit
  Transitions transitions;     // 伪元素过渡时序
};

/** 一个元素在某一交互状态下的完整样式覆盖。 */

/**
 * 统一原生样式描述。可以通过链式方法构建，也可以由 yuc 的 Style IR 直接生成。
 */
struct Style {
  StateStyle base;                                                                  // 默认状态
  StateStyle hover_state;                                                           // 悬停
  StateStyle active_state;                                                          // 按下
  StateStyle focus_state;                                                           // 聚焦（预留）
  StateStyle disabled_state;                                                        // 禁用
  Transitions transitions;                                                          // 默认过渡
  std::vector<Animation> animations;                                                // 关键帧动画
  DecorationStyle before_decoration;                                                // ::before
  DecorationStyle after_decoration;                                                 // ::after
  layout::Insets padding_value {};                                                  // 内容内边距
  layout::HorizontalAlignment justify_value = layout::HorizontalAlignment::Stretch; // 主轴对齐
  layout::VerticalAlignment align_value = layout::VerticalAlignment::Stretch;       // 交叉轴对齐
  bool overflow_value = false;                       // overflow: hidden
  std::optional<platform::CursorShape> cursor_value; // 鼠标指针形状
  bool reduced_motion_disable_animation = false;     // 减少动态效果时禁用动画
  bool reduced_motion_disable_transition = false;    // 减少动态效果时禁用过渡

  StateStyle &normal() noexcept {
    return base;
  }

  StateStyle &hover() noexcept {
    return hover_state;
  }

  StateStyle &active() noexcept {
    return active_state;
  }

  StateStyle &focus() noexcept {
    return focus_state;
  }

  StateStyle &disabled() noexcept {
    return disabled_state;
  }

  Style &padding(layout::Insets value) noexcept {
    padding_value = value;
    return *this;
  }

  Style &justify(layout::HorizontalAlignment value) noexcept {
    justify_value = value;
    return *this;
  }

  Style &align(layout::VerticalAlignment value) noexcept {
    align_value = value;
    return *this;
  }

  Style &overflow_hidden(bool value = true) noexcept {
    overflow_value = value;
    return *this;
  }

  Style &cursor(platform::CursorShape value) noexcept {
    cursor_value = value;
    return *this;
  }

  Style &cursor_default() noexcept {
    return cursor(platform::CursorShape::Arrow);
  }

  Style &cursor_pointer() noexcept {
    return cursor(platform::CursorShape::Hand);
  }

  Style &cursor_text() noexcept {
    return cursor(platform::CursorShape::IBeam);
  }

  Style &cursor_move() noexcept {
    return cursor(platform::CursorShape::Move);
  }

  Style &cursor_not_allowed() noexcept {
    return cursor(platform::CursorShape::NotAllowed);
  }

  Style &transition_transform(Transition value) noexcept {
    transitions.transform = value;
    return *this;
  }

  Style &transition_box_shadow(Transition value) noexcept {
    transitions.box_shadow = value;
    return *this;
  }

  Style &transition_filter(Transition value) noexcept {
    transitions.filter = value;
    return *this;
  }

  Style &transition_background(Transition value) noexcept {
    transitions.background = value;
    return *this;
  }

  Style &transition_border_color(Transition value) noexcept {
    transitions.border_color = value;
    return *this;
  }

  Style &transition_opacity(Transition value) noexcept {
    transitions.opacity = value;
    return *this;
  }

  Style &transition_radius(Transition value) noexcept {
    transitions.radius = value;
    return *this;
  }

  Style &add_animation(Animation value) {
    animations.push_back(std::move(value));
    return *this;
  }

  Style &before(DecorationStyle value) {
    before_decoration = std::move(value);
    return *this;
  }

  Style &after(DecorationStyle value) {
    after_decoration = std::move(value);
    return *this;
  }

  Style &disable_animation_on_reduced_motion(bool value = true) noexcept {
    reduced_motion_disable_animation = value;
    return *this;
  }

  Style &disable_transition_on_reduced_motion(bool value = true) noexcept {
    reduced_motion_disable_transition = value;
    return *this;
  }
};

/**
 * 查询系统是否要求减少动态效果。Windows 读取系统“显示动画”设置，其它平台读取
 * YURI_REDUCED_MOTION 环境变量，可由 set_prefers_reduced_motion 覆盖。
 */
[[nodiscard]] bool prefers_reduced_motion();

/**
 * 覆盖系统减少动态效果偏好，传入空值恢复读取系统设置。
 * @param value 强制值
 */
void set_prefers_reduced_motion(std::optional<bool> value);

/** 调试快照使用的强制交互状态。 */
enum class DebugState : std::uint8_t {
  Normal,   // 默认状态
  Hover,    // 强制悬停
  Active,   // 强制按下（同时视为悬停）
  Disabled, // 强制禁用
};

/**
 * 设置全局样式调试状态，覆盖 StyleBox 的真实悬停/按下/启用状态；
 * 主要用于无窗口快照与调试，传空值恢复正常交互。
 * @param state 强制状态，空值表示关闭调试覆盖
 */
void set_style_debug_state(std::optional<DebugState> state);

/** 获取当前全局样式调试状态。 */
[[nodiscard]] std::optional<DebugState> style_debug_state();

/**
 * 以链式 lambda 构建样式，供生成代码和手写 C++ 使用。
 * @param build 接收可写样式对象的构建函数
 * @return 构建完成的样式
 */
template <typename Build>
Style build_style(Build &&build) {
  Style style;
  std::forward<Build>(build)(style);
  return style;
}

} // namespace yuri::ui::style
