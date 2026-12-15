export module yuri.ui.dsl:box;

import std;
import :base;
import yuri.ui.layout;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 为通用控件配置水平或垂直盒布局的节点。 */
class BoxNode final : public NodeBase {
public:
  /**
   * 选择盒布局方向。
   * @param horizontal 是否为水平布局
   * @param alignment 子控件组的对齐方式
   */
  explicit BoxNode(
    bool horizontal,
    layout::Alignment alignment = {
      layout::HorizontalAlignment::Stretch,
      layout::VerticalAlignment::Stretch,
    }
  ) noexcept;

  /**
   * 设置子控件组在主轴上的对齐方式。
   * @param alignment 使用与布局方向对应的对齐分量
   */
  BoxNode &&content_align(layout::Alignment alignment) && noexcept;

  /**
   * 设置主轴上相邻子控件的间距。
   * @param value 非负且有限的间距
   */
  BoxNode &&spacing(float value) && noexcept;

  /**
   * 设置统一内边距。
   * @param value 每侧间距
   */
  BoxNode &&padding(const float value) && {
    return std::move(*this).padding(layout::Insets(value));
  }

  /**
   * 设置各边内边距。
   * @param value 四边间距
   */
  BoxNode &&padding(const layout::Insets &value) && {
    padding_ = value;
    return std::move(*this);
  }

  /**
   * 按参数顺序追加子节点。
   * @param items 可消费的子节点或创建函数
   */
  template <Buildable... Ts>
  BoxNode &&operator()(Ts &&...items) && {
    children_.reserve(children_.size() + sizeof...(Ts));
    (children_.push_back(detail::to_create(std::forward<Ts>(items))), ...);
    return std::move(*this);
  }

  /**
   * 按原顺序追加动态生成的子节点。
   * @param items 子控件创建函数
   */
  BoxNode &&operator()(std::vector<Create> items) &&;

  /**
   * 子节点全部创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 或 mount 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<Widget> T>
  BoxNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

  /**
   * 为已有控件设置盒布局和通用属性，再按顺序挂载子节点。
   * 构建失败后 target 状态未定义，调用方应视其为程序错误。
   * @param target 已有控件，不能为空
   */
  void mount(Widget *target) &&;

private:
  layout::Insets padding_;       // 内容内边距
  bool horizontal_;              // 是否为水平布局
  layout::Alignment alignment_;  // 子控件组的对齐方式
  float spacing_ = 0.f;          // 相邻子控件间距
  std::vector<Create> children_; // 子控件创建函数
  detail::RefSlot<Widget> ref_;  // 控件指针回写槽位
};

/**
 * 创建垂直盒布局节点。
 * @param alignment 使用垂直对齐分量
 */
BoxNode
VBox(const layout::Alignment alignment = { .vertical = layout::VerticalAlignment::Stretch }) {
  return BoxNode(false, alignment);
}

/**
 * 创建水平盒布局节点。
 * @param alignment 使用水平对齐分量
 */
BoxNode
HBox(const layout::Alignment alignment = { .horizontal = layout::HorizontalAlignment::Stretch }) {
  return BoxNode(true, alignment);
}

/**
 * 创建指定间距的垂直布局。
 * @param spacing 子项间距
 */
BoxNode VBox(const float spacing) {
  return VBox().spacing(spacing);
}

/**
 * 创建指定间距的水平布局。
 * @param spacing 子项间距
 */
BoxNode HBox(const float spacing) {
  return HBox().spacing(spacing);
}

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

BoxNode::BoxNode(const bool horizontal, const layout::Alignment alignment) noexcept :
  horizontal_(horizontal), alignment_(alignment) {
}

BoxNode &&BoxNode::content_align(const layout::Alignment alignment) && noexcept {
  alignment_ = alignment;
  return std::move(*this);
}

BoxNode &&BoxNode::spacing(const float value) && noexcept {
  spacing_ = value;
  return std::move(*this);
}

BoxNode &&BoxNode::operator()(std::vector<Create> items) && {
  children_.reserve(children_.size() + items.size());
  std::ranges::move(items, std::back_inserter(children_));
  return std::move(*this);
}

Create BoxNode::take() && {
  return [node = std::move(*this)](Widget &parent) mutable {
    auto *const self = new Widget(&parent);
    std::move(node).mount(self);
    return self;
  };
}

void BoxNode::mount(Widget *target) && {
  auto &props = common_props();
  auto &children = children_;
  auto &ref = ref_;

  layout::Layout<Widget> *box_layout;
  if (horizontal_) {
    box_layout = new layout::HBoxLayout(alignment_.horizontal, padding_);
  } else {
    box_layout = new layout::VBoxLayout(alignment_.vertical, padding_);
  }
  box_layout->set_spacing(spacing_);
  target->set_layout(box_layout);
  props.apply(*target);
  for (auto &child : children) {
    child(*target);
  }
  ref.assign(target);
}

} // namespace yuri::ui::dsl
