export module yuri.ui.dsl:stack;

import std;
import :base;
import yuri.ui.layout;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 为通用控件配置堆叠布局的节点，同一时间只显示一个子节点。 */
class StackNode final : public NodeBase {
public:
  /** 创建单页或多层容器。 */
  explicit StackNode(const bool layers = false) : layers_(layers) {
  }

  /**
   * 设置初始显示的子节点。
   * @param value 子节点在全部子节点中的位置，从 0 开始
   */
  StackNode &&index(std::size_t value) && noexcept;

  /**
   * 按参数顺序追加子节点。
   * @param items 可消费的子节点或创建函数
   */
  template <Buildable... Ts>
  StackNode &&operator()(Ts &&...items) && {
    children_.reserve(children_.size() + sizeof...(Ts));
    (children_.push_back(detail::to_create(std::forward<Ts>(items))), ...);
    return std::move(*this);
  }

  /**
   * 按原顺序追加动态生成的子节点。
   * @param items 子控件创建函数
   */
  StackNode &&operator()(std::vector<Create> items) &&;

  /**
   * 子节点全部创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 或 mount 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<Widget> T>
  StackNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

  /**
   * 为已有控件设置堆叠布局和通用属性，再按顺序挂载子节点。
   * 构建失败后 target 状态未定义，调用方应视其为程序错误。
   * @param target 已有控件，不能为空
   */
  void mount(Widget *target) &&;

private:
  bool layers_ = false;          // 是否同时显示多层
  std::size_t index_ = 0;        // 初始显示的子节点位置
  std::vector<Create> children_; // 子控件创建函数
  detail::RefSlot<Widget> ref_;  // 控件指针回写槽位
};

/** 创建堆叠布局节点。 */
StackNode Stack();

/** 创建可同时显示多个子项的叠层，后声明的子项位于上方。 */
StackNode Layers() {
  return StackNode(true);
}

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

StackNode &&StackNode::index(const std::size_t value) && noexcept {
  index_ = value;
  return std::move(*this);
}

StackNode &&StackNode::operator()(std::vector<Create> items) && {
  children_.reserve(children_.size() + items.size());
  std::ranges::move(items, std::back_inserter(children_));
  return std::move(*this);
}

Create StackNode::take() && {
  return [node = std::move(*this)](Widget &parent) mutable {
    auto *const self = new Widget(&parent);
    std::move(node).mount(self);
    return self;
  };
}

void StackNode::mount(Widget *target) && {
  auto &props = common_props();
  const auto index = index_;
  auto &children = children_;
  auto &ref = ref_;

  auto *const stack_layout = layers_ ? nullptr : new layout::StackLayout();
  if (layers_) {
    target->set_layout(new layout::LayersLayout());
  } else {
    target->set_layout(stack_layout);
  }
  props.apply(*target);
  for (auto &child : children) {
    child(*target);
  }
  if (const auto count = target->children().size(); count > 0 && index >= count) {
    throw std::logic_error("Stack 初始显示的子节点越界");
  }
  if (stack_layout) {
    void(stack_layout->show(index));
  }
  ref.assign(target);
}

StackNode Stack() {
  return StackNode();
}

} // namespace yuri::ui::dsl
