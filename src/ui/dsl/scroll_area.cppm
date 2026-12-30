//
// DSL 滚动区域节点
//

export module yuri.ui.dsl:scroll_area;

import std;
import :base;
import yuri.ui.core;
import yuri.ui.layout;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 滚动区域节点。 */
class ScrollAreaNode final : public NodeBase {
public:
  /** 创建默认滚动区域节点。 */
  ScrollAreaNode() = default;

  /**
   * 设置允许滚动的方向。
   * @param axes 垂直、水平或双向
   */
  ScrollAreaNode &&axes(components::ScrollAxes axes) && noexcept;

  /**
   * 文档标识改变时回到起始位置。
   * @param source 字符串属性或表达式
   */
  template <Observable Source>
  ScrollAreaNode &&reset_key(const Source &source) && {
    bind_property<components::ScrollArea, &components::ScrollArea::set_reset_key>(source);
    return std::move(*this);
  }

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
  ScrollAreaNode &&operator()(Ts &&...items) && {
    children_.reserve(children_.size() + sizeof...(Ts));
    (children_.push_back(detail::to_create(std::forward<Ts>(items))), ...);
    return std::move(*this);
  }

  /**
   * 按原顺序追加动态生成的子节点。
   * @param items 子控件创建函数
   */
  ScrollAreaNode &&operator()(std::vector<Create> items) &&;

  /**
   * 子节点全部创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::ScrollArea> T>
  ScrollAreaNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

  /**
   * 在滚动控件上应用声明，普通父控件则创建铺满容器的滚动区域。
   * @param target 已有控件
   */
  void mount(Widget *target) &&;

private:
  components::ScrollAxes axes_ = components::ScrollAxes::Vertical; // 默认纵向滚动
  float spacing_ = 0.0f;                                           // 子控件间距
  std::optional<layout::Insets> padding_;                          // 内容内边距
  std::vector<Create> children_;                                   // 子控件创建函数
  detail::RefSlot<components::ScrollArea> ref_;                    // 控件指针回写槽位
};

/** 创建滚动区域节点。 */
ScrollAreaNode ScrollArea();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ScrollAreaNode &&ScrollAreaNode::axes(const components::ScrollAxes axes) && noexcept {
  axes_ = axes;
  return std::move(*this);
}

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

ScrollAreaNode &&ScrollAreaNode::operator()(std::vector<Create> items) && {
  children_.reserve(children_.size() + items.size());
  std::ranges::move(items, std::back_inserter(children_));
  return std::move(*this);
}

Create ScrollAreaNode::take() && {
  return [node = std::move(*this)](Widget &parent) mutable {
    auto *self = new components::ScrollArea(&parent);
    std::move(node).mount(self);
    return self;
  };
}

void ScrollAreaNode::mount(Widget *target) && {
  auto *area = dynamic_cast<components::ScrollArea *>(target);
  if (!area) {
    target->set_layout(new layout::VBoxLayout());
    area = new components::ScrollArea(target);
  }
  area->set_axes(axes_);
  area->set_spacing(spacing_);
  if (padding_) {
    area->set_padding(*padding_);
  }
  common_props().apply(*area);
  for (auto &child : children_) {
    child(*area);
  }
  ref_.assign(area);
}

ScrollAreaNode ScrollArea() {
  return ScrollAreaNode();
}

} // namespace yuri::ui::dsl
