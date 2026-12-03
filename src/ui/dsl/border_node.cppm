export module yuri.ui.dsl:border;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.widgets;

export namespace ui::dsl {

/** Border 的界面描述节点，最多容纳一个子节点。 */
class BorderNode final : public NodeBase<BorderNode> {
public:
  /** 设置背景颜色。 */
  BorderNode &background(skia::SkColor color) noexcept;

  /** 设置圆角半径。 */
  BorderNode &radius(float radius) noexcept;

  /** 设置左右、上下内边距。 */
  BorderNode &padding(float lr, float tb) noexcept;

  /** 验证子节点数量，再消费该子节点。 */
  template <typename Child>
  BorderNode &child(Child &&node) {
    if (!children_.empty()) {
      throw std::logic_error("Border 只能包含一个子节点");
    }
    children_.push_back(std::forward<Child>(node).take());
    return *this;
  }

  /** 消费构建器并返回描述节点。 */
  Element take();

private:
  std::optional<skia::SkColor> color_;    // 背景颜色
  std::optional<float> radius_;           // 圆角半径
  std::optional<layout::Insets> padding_; // 内边距
  std::vector<Element> children_;         // 可选子节点
};

/** 创建卡片容器节点。 */
BorderNode Border();

} // namespace ui::dsl

namespace ui::dsl {

BorderNode &BorderNode::background(const skia::SkColor color) noexcept {
  color_ = color;
  return *this;
}

BorderNode &BorderNode::radius(const float radius) noexcept {
  radius_ = radius;
  return *this;
}

BorderNode &BorderNode::padding(const float lr, const float tb) noexcept {
  padding_.emplace(lr, tb);
  return *this;
}

Element BorderNode::take() {
  auto factory = [color = color_, radius = radius_, padding = padding_](const MountContext &ctx) {
    auto *const border = new widgets::Border(ctx.parent);
    if (color) border->set_background(*color);
    if (radius) border->set_radius(*radius);
    if (padding) border->set_padding(*padding);
    return border;
  };
  return make_element("Border", factory, std::move(children_));
}

BorderNode Border() {
  return BorderNode();
}

} // namespace ui::dsl
