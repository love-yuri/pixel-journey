//
// Created by love-yuri on 2026/1/27.
//

export module yuri.ui.components:text;

import std;
import yuri.ui.core;
import yuri.graphics;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.ui.theme;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::render;
using namespace yuri::ui::theme;

export namespace yuri::ui::components {

/** 标签文字样式。 */
struct LabelStyle {
  float font_size = 14.0f;     // 字号
  Color color = colors::black; // 文字颜色
  bool bold = false;           // 是否使用粗体字体
};

/** 标签文字角色。 */
enum class LabelRole : unsigned char {
  Display,  // 展示文字
  Title,    // 标题文字
  Body,     // 正文文字
  Caption,  // 辅助文字
  Heading1, // 一级标题预设
  Heading2, // 二级标题预设
  Heading3, // 三级标题预设
  Heading4, // 四级标题预设
  Heading5, // 五级标题预设
  Heading6, // 六级标题预设
};

/** 提供单行文本绘制和内容尺寸测量的控件。 */
class Label : public Widget, public Themed<Label, LabelStyle> {
public:
  /**
   * 创建文本控件。
   * @param text 原始文本
   * @param parent 父控件
   */
  explicit Label(std::string_view text, Widget *parent = nullptr);

  /**
   * 绘制文本。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

  /** 更新文本绘制区域和子控件布局。 */
  void layout_children() override;

  /**
   * 设置绘制内容的对齐方式。
   * @param alignment 内容对齐方式，不改变控件在父布局中的对齐
   */
  void set_context_alignment(Alignment alignment);

  /**
   * 覆盖字号并使期望尺寸失效，保留角色的主题颜色。
   * @param size 字号
   */
  void set_font_size(float size);

  /** 动态 CSS 规则离开后恢复当前主题的字号。 */
  void set_size_override(std::optional<float> size);

  /** 动态 CSS 规则离开后恢复当前角色的主题颜色。 */
  void set_color_override(std::optional<Color> color);

  /**
   * 同时设置字体面和字号。
   * @param font 用于测量和绘制的字体
   */
  void set_font(const Font &font);

  /**
   * 设置文字颜色；样式来源切换为 Custom。
   * @param color 文字颜色
   */
  void set_color(Color color);

  /**
   * 设置文字角色并按当前主题重建样式，样式来源切换为 Themed。
   * @param role 文字角色
   */
  void set_role(LabelRole role);

  /**
   * 覆盖粗体设置，保留角色字号与颜色。
   * @param bold 是否使用粗体字体
   */
  void set_bold(bool bold);

  /**
   * 设置字符间距，并使期望尺寸失效。
   * @param spacing 字符间距（逻辑像素）
   */
  void set_letter_spacing(float spacing);

  /** 获取当前文字角色。 */
  [[nodiscard]] LabelRole role() const noexcept {
    return role_;
  }

  /**
   * 生成主题文字样式，供 Themed 混入使用。
   * @param theme 主题令牌来源
   * @return 文字样式
   */
  [[nodiscard]] LabelStyle make_style(const Theme &theme) const;

  /** 应用样式快照到文本节点。 */
  void on_style_changed();

  /** 获取当前文本。 */
  [[nodiscard]] std::string_view text() const noexcept {
    return render_text_.text();
  }

  /**
   * 设置原始文本，并使期望尺寸失效。
   * @param text 原始文本
   */
  void set_text(std::string_view text);

  /**
   * 设置文本和内容对齐方式，并使期望尺寸失效。
   * @param text 原始文本
   * @param alignment 内容对齐方式
   */
  void set_text_and_alignment(std::string_view text, Alignment alignment);

protected:
  /** 测量原始文本的尺寸，不使用省略号截断后的文本。 */
  [[nodiscard]] Size measure_content() const override;

private:
  RenderText render_text_;              // 字体节点
  LabelRole role_ = LabelRole::Body;    // 文字角色
  std::optional<Font> custom_font_;     // 显式设置的字体
  std::optional<Color> color_override_; // CSS 局部颜色，不冻结主题
  std::optional<float> size_override_;  // 覆盖字号时保留角色的主题颜色
  std::optional<bool> bold_override_;   // 显式粗体覆盖
  std::optional<float> letter_spacing_; // 显式字符间距
};

Label::Label(const std::string_view text, Widget *parent) : Widget(parent), render_text_(text) {
  // 首次测量也要使用正文角色，和预览器显式设置 Body 时一致。
  restyle();
}

void Label::paint(Canvas *canvas) {
  render_text_.draw(canvas);
}

void Label::layout_children() {
  render_text_.update(local_bounds());
}

void Label::set_context_alignment(const Alignment alignment) {
  render_text_.set_alignment(alignment);
}

void Label::set_font(const Font &font) {
  custom_font_ = font;
  mark_custom();
  render_text_.set_font(font);
  mark_layout_dirty();
}

void Label::set_font_size(const float size) {
  set_size_override(size);
}

void Label::set_size_override(const std::optional<float> size) {
  if (size == size_override_) {
    return;
  }
  size_override_ = size;
  render_text_.set_font_size(size.value_or(style_.font_size));
  mark_layout_dirty();
}

void Label::set_color_override(const std::optional<Color> color) {
  if (color == color_override_) {
    return;
  }
  color_override_ = color;
  render_text_.set_color(color.value_or(style_.color));
  request_repaint();
}

void Label::set_color(const Color color) {
  mark_custom();
  render_text_.set_color(color);
  request_repaint();
}

void Label::set_role(const LabelRole role) {
  role_ = role;
  source_ = StyleSource::Themed;
  restyle();
}

void Label::set_bold(const bool bold) {
  if (bold_override_ == bold) {
    return;
  }
  bold_override_ = bold;
  Font next = render_text_.font();
  if (!custom_font_) {
    next.set_typeface((bold ? font::bold_font() : font::default_font()).typeface());
  }
  render_text_.set_font(next);
  mark_layout_dirty();
}

void Label::set_letter_spacing(const float spacing) {
  if (letter_spacing_ == spacing) {
    return;
  }
  letter_spacing_ = spacing;
  Font next = render_text_.font();
  next.set_letter_spacing(spacing);
  render_text_.set_font(next);
  mark_layout_dirty();
}

LabelStyle Label::make_style(const Theme &theme) const {
  const auto &theme_colors = theme.colors;
  const auto &metrics = theme.metrics;
  switch (role_) {
    case LabelRole::Display: return { metrics.font_display, theme_colors.text_title };
    case LabelRole::Title: return { metrics.font_title, theme_colors.text_title };
    case LabelRole::Body: return { metrics.font_body, theme_colors.text_body };
    case LabelRole::Caption: return { metrics.font_caption, theme_colors.text_muted };
    case LabelRole::Heading1: return { metrics.font_heading_1, theme_colors.text_title, true };
    case LabelRole::Heading2: return { metrics.font_heading_2, theme_colors.text_title, true };
    case LabelRole::Heading3: return { metrics.font_heading_3, theme_colors.text_title, true };
    case LabelRole::Heading4: return { metrics.font_heading_4, theme_colors.text_title, true };
    case LabelRole::Heading5: return { metrics.font_heading_5, theme_colors.text_title, true };
    case LabelRole::Heading6: return { metrics.font_heading_6, theme_colors.text_title, true };
  }
  return {};
}

void Label::on_style_changed() {
  const bool bold = bold_override_.value_or(style_.bold);
  const Font *base = &font::default_font();
  if (custom_font_) {
    base = &*custom_font_;
  } else if (bold) {
    base = &font::bold_font();
  }
  Font resolved = *base;
  resolved.set_size(size_override_.value_or(style_.font_size));
  resolved.set_letter_spacing(letter_spacing_.value_or(0.0f));
  render_text_.set_font(resolved);
  render_text_.set_color(color_override_.value_or(style_.color));
  mark_layout_dirty();
}

void Label::set_text(const std::string_view text) {
  if (render_text_.text() == text) {
    return;
  }
  render_text_.set_text(text);
  mark_layout_dirty();
}

void Label::set_text_and_alignment(const std::string_view text, const Alignment alignment) {
  render_text_.set_text_and_alignment(text, alignment);
  mark_layout_dirty();
}

Size Label::measure_content() const {
  return render_text_.measure_text();
}

} // namespace yuri::ui::components
