//
// DSL 分隔线节点
//

export module yuri.ui.dsl:divider;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 分隔线节点。 */
class DividerNode final : public NodeBase {
public:
  /** 创建默认分隔线节点。 */
  DividerNode() = default;

  /**
   * 设置线条颜色。
   * @param value 线条颜色
   */
  DividerNode &&color(graphics::Color value) && noexcept;

  /**
   * 设置线条粗细。
   * @param value 正数粗细
   */
  DividerNode &&thickness(float value) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Divider> T>
  DividerNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<graphics::Color> color_;     // 线条颜色
  std::optional<float> thickness_;           // 线条粗细
  detail::RefSlot<components::Divider> ref_; // 控件指针回写槽位
};

/** 创建水平分隔线节点。 */
DividerNode Divider();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

DividerNode &&DividerNode::color(const graphics::Color value) && noexcept {
  color_ = value;
  return std::move(*this);
}

DividerNode &&DividerNode::thickness(const float value) && noexcept {
  thickness_ = value;
  return std::move(*this);
}

Create DividerNode::take() && {
  return [props = take_props(), color = color_, thickness = thickness_, ref = std::move(ref_)](
           Widget &parent
         ) mutable {
    auto *const self = new components::Divider(&parent);
    if (color) {
      self->set_color(*color);
    }
    if (thickness) {
      self->set_thickness(*thickness);
    }
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

DividerNode Divider() {
  return DividerNode();
}

} // namespace yuri::ui::dsl
