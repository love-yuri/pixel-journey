export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.graphics;
import yuri.ui.layout.core;
import yuri.ui.components;

using namespace yuri::ui::components;

export namespace yuri::ui::dsl {

/** 文字节点。 */
class TextNode final : public NodeBase {
public:
  /**
   * 绑定 text 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  TextNode &&text(const Source &source) && {
    bind_property<Label, &Label::set_text>(source);
    return std::move(*this);
  }

  /**
   * 绑定 color 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  TextNode &&color(const Source &source) && {
    if constexpr (std::same_as<typename Source::ValueType, std::optional<graphics::Color>>) {
      bind_property<Label, &Label::set_color_override>(source);
    } else {
      bind_property<Label, &Label::set_color>(source);
    }
    return std::move(*this);
  }

  /**
   * 绑定 size 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  TextNode &&size(const Source &source) && {
    if constexpr (std::same_as<typename Source::ValueType, std::optional<float>>) {
      bind_property<Label, &Label::set_size_override>(source);
    } else {
      bind_property<Label, &Label::set_font_size>(source);
    }
    return std::move(*this);
  }

  /**
   * 绑定 role 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  TextNode &&role(const Source &source) && {
    bind_property<Label, &Label::set_role>(source);
    return std::move(*this);
  }

  /**
   * 保存初始文字。
   * @param text 标签文字
   */
  explicit TextNode(std::string_view text);

  /**
   * 指定测量和绘制所用的字体，显式 size 优先于字体中的字号。
   * @param font 字体
   */
  TextNode &&font(const graphics::Font &font) && {
    font_ = font;
    return std::move(*this);
  }

  /**
   * 设置字号。
   * @param font_size 字号
   */
  TextNode &&size(float font_size) && noexcept;

  /**
   * 设置文字颜色。
   * @param value 文字颜色
   */
  TextNode &&color(graphics::Color value) && noexcept;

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
   * 设置是否使用粗体字体。
   * @param value 是否粗体
   */
  TextNode &&bold(bool value = true) && noexcept;

  /**
   * 设置字符间距。
   * @param value 字符间距（逻辑像素）
   */
  TextNode &&letter_spacing(float value) && noexcept;

  /**
   * 设置固定文字。
   * @param text 标签文字
   */
  TextNode &&text(const std::string_view text) && {
    unbind_property<&Label::set_text>();
    text_ = text;
    return std::move(*this);
  }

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
    return std::move(*this).text(property.map(std::move(formatter)));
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
  std::optional<graphics::Font> font_;             // 自定义字体
  std::optional<graphics::Color> color_;           // 文字颜色
  std::optional<layout::Alignment> content_align_; // 内容对齐
  std::optional<bool> bold_;                       // 粗体覆盖
  std::optional<float> letter_spacing_;            // 字符间距
  detail::RefSlot<Label> ref_;                     // 控件指针回写槽位
};

/**
 * 创建文字节点。
 * @param text 标签文字
 */
TextNode Label(std::string_view text = {});

/**
 * 创建文字绑定到属性或表达式的标签。
 * @param source 文字来源
 */
template <Observable Source>
TextNode Label(const Source &source) {
  return TextNode("").text(source);
}

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

TextNode::TextNode(const std::string_view text) : text_(text) {
}

TextNode &&TextNode::size(const float font_size) && noexcept {
  unbind_property<&Label::set_font_size>();
  font_size_ = font_size;
  return std::move(*this);
}

TextNode &&TextNode::color(const graphics::Color value) && noexcept {
  unbind_property<&Label::set_color>();
  color_ = value;
  return std::move(*this);
}

TextNode &&TextNode::content_align(const layout::Alignment alignment) && noexcept {
  content_align_ = alignment;
  return std::move(*this);
}

TextNode &&TextNode::role(const LabelRole role) && noexcept {
  unbind_property<&Label::set_role>();
  role_ = role;
  return std::move(*this);
}

TextNode &&TextNode::bold(const bool value) && noexcept {
  bold_ = value;
  return std::move(*this);
}

TextNode &&TextNode::letter_spacing(const float value) && noexcept {
  letter_spacing_ = value;
  return std::move(*this);
}

Create TextNode::take() && {
  return
    [props = take_props(),
     text = std::move(text_),
     font = std::move(font_),
     font_size = font_size_,
     color = color_,
     content_align = content_align_,
     role = role_,
     bold = bold_,
     letter_spacing = letter_spacing_,
     ref = std::move(ref_)](Widget &parent) mutable {
      auto *const self = new components::Label(text, &parent);
      if (role) {
        self->set_role(*role);
      }
      if (font) {
        self->set_font(*font);
      }
      if (font_size) {
        self->set_font_size(*font_size);
      }
      if (color) {
        self->set_color(*color);
      }
      if (content_align) {
        self->set_context_alignment(*content_align);
      }
      if (bold) {
        self->set_bold(*bold);
      }
      if (letter_spacing) {
        self->set_letter_spacing(*letter_spacing);
      }
      props.apply(*self);
      ref.assign(self);
      return self;
    };
}

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace yuri::ui::dsl
