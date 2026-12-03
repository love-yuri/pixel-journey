export module yuri.ui.dsl:box;

import std;
import :base;
import yuri.ui.layout;
import yuri.ui.widgets;

export namespace ui::dsl {

/** 为通用 Widget 配置水平或垂直盒布局的节点。 */
class BoxNode final : public NodeBase<BoxNode> {
public:
  /** 选择水平或垂直方向。 */
  explicit BoxNode(bool horizontal) noexcept;

  /**
   * 设置子控件在主轴上的整组对齐方式。
   * @param alignment 盒布局使用与方向对应的分量
   */
  BoxNode &align(layout::Alignment alignment) noexcept;

  /** 按参数顺序消费子节点。 */
  template <typename... Nodes>
  BoxNode &children(Nodes &&...nodes) {
    if (children_.empty()) {
      children_.reserve(sizeof...(nodes));
    }
    (children_.push_back(std::forward<Nodes>(nodes).take()), ...);
    return *this;
  }

  /** 消费构建器，生成一个新容器的描述。 */
  Element take();

  /** 消费构建器，子树挂载成功后为已有容器设置盒布局。 */
  void mount_into(ui::widgets::Widget &target);

private:
  bool horizontal_;                            // 是否为水平布局
  std::optional<layout::Alignment> alignment_; // 主轴对齐方式
  std::vector<Element> children_;              // 子节点
};

/** 创建垂直盒布局节点。 */
BoxNode VBox();

/** 创建水平盒布局节点。 */
BoxNode HBox();

} // namespace ui::dsl

namespace ui::dsl {

using layout::HBoxLayout;
using layout::HorizontalAlignment;
using layout::VBoxLayout;
using layout::VerticalAlignment;
using widgets::Widget;

/** 按给定方向创建一个盒布局，未指定对齐方式时保留拉伸。 */
std::unique_ptr<layout::Layout<Widget>>
create_box_layout(const bool horizontal, const std::optional<layout::Alignment> alignment) {
  if (horizontal) {
    return std::make_unique<HBoxLayout>(
      alignment ? alignment->horizontal : HorizontalAlignment::Stretch
    );
  }
  return std::make_unique<VBoxLayout>(alignment ? alignment->vertical : VerticalAlignment::Stretch);
}

BoxNode::BoxNode(const bool horizontal) noexcept : horizontal_(horizontal) {
}

BoxNode &BoxNode::align(const layout::Alignment alignment) noexcept {
  alignment_ = alignment;
  return *this;
}

Element BoxNode::take() {
  auto factory = [horizontal = horizontal_, alignment = alignment_](const MountContext &ctx) {
    auto layout = create_box_layout(horizontal, alignment);
    auto *const widget = new Widget(ctx.parent);
    widget->set_layout(layout.release());
    return widget;
  };
  return make_element(horizontal_ ? "HBox" : "VBox", factory, std::move(children_));
}

void BoxNode::mount_into(Widget &target) {
  const auto properties = take_properties();
  auto layout = create_box_layout(horizontal_, alignment_);
  detail::mount_children_into(target, std::move(children_), properties);
  target.set_layout(layout.release());
}

BoxNode VBox() {
  return BoxNode(false);
}

BoxNode HBox() {
  return BoxNode(true);
}

} // namespace ui::dsl
