//
// Created by love-yuri on 2026/1/27.
//

export module yuri.ui.widgets:text;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.render;

using namespace skia;
using namespace ui::layout;
using namespace ui::render;

export namespace ui::widgets {

/** 提供单行文本绘制和内容尺寸测量的控件。 */
class Text : public Widget {
public:
  /**
   * 创建文本控件。
   * @param text 原始文本
   * @param parent 父控件
   */
  explicit Text(std::string_view text, Widget *parent = nullptr);

  /**
   * 绘制文本。
   * @param canvas 目标画布
   */
  void paint(SkCanvas *canvas) override;

  /** 更新文本绘制区域和子控件布局。 */
  void layout_children() override;

  /**
   * 设置绘制内容的对齐方式。
   * @param alignment 内容对齐方式，不改变控件在父布局中的对齐
   */
  void set_alignment(Alignment alignment);

  /**
   * 设置字号，并使期望尺寸失效。
   * @param size 字号
   */
  void set_font_size(float size);

  /**
   * 设置文字颜色。
   * @param color 文字颜色
   */
  void set_color(SkColor color);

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
  [[nodiscard]] SkSize measure_content() const override;

private:
  RenderText render_text_; // 字体节点
};

Text::Text(const std::string_view text, Widget *parent) : Widget(parent), render_text_(text) {
}

void Text::paint(SkCanvas *canvas) {
  render_text_.draw(canvas);
}

void Text::layout_children() {
  render_text_.update(local_bounds());
  Widget::layout_children();
}

void Text::set_alignment(const Alignment alignment) {
  render_text_.set_alignment(alignment);
}

void Text::set_font_size(const float size) {
  render_text_.set_font_size(size);
  mark_layout_dirty();
}

void Text::set_color(const SkColor color) {
  render_text_.set_color(color);
}

void Text::set_text(const std::string_view text) {
  if (render_text_.text() == text) return;
  render_text_.set_text(text);
  mark_layout_dirty();
}

void Text::set_text_and_alignment(const std::string_view text, const Alignment alignment) {
  render_text_.set_text_and_alignment(text, alignment);
  mark_layout_dirty();
}

SkSize Text::measure_content() const {
  return render_text_.measure_text();
}

} // namespace ui::widgets
