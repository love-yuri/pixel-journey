export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.widgets;

export namespace ui::dsl {

/** 文字节点。 */
class TextNode final : public NodeBase {
public:
  /**
   * 保存初始文字。
   * @param text 标签文字
   */
  explicit TextNode(std::string_view text);

  /**
   * 设置字号。
   * @param font_size 字号
   */
  TextNode &&size(float font_size) && noexcept;

  /**
   * 设置文字颜色。
   * @param value 文字颜色
   */
  TextNode &&color(skia::SkColor value) && noexcept;

  /**
   * 设置文字在标签内的对齐方式。
   * @param alignment 水平与垂直对齐方式
   */
  TextNode &&context_alignment(layout::Alignment alignment) && noexcept;

  /**
   * 设置文字内容的对齐方式，等同于 context_alignment。
   * @param alignment 水平与垂直对齐方式
   */
  TextNode &&align(layout::Alignment alignment) && noexcept;

  /**
   * 设置label角色
   * @param role label角色
   */
  TextNode &&role(widgets::LabelRole role) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<widgets::Label> T>
  TextNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::string text_;                                    // 初始文字
  std::optional<widgets::LabelRole> role_;              // label 角色
  std::optional<float> font_size_;                      // 字号
  std::optional<skia::SkColor> color_;                  // 文字颜色
  std::optional<layout::Alignment> context_alignment_;  // 内容对齐
  detail::RefSlot<widgets::Label> ref_;                 // 控件指针回写槽位
};

/**
 * 创建文字节点。
 * @param text 标签文字
 */
TextNode Label(std::string_view text);

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

TextNode::TextNode(const std::string_view text) : text_(text) {
}

TextNode &&TextNode::size(const float font_size) && noexcept {
  font_size_ = font_size;
  return std::move(*this);
}

TextNode &&TextNode::color(const skia::SkColor value) && noexcept {
  color_ = value;
  return std::move(*this);
}

TextNode &&TextNode::context_alignment(const layout::Alignment alignment) && noexcept {
  context_alignment_ = alignment;
  return std::move(*this);
}

TextNode &&TextNode::align(const layout::Alignment alignment) && noexcept {
  return std::move(*this).context_alignment(alignment);
}

TextNode &&TextNode::role(widgets::LabelRole role) && noexcept {
  role_ = role;
  return std::move(*this);
}

Create TextNode::take() && {
  return [props = take_props(),
          text = std::move(text_),
          font_size = font_size_,
          color = color_,
          context_alignment = context_alignment_,
          role = role_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new widgets::Label(text, &parent);
    if (font_size) self->set_font_size(*font_size);
    if (color) self->set_color(*color);
    if (context_alignment) self->set_context_alignment(*context_alignment);
    if (role) self->set_role(*role);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace ui::dsl
