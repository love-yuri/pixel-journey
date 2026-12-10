//
// DSL 分隔线节点
//

export module yuri.ui.dsl:divider;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.widgets;

export namespace ui::dsl {

/** 分隔线节点。 */
class DividerNode final : public NodeBase {
public:
  /** 创建默认分隔线节点。 */
  DividerNode() = default;

  /**
   * 设置线条颜色。
   * @param value 线条颜色
   */
  DividerNode &&color(skia::SkColor value) && noexcept;

  /**
   * 设置线条粗细。
   * @param value 正数粗细
   */
  DividerNode &&thickness(float value) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<widgets::Divider> T>
  DividerNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<skia::SkColor> color_;    // 线条颜色
  std::optional<float> thickness_;        // 线条粗细
  detail::RefSlot<widgets::Divider> ref_; // 控件指针回写槽位
};

/** 创建水平分隔线节点。 */
DividerNode Divider();

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

DividerNode &&DividerNode::color(const skia::SkColor value) && noexcept {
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
    auto *const self = new widgets::Divider(&parent);
    if (color) self->set_color(*color);
    if (thickness) self->set_thickness(*thickness);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

DividerNode Divider() {
  return DividerNode();
}

} // namespace ui::dsl
