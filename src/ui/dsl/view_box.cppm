export module yuri.ui.dsl:view_box;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.core;
import yuri.ui.components;
import yuri.ui.layout;

export namespace yuri::ui::dsl {

/** 为子树指定独立设计坐标系的容器节点。 */
class ViewBoxNode final : public NodeBase {
public:
  /**
   * 设置设计尺寸，省略时测量子控件。
   * @param width 设计宽度
   * @param height 设计高度
   * @return 当前节点
   */
  ViewBoxNode &&design_size(float width, float height) && noexcept;

  /**
   * 设置缩放策略。
   * @param value 适配方式
   * @return 当前节点
   */
  ViewBoxNode &&stretch(components::Stretch value) && noexcept;

  /**
   * 指定需要缩放的子树。
   * @param child 子节点或创建函数
   * @return 当前节点
   * @throws std::logic_error 重复设置子树
   */
  template <Buildable T>
  ViewBoxNode &&operator()(T &&child) && {
    if (child_) {
      throw std::logic_error("ViewBox 只能包含一个子节点");
    }
    child_ = detail::to_create(std::forward<T>(child));
    return std::move(*this);
  }

  /**
   * 挂载完成后回写容器指针。
   * @param out 接收容器指针的变量
   * @return 当前节点
   */
  template <detail::RefTarget<components::ViewBox> T>
  ViewBoxNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点，返回可重复挂载的创建函数。 */
  Create take() &&;

  /**
   * 配置已有 ViewBox，或在普通根控件内创建铺满可用空间的 ViewBox。
   * @param target 挂载目标
   * @throws std::invalid_argument 指定的设计尺寸无效
   */
  void mount(Widget *target) &&;

private:
  graphics::Size size_;                                        // 设计尺寸
  components::Stretch stretch_ = components::Stretch::Uniform; // 适配方式
  Create child_;                                               // 子树创建函数
  detail::RefSlot<components::ViewBox> ref_;                   // 容器回写目标
};

/** 创建可缩放的容器节点。 */
ViewBoxNode ViewBox();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ViewBoxNode &&ViewBoxNode::design_size(const float width, const float height) && noexcept {
  size_ = { width, height };
  return std::move(*this);
}

ViewBoxNode &&ViewBoxNode::stretch(const components::Stretch value) && noexcept {
  stretch_ = value;
  return std::move(*this);
}

Create ViewBoxNode::take() && {
  return [node = std::move(*this)](Widget &parent) mutable {
    auto *box = new components::ViewBox(&parent);
    std::move(node).mount(box);
    return box;
  };
}

void ViewBoxNode::mount(Widget *target) && {
  auto *box = dynamic_cast<components::ViewBox *>(target);
  if (!box) {
    target->set_layout(new layout::LayersLayout());
    box = new components::ViewBox(target);
  }
  box->set_design_size(size_.width, size_.height);
  box->set_stretch(stretch_);
  common_props().apply(*box);
  if (child_) {
    child_(*box);
  }
  ref_.assign(box);
}

ViewBoxNode ViewBox() {
  return ViewBoxNode();
}

} // namespace yuri::ui::dsl
