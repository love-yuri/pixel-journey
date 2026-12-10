//
// DSL 等分网格节点
//

export module yuri.ui.dsl:grid;

import std;
import :base;
import yuri.ui.layout;
import yuri.ui.widgets;

using namespace ui::widgets;

export namespace ui::dsl {

/** 为通用控件配置等分网格布局的节点。 */
class GridNode final : public NodeBase {
public:
  /**
   * 设置网格列数。
   * @param columns 列数，至少为一
   */
  explicit GridNode(int columns) noexcept;

  /**
   * 设置单元间距。
   * @param value 非负且有限的间距
   */
  GridNode &&spacing(float value) && noexcept;

  /**
   * 按参数顺序追加子节点。
   * @param items 可消费的子节点或创建函数
   */
  template <Buildable... Ts>
  GridNode &&children(Ts &&...items) && {
    children_.reserve(children_.size() + sizeof...(Ts));
    (children_.push_back(detail::to_create(std::forward<Ts>(items))), ...);
    return std::move(*this);
  }

  /**
   * 按原顺序追加动态生成的子节点。
   * @param items 子控件创建函数
   */
  GridNode &&children(std::vector<Create> items) &&;

  /**
   * 子节点全部创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 或 mount 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<Widget> T>
  GridNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

  /**
   * 为已有控件设置网格布局和通用属性，再按顺序挂载子节点。
   * @param target 已有控件，不能为空
   */
  void mount(Widget *target) &&;

private:
  int columns_;                  // 网格列数
  float spacing_ = 0.0f;         // 单元间距
  std::vector<Create> children_; // 子控件创建函数
  detail::RefSlot<Widget> ref_;  // 控件指针回写槽位
};

/**
 * 创建等分网格节点。
 * @param columns 列数，至少为一
 */
GridNode Grid(int columns);

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

GridNode::GridNode(const int columns) noexcept : columns_(std::max(1, columns)) {
}

GridNode &&GridNode::spacing(const float value) && noexcept {
  spacing_ = std::max(0.0f, value);
  return std::move(*this);
}

GridNode &&GridNode::children(std::vector<Create> items) && {
  children_.reserve(children_.size() + items.size());
  std::ranges::move(items, std::back_inserter(children_));
  return std::move(*this);
}

Create GridNode::take() && {
  return [node = std::move(*this)](Widget &parent) mutable {
    auto *const self = new Widget(&parent);
    std::move(node).mount(self);
    return self;
  };
}

void GridNode::mount(Widget *target) && {
  auto props = take_props();
  auto children = std::move(children_);
  auto ref = std::move(ref_);

  target->set_layout(new layout::UniformGridLayout(columns_, spacing_));
  props.apply(*target);
  for (auto &child : children) {
    child(*target);
  }
  ref.assign(target);
}

GridNode Grid(const int columns) {
  return GridNode(columns);
}

} // namespace ui::dsl
