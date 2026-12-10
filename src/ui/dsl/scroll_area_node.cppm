//
// DSL 滚动区域节点
//

export module yuri.ui.dsl:scroll_area;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.widgets;

export namespace ui::dsl {

/** 滚动区域节点。 */
class ScrollAreaNode final : public NodeBase {
public:
  /** 创建默认滚动区域节点。 */
  ScrollAreaNode() = default;

  /**
   * 设置相邻子控件间距。
   * @param value 非负间距
   */
  ScrollAreaNode &&spacing(float value) && noexcept;

  /**
   * 设置内容内边距。
   * @param value 四边相同的非负内边距
   */
  ScrollAreaNode &&padding(float value) && noexcept;

  /**
   * 设置内容内边距。
   * @param value 各边非负内边距
   */
  ScrollAreaNode &&padding(const layout::Insets &value) && noexcept;

  /**
   * 按参数顺序追加子节点。
   * @param items 可消费的子节点或创建函数
   */
  template <Buildable... Ts>
  ScrollAreaNode &&children(Ts &&...items) && {
    children_.reserve(children_.size() + sizeof...(Ts));
    (children_.push_back(detail::to_create(std::forward<Ts>(items))), ...);
    return std::move(*this);
  }

  /**
   * 按原顺序追加动态生成的子节点。
   * @param items 子控件创建函数
   */
  ScrollAreaNode &&children(std::vector<Create> items) &&;

  /**
   * 子节点全部创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<widgets::ScrollArea> T>
  ScrollAreaNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  float spacing_ = 0.0f;                     // 子控件间距
  std::optional<layout::Insets> padding_;    // 内容内边距
  std::vector<Create> children_;             // 子控件创建函数
  detail::RefSlot<widgets::ScrollArea> ref_; // 控件指针回写槽位
};

/** 创建滚动区域节点。 */
ScrollAreaNode ScrollArea();

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

ScrollAreaNode &&ScrollAreaNode::spacing(const float value) && noexcept {
  spacing_ = std::max(0.0f, value);
  return std::move(*this);
}

ScrollAreaNode &&ScrollAreaNode::padding(const float value) && noexcept {
  padding_.emplace(value);
  return std::move(*this);
}

ScrollAreaNode &&ScrollAreaNode::padding(const layout::Insets &value) && noexcept {
  padding_ = value;
  return std::move(*this);
}

ScrollAreaNode &&ScrollAreaNode::children(std::vector<Create> items) && {
  children_.reserve(children_.size() + items.size());
  std::ranges::move(items, std::back_inserter(children_));
  return std::move(*this);
}

Create ScrollAreaNode::take() && {
  return [props = take_props(),
          spacing = spacing_,
          padding = padding_,
          children = std::move(children_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new widgets::ScrollArea(&parent);
    self->set_spacing(spacing);
    if (padding) self->set_padding(*padding);
    props.apply(*self);
    for (auto &child : children) {
      child(*self);
    }
    ref.assign(self);
    return self;
  };
}

ScrollAreaNode ScrollArea() {
  return ScrollAreaNode();
}

} // namespace ui::dsl
