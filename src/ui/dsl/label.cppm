export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.layout.core;
import yuri.ui.components;

using namespace yuri::ui::components;

export namespace yuri::ui::dsl {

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
  TextNode &&color(yuri::graphics::Color value) && noexcept;

  /**
   * 设置文字在标签内的对齐方式。
   * @param alignment 水平与垂直对齐方式
   */
  TextNode &&content_align(layout::Alignment alignment) && noexcept;

  /**
   * 设置label角色
   * @param role label角色
   */
  TextNode &&role(LabelRole role) && noexcept;

  /**
   * 把文字绑定到字符串属性。
   * @param property 属性来源，生命周期须长于控件
   */
  TextNode &&text(Property<std::string> &property) &&;

  /**
   * 把文字绑定到任意属性，并用格式化函数转换属性值。
   * @tparam T 属性值类型
   * @tparam Formatter 格式化函数类型
   * @param property 属性来源，生命周期须长于控件
   * @param formatter 将属性值转换为文字的格式化函数
   */
  template <typename T, typename Formatter>
    requires std::invocable<Formatter &, const T &>
             && std::convertible_to<std::invoke_result_t<Formatter &, const T &>, std::string_view>
  TextNode &&text(Property<T> &property, Formatter formatter) && {
    return std::move(*this).bind([&property,
                                  formatter = std::move(formatter)](Widget &widget) mutable {
      auto *const label = static_cast<Label *>(&widget);
      return property.bind([label, formatter = std::move(formatter)](const T &value) mutable {
        label->set_text(std::invoke(formatter, value));
      });
    });
  }

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<Label> T>
  TextNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::string text_;                               // 初始文字
  std::optional<LabelRole> role_;                  // label 角色
  std::optional<float> font_size_;                 // 字号
  std::optional<yuri::graphics::Color> color_;     // 文字颜色
  std::optional<layout::Alignment> content_align_; // 内容对齐
  detail::RefSlot<Label> ref_;                     // 控件指针回写槽位
};

/**
 * 创建文字节点。
 * @param text 标签文字
 */
TextNode Label(std::string_view text);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

TextNode::TextNode(const std::string_view text) : text_(text) {
}

TextNode &&TextNode::size(const float font_size) && noexcept {
  font_size_ = font_size;
  return std::move(*this);
}

TextNode &&TextNode::color(const yuri::graphics::Color value) && noexcept {
  color_ = value;
  return std::move(*this);
}

TextNode &&TextNode::content_align(const layout::Alignment alignment) && noexcept {
  content_align_ = alignment;
  return std::move(*this);
}

TextNode &&TextNode::role(const LabelRole role) && noexcept {
  role_ = role;
  return std::move(*this);
}

TextNode &&TextNode::text(Property<std::string> &property) && {
  return std::move(*this).bind([&property](Widget &widget) {
    const auto ptr = static_cast<components::Label *>(&widget);
    auto ref = function_ref<void(std::string_view)>::from<&Label::set_text>(ptr);
    return property.bind(ref);
  });
}

Create TextNode::take() && {
  return [props = take_props(),
          text = std::move(text_),
          font_size = font_size_,
          color = color_,
          content_align = content_align_,
          role = role_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Label(text, &parent);
    if (font_size) self->set_font_size(*font_size);
    if (color) self->set_color(*color);
    if (content_align) self->set_context_alignment(*content_align);
    if (role) self->set_role(*role);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace yuri::ui::dsl
