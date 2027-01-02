//
// Created by yuri on 2026/1/14.
//
module;

export module yuri.ui.components:button;

import std;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.ui.theme;
import yuri.graphics;
import yuri.ui.core;
import yuri.core;

using namespace yuri::ui::render;
using namespace yuri::ui::layout;
using namespace yuri::ui::theme;
using namespace yuri::graphics;

export namespace yuri::ui::components {

/** 按钮的交互状态。 */
enum class ButtonState : unsigned char {
  Normal,   // 默认状态
  Hovered,  // 悬停状态
  Pressed,  // 按下状态
  Disabled, // 禁用状态
};

/** 按钮外观变体。 */
enum class ButtonVariant : unsigned char {
  Default, // 默认（次操作）
  Primary, // 主操作
  Ghost,   // 幽灵（透明底）
};

/** 一个状态下的完整按钮样式，颜色和内容度量具有相同的状态作用域。 */
struct ButtonStyle {
  constexpr static float kMinWidth = 80.0f;  // 默认最小宽度，属于布局约束
  constexpr static float kMinHeight = 32.0f; // 默认最小高度，属于布局约束

  Color background = 0xfffbfbfb;  // 背景色
  Color border = 0xffd1d1d1;      // 边框色
  Color foreground = 0xff1a1a1a;  // 前景色
  Insets padding { 12.0f, 6.0f }; // 内容内边距
  float border_width = 1.0f;      // 边框宽度，零表示不绘制边框
  float radius = 4.0f;            // 圆角半径
  float visual_inset = 0.0f;      // 背景和边框相对控件边界的内缩，不改变内容与命中区
  float font_size = 14.0f;        // 文字字号
  float scale = 1.f;              // 状态视觉缩放，不影响布局和命中
  float scale_duration = 0.f;     // 缩放过渡时长，单位毫秒

  /** 比较完整样式，避免重复请求同一动画目标。 */
  bool operator==(const ButtonStyle &) const = default;
};

/** 按钮四种状态的完整样式，各状态独立保存所有属性。 */
struct ButtonStyles {
  // 默认样式
  ButtonStyle normal {};

  // 悬停样式
  ButtonStyle hovered {
    .background = 0xfff3f3f3,
    .border = 0xffb5b5b5,
  };

  // 按下样式
  ButtonStyle pressed {
    .background = 0xffeaeaea,
    .border = 0xffc4c4c4,
    .foreground = 0xff606060,
  };

  // 禁用样式
  ButtonStyle disabled {
    .background = 0xfff5f5f5,
    .border = 0xffe3e3e3,
    .foreground = 0xffa0a0a0,
  };

  /**
   * 取得指定状态的完整样式，不在状态之间级联。
   * @param state 当前交互状态
   * @return 对应状态的样式引用
   */
  [[nodiscard]] ButtonStyle &for_state(ButtonState state) noexcept;

  /**
   * 取得指定状态的只读样式。
   * @param state 当前交互状态
   * @return 对应状态的样式引用
   */
  [[nodiscard]] const ButtonStyle &for_state(ButtonState state) const noexcept;
};

/**
 * 创建指定变体的四态按钮样式快照。
 * @param variant 按钮外观变体
 * @param theme 主题令牌来源
 * @return 按钮各个交互状态的样式
 */
ButtonStyles make_button_styles(ButtonVariant variant, const Theme &theme);

/** 使用独立样式对象描述外观的按钮；继承 MouseWidget 获得悬停和点击。 */
class Button : public TransformWidget<MouseWidget> {
public:
  Signal<> clicked; // 点击事件

  /**
   * 创建按钮，按内容期望尺寸设置初始手动几何。
   * @param text 按钮文字
   * @param parent 父控件
   */
  explicit Button(std::string_view text, Widget *parent = nullptr);

  /** 获取当前样式的只读引用；复制后修改，再通过 set_style 应用。 */
  [[nodiscard]] inline const ButtonStyles &style() const noexcept {
    return style_;
  }

  /**
   * 应用样式并更新本地内容区域和期望尺寸，保留调用者设置的尺寸约束。
   * 样式来源切换为 Custom，之后不再跟随主题。
   * @param style 四种状态的按钮样式
   */
  void set_style(const ButtonStyles &style);

  /**
   * 设置外观变体并按当前主题重建样式，样式来源切换为 Themed。
   * @param variant 外观变体
   */
  void set_variant(ButtonVariant variant);

  /** 获取当前外观变体。 */
  [[nodiscard]] ButtonVariant variant() const noexcept {
    return variant_;
  }

  /**
   * 设置样式覆盖回调，在主题生成样式后逐状态调整。
   * @param callback 覆盖回调，接收待调整样式与当前主题
   */
  void set_style_override(std::function<void(ButtonStyles &, const Theme &)> callback);

  /**
   * 绘制按钮背景、边框和文字。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

  /** 更新背景、边框和带内边距的文字区域。 */
  void layout_children() override;

  /**
   * 设置按钮是否允许交互，并更新对应状态的样式。
   * @param enabled 是否允许交互
   */
  void set_enabled(bool enabled) override;

  /** 根据启用、悬停和按下标记取得当前状态。 */
  [[nodiscard]] ButtonState state() const noexcept;

  /**
   * 返回按钮文本
   */
  [[nodiscard]] std::string_view text() const noexcept {
    return render_text_.text();
  }

  /**
   * 设置按钮文本
   * @param text 文本
   */
  void set_text(std::string_view text);

  /**
   * 设置文字在内容区域内的对齐方式。
   * @param alignment 文字的水平和垂直对齐方式
   */
  void set_text_alignment(Alignment alignment);

protected:
  RenderText render_text_;                                      // 文字节点
  RenderBorder render_border_ {};                               // border节点
  RenderBackground render_bg_ {};                               // background节点
  ButtonStyles style_;                                          // 四种状态的独立样式快照
  ButtonVariant variant_ = ButtonVariant::Default;              // 外观变体
  StyleSource source_ = StyleSource::Themed;                    // 样式来源
  std::function<void(ButtonStyles &, const Theme &)> override_; // 样式覆盖回调

  /** 按当前变体与主题重建样式快照。 */
  void restyle();

  /** 主题变更时重建样式，Custom 来源保持不变。 */
  void on_theme_changed();

  /** 应用当前状态的完整样式，并统一更新本地内容区域。 */
  void update_visual_state();

  /** 测量所有交互状态的最大内容尺寸，避免悬停和按下时引起布局跳动。 */
  [[nodiscard]] Size measure_content() const override;

  /** 鼠标进入时更新悬停样式。 */
  void on_mouse_enter(float x, float y) override;

  /** 鼠标移出时恢复默认样式，按下记录保留以支持移回后完成点击。 */
  void on_mouse_leave(float x, float y) override;

  /**
   * 记录按钮内的左键按下并显示按下样式；禁用的按钮不拦截事件。
   * @return 左键被记录时为真，外层控件不再收到这次按下
   */
  bool on_mouse_press(MouseButton button, float x, float y) override;

  /**
   * 结束按下状态，仅在按钮内松开有效的按下操作时触发点击。
   * @return 左键的松开为真，外层控件不再收到这次松开
   */
  bool on_mouse_release(MouseButton button, float x, float y) override;

  /** 取消手势时恢复按钮外观，不触发点击。 */
  void on_mouse_cancel(MouseButton) override {
    update_visual_state();
  }

private:
  Insets applied_padding_;             // 已应用的内容内边距
  float applied_border_width_ = -1.0f; // 已应用的边框宽度，负值表示未应用
  float applied_visual_inset_ = -1.0f; // 已应用的可见区域内缩，负值表示未应用
  float applied_font_size_ = -1.0f;    // 已应用的字号，负值表示未应用
  Connection theme_conn_;              // 主题订阅连接，最后析构
};

inline ButtonStyle &ButtonStyles::for_state(const ButtonState state) noexcept {
  switch (state) {
    case ButtonState::Hovered: return hovered;
    case ButtonState::Pressed: return pressed;
    case ButtonState::Disabled: return disabled;
    case ButtonState::Normal: return normal;
  }
  return normal;
}

inline const ButtonStyle &ButtonStyles::for_state(const ButtonState state) const noexcept {
  switch (state) {
    case ButtonState::Hovered: return hovered;
    case ButtonState::Pressed: return pressed;
    case ButtonState::Disabled: return disabled;
    case ButtonState::Normal: return normal;
  }
  return normal;
}

ButtonStyles make_button_styles(const ButtonVariant variant, const Theme &theme) {
  const auto &theme_colors = theme.colors;
  const auto &metrics = theme.metrics;

  ButtonStyle normal {
    .background = theme_colors.surface,
    .border = theme_colors.border,
    .foreground = theme_colors.text_title,
    .padding = metrics.pad_control,
    .border_width = 1.0f,
    .radius = metrics.radius,
  };
  switch (variant) {
    case ButtonVariant::Default: break;
    case ButtonVariant::Primary:
      normal.background = theme_colors.accent;
      normal.border = colors::transparent;
      normal.foreground = theme_colors.accent_fg;
      normal.border_width = 0.0f;
      break;
    case ButtonVariant::Ghost:
      normal.background = colors::transparent;
      normal.border = colors::transparent;
      normal.border_width = 0.0f;
      break;
  }

  ButtonStyles styles { normal, normal, normal, normal };
  if (variant == ButtonVariant::Primary) {
    styles.hovered.background = theme_colors.accent_hover;
    styles.pressed.background = theme_colors.accent_pressed;
  } else {
    styles.hovered.background = theme_colors.surface_hover;
    styles.pressed.background = theme_colors.surface_pressed;
  }
  styles.disabled.background = theme_colors.disabled_bg;
  styles.disabled.foreground = theme_colors.disabled_fg;
  return styles;
}

Button::Button(const std::string_view text, Widget *parent) :
  TransformWidget(parent), style_(make_button_styles(ButtonVariant::Default, theme::theme())) {
  render_text_.set_text_and_alignment(text, Alignment::Center);

  // 更新初始样式
  update_visual_state();

  // 初始尺寸包含文字、内边距和边框，布局中也保留默认最小尺寸。
  set_min_size(ButtonStyle::kMinWidth, ButtonStyle::kMinHeight);
  const auto desired = desired_size();
  resize(desired.width, desired.height);

  // 订阅主题变更，连接句柄最后析构，保证先于其他成员断开
  theme_conn_ = theme_changed().connect([this](const Theme &) {
    on_theme_changed();
  });
}

void Button::set_style(const ButtonStyles &style) {
  style_ = style;
  source_ = StyleSource::Custom;
  mark_layout_dirty();
  update_visual_state();
}

void Button::set_variant(const ButtonVariant variant) {
  variant_ = variant;
  source_ = StyleSource::Themed;
  restyle();
}

void Button::set_style_override(std::function<void(ButtonStyles &, const Theme &)> callback) {
  override_ = std::move(callback);
  restyle();
}

void Button::restyle() {
  style_ = make_button_styles(variant_, theme::theme());
  if (override_) {
    override_(style_, theme::theme());
  }
  mark_layout_dirty();
  update_visual_state();
}

void Button::on_theme_changed() {
  if (source_ == StyleSource::Custom) {
    return;
  }
  restyle();
}

void Button::set_text(const std::string_view text) {
  if (render_text_.text() == text) {
    return;
  }
  render_text_.set_text(text);
  mark_layout_dirty();
}

void Button::set_text_alignment(const Alignment alignment) {
  render_text_.set_alignment(alignment);
}

Size Button::measure_content() const {
  if (layout_) {
    return Widget::measure_content();
  }
  auto size = Size::make_empty();
  static constexpr auto state_list = {
    ButtonState::Normal,
    ButtonState::Hovered,
    ButtonState::Pressed,
    ButtonState::Disabled,
  };

  for (const auto state : state_list) {
    const auto &style = style_.for_state(state);
    const auto text = render_text_.measure_text(style.font_size);
    size.set(
      std::max(
        size.width, text.width + style.padding.left + style.padding.right + 2.f * style.border_width
      ),
      std::max(
        size.height,
        text.height + style.padding.top + style.padding.bottom + 2.f * style.border_width
      )
    );
  }
  return size;
}

void Button::paint(Canvas *canvas) {
  render_bg_.draw(canvas);
  render_border_.draw(canvas);
  render_text_.draw(canvas);
}

void Button::layout_children() {
  const auto &style = style_.for_state(state());
  render_text_.update(
    Rect::make_xywh(
      style.padding.left + style.border_width,
      style.padding.top + style.border_width,
      std::max(0.0f, width_ - style.padding.left - style.padding.right - 2.0f * style.border_width),
      std::max(0.0f, height_ - style.padding.top - style.padding.bottom - 2.0f * style.border_width)
    )
  );
  // 命中区仍是控件完整边界；背景和边框可单独内缩，避免大触控区出现同样大的可见反馈。
  const auto inset = std::clamp(style.visual_inset, 0.0f, std::min(width_, height_) * 0.5f);
  const auto visual = Rect::make_xywh(
    inset, inset, std::max(0.0f, width_ - 2.0f * inset), std::max(0.0f, height_ - 2.0f * inset)
  );
  render_bg_.update(visual);
  render_border_.update(visual);
  if (layout_) {
    Widget::layout_children();
  }
}

void Button::set_enabled(const bool enabled) {
  if (enabled_ == enabled) {
    return;
  }

  Widget::set_enabled(enabled);
  update_visual_state();
}

inline ButtonState Button::state() const noexcept {
  if (!enabled_) {
    return ButtonState::Disabled;
  }

  if (is_pressed(MouseButton::Left) && is_hovered()) {
    return ButtonState::Pressed;
  }
  return is_hovered() ? ButtonState::Hovered : ButtonState::Normal;
}

void Button::update_visual_state() {
  auto &next_style = style_.for_state(state());
  animate_visual_scale(next_style.scale, next_style.scale_duration);

  // 几何属性与颜色属性分离，仅几何变化时重新布局内容区域
  const bool geometry_changed =
    next_style.padding != applied_padding_ || next_style.border_width != applied_border_width_
    || next_style.visual_inset != applied_visual_inset_
    || next_style.font_size != applied_font_size_;
  applied_padding_ = next_style.padding;
  applied_border_width_ = next_style.border_width;
  applied_visual_inset_ = next_style.visual_inset;
  applied_font_size_ = next_style.font_size;

  // bg
  render_bg_.set_color(next_style.background);
  render_bg_.radius = &next_style.radius;

  // border
  render_border_.setColor(next_style.border);
  render_border_.setWidth(next_style.border_width);
  render_border_.radius = &next_style.radius;

  // text
  render_text_.set_color(next_style.foreground);
  render_text_.set_font_size(next_style.font_size);

  // 重新布局
  if (geometry_changed) {
    layout_children();
  }
}

void Button::on_mouse_enter(const float x, const float y) {
  update_visual_state();
}

void Button::on_mouse_leave(const float x, const float y) {
  update_visual_state();
}

bool Button::on_mouse_press(const MouseButton button, const float x, const float y) {
  if (button != MouseButton::Left || !enabled_) {
    return false;
  }

  update_visual_state();
  return true;
}

bool Button::on_mouse_release(const MouseButton button, const float x, const float y) {
  if (button != MouseButton::Left) {
    return false;
  }

  update_visual_state();

  if (enabled_ && is_hovered()) {
    clicked.emit();
  }
  return true;
}

} // namespace yuri::ui::components
