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
  /** 按边框圆角裁剪子树。 */
  BorderNode &&clip_content() && {
    clip_content_ = true;
    return std::move(*this);
  }

  /**
   * 绑定 radius 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  BorderNode &&radius(const Source &source) && {
    bind_property<components::Border, &components::Border::set_radius>(source);
    return std::move(*this);
  }

  /**
   * 绑定 background 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  BorderNode &&background(const Source &source) && {
    bind_property<components::Border, &components::Border::set_background>(source);
    return std::move(*this);
  }

  /**
   * 设置背景颜色。
   * @param value 背景颜色
   */
  BorderNode &&background(graphics::Color value) && noexcept;

  /**
   * 设置边框颜色和宽度。
   * @param color 边框颜色
   * @param width 非负的边框宽度，0 表示不绘制边框
   */
  BorderNode &&border(graphics::Color color, float width = 1.0f) && noexcept;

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
   * 设置各边内边距。
   * @param padding 四边内边距
   */
  BorderNode &&padding(const layout::Insets &padding) && noexcept {
    padding_ = padding;
    return std::move(*this);
  }

  /**
   * 设置卡片的唯一子节点。
   * @param item 唯一的子节点或创建函数
   */
  template <Buildable T>
  BorderNode &&operator()(T &&item) && {
    if (child_) {
      throw std::logic_error("Border 只能包含一个子节点");
    }
    child_ = detail::to_create(std::forward<T>(item));
    return std::move(*this);
  }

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
  bool clip_content_ = false;                   // 是否裁剪子树
  std::optional<graphics::Color> color_;        // 背景颜色
  std::optional<graphics::Color> border_color_; // 边框颜色
  std::optional<float> border_width_;           // 边框宽度
  std::optional<float> radius_;                 // 圆角半径
  std::optional<layout::Insets> padding_;       // 内边距
  Create child_;                                // 可选子控件的创建函数
  detail::RefSlot<components::Border> ref_;     // 控件指针回写槽位
};

/** 创建卡片容器节点。 */
BorderNode Border();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

BorderNode &&BorderNode::background(const graphics::Color value) && noexcept {
  unbind_property<&components::Border::set_background>();
  color_ = value;
  return std::move(*this);
}

BorderNode &&BorderNode::border(const graphics::Color color, const float width) && noexcept {
  border_color_ = color;
  border_width_ = width;
  return std::move(*this);
}

BorderNode &&BorderNode::radius(const float value) && noexcept {
  unbind_property<&components::Border::set_radius>();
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

Create BorderNode::take() && {
  return [props = take_props(),
          clip_content = clip_content_,
          color = color_,
          border_color = border_color_,
          border_width = border_width_,
          radius = radius_,
          padding = padding_,
          child = std::move(child_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Border(&parent);
    if (clip_content) {
      self->set_clip_content(true);
    }
    if (color) {
      self->set_background(*color);
    }
    if (border_color) {
      self->set_border(*border_color, border_width.value_or(1.0f));
    }
    if (radius) {
      self->set_radius(*radius);
    }
    if (padding) {
      self->set_padding(*padding);
    }
    props.apply(*self);
    if (child) {
      child(*self);
    }
    ref.assign(self);
    return self;
  };
}

BorderNode Border() {
  return BorderNode();
}

} // namespace yuri::ui::dsl
