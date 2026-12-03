export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.widgets;

export namespace ui::dsl {

/** Label 的界面描述节点。 */
class TextNode final : public NodeBase<TextNode> {
public:
  /** 保存初始文字。 */
  explicit TextNode(std::string_view text);

  /** 设置字号。 */
  TextNode &size(float font_size) noexcept;

  /** 设置文字颜色。 */
  TextNode &color(skia::SkColor color) noexcept;

  /**
   * 设置文字内容的对齐方式。
   * @param alignment 水平与垂直对齐方式
   */
  TextNode &align(layout::Alignment alignment) noexcept;

  /** 消费构建器并返回描述节点。 */
  Element take();

private:
  std::string text_;                           // 初始文字
  std::optional<float> font_size_;             // 字号
  std::optional<skia::SkColor> color_;         // 文字颜色
  std::optional<layout::Alignment> alignment_; // 内容对齐
};

/** 创建文字节点。 */
TextNode Label(std::string_view text);

} // namespace ui::dsl

namespace ui::dsl {

TextNode::TextNode(const std::string_view text) : text_(text) {
}

TextNode &TextNode::size(const float font_size) noexcept {
  font_size_ = font_size;
  return *this;
}

TextNode &TextNode::color(const skia::SkColor color) noexcept {
  color_ = color;
  return *this;
}

TextNode &TextNode::align(const layout::Alignment alignment) noexcept {
  alignment_ = alignment;
  return *this;
}

Element TextNode::take() {
  auto factory = [text = std::move(text_),
                  font_size = font_size_,
                  color = color_,
                  alignment = alignment_](const MountContext &ctx) {
    auto *const label = new widgets::Label(text, ctx.parent);
    if (font_size) label->set_font_size(*font_size);
    if (color) label->set_color(*color);
    if (alignment) label->set_context_alignment(*alignment);
    return label;
  };
  return make_element("Label", std::move(factory));
}

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace ui::dsl
