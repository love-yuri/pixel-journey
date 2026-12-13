export module yuri.ui.dsl:border;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.layout.core;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 卡片容器节点，最多容纳一个子节点。 */
class BorderNode final : public NodeBase {
public:
  /**
   * 设置背景颜色。
   * @param value 背景颜色
   */
  BorderNode &&background(yuri::graphics::Color value) && noexcept;

  /**
   * 设置边框颜色和宽度。
   * @param color 边框颜色
   * @param width 非负的边框宽度，0 表示不绘制边框
   */
  BorderNode &&border(yuri::graphics::Color color, float width = 1.0f) && noexcept;

  /**
   * 设置圆角半径。
   * @param value 圆角半径
   */
  BorderNode &&radius(float value) && noexcept;

  /**
   * 设置内边距。
   * @param lr 左右内边距
   * @param tb 上下内边距
   */
  BorderNode &&padding(float lr, float tb) && noexcept;

  /**
   * 设置内边距。
   * @param v 所有边距
   */
  BorderNode &&padding(float v) && noexcept;

  /**
   * 设置卡片的唯一子节点。
   * @param items 可消费的子节点或创建函数
   */
  template <Buildable... Ts>
    requires(sizeof...(Ts) <= 1)
  BorderNode &&children(Ts &&...items) && {
    if constexpr (sizeof...(Ts) == 1) {
      if (child_) {
        throw std::logic_error("Border 只能包含一个子节点");
      }
      ((child_ = detail::to_create(std::forward<Ts>(items))), ...);
    }
    return std::move(*this);
  }

  /**
   * 从动态列表设置卡片的子节点，列表最多包含一项。
   * @param items 子控件创建函数
   */
  BorderNode &&children(std::vector<Create> items) &&;

  /**
   * 整个子树创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Border> T>
  BorderNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<yuri::graphics::Color> color_;        // 背景颜色
  std::optional<yuri::graphics::Color> border_color_; // 边框颜色
  std::optional<float> border_width_;                 // 边框宽度
  std::optional<float> radius_;                       // 圆角半径
  std::optional<layout::Insets> padding_;             // 内边距
  Create child_;                                      // 可选子控件的创建函数
  detail::RefSlot<components::Border> ref_;           // 控件指针回写槽位
};

/** 创建卡片容器节点。 */
BorderNode Border();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

BorderNode &&BorderNode::background(const yuri::graphics::Color value) && noexcept {
  color_ = value;
  return std::move(*this);
}

BorderNode &&BorderNode::border(const yuri::graphics::Color color, const float width) && noexcept {
  border_color_ = color;
  border_width_ = width;
  return std::move(*this);
}

BorderNode &&BorderNode::radius(const float value) && noexcept {
  radius_ = value;
  return std::move(*this);
}

BorderNode &&BorderNode::padding(const float lr, const float tb) && noexcept {
  padding_.emplace(lr, tb);
  return std::move(*this);
}

BorderNode &&BorderNode::padding(const float v) && noexcept {
  padding_.emplace(v);
  return std::move(*this);
}

BorderNode &&BorderNode::children(std::vector<Create> items) && {
  if (items.empty()) return std::move(*this);
  if (items.size() > 1) {
    throw std::logic_error("Border 只能包含一个子节点");
  }
  return std::move(*this).children(std::move(items.front()));
}

Create BorderNode::take() && {
  return [props = take_props(),
          color = color_,
          border_color = border_color_,
          border_width = border_width_,
          radius = radius_,
          padding = padding_,
          child = std::move(child_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Border(&parent);
    if (color) self->set_background(*color);
    if (border_color) self->set_border(*border_color, border_width.value_or(1.0f));
    if (radius) self->set_radius(*radius);
    if (padding) self->set_padding(*padding);
    props.apply(*self);
    if (child) child(*self);
    ref.assign(self);
    return self;
  };
}

BorderNode Border() {
  return BorderNode();
}

} // namespace yuri::ui::dsl
