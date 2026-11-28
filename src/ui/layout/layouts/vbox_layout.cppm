//
// Created by love-yuri on 2026/1/26.
//

export module yuri.ui.layout:vbox_layout;

import yuri.ui.layout.core;
import yuri.ui.widgets;
import yuri.skia.api;
import yuri.log;
import std;

using ui::widgets::Widget;
using namespace skia;

export namespace ui::layout {

/** 垂直排列子控件的布局策略。 */
class VBoxLayout : public Layout<Widget> {
public:
  /** 创建垂直布局，多余空间分给垂直拉伸的子控件。 */
  VBoxLayout() = default;

  /**
   * 创建指定整组垂直对齐方式的布局。
   * @param alignment Top、Center、Bottom 按期望高度排列，Stretch 分配多余空间
   */
  explicit VBoxLayout(VerticalAlignment alignment) noexcept;

  /**
   * 按期望尺寸、外边距和约束排列可见子控件，并将整组子控件垂直对齐。
   * 高度不足时优先压缩 Stretch 子控件，直到触及其最小高度。
   * @param parent 需要排列子控件的父控件
   */
  void apply(Widget &parent) const override;

  /**
   * 汇总可见子控件的期望尺寸、外边距和间距。
   * @param parent 待测量的父控件
   * @return 容器内容的期望尺寸
   */
  [[nodiscard]] SkSize measure(const Widget &parent) const override;

private:
  VerticalAlignment vertical_alignment_ = VerticalAlignment::Stretch; // 整组子控件的垂直对齐
};

VBoxLayout::VBoxLayout(const VerticalAlignment alignment) noexcept :
  vertical_alignment_(alignment) {
}

void VBoxLayout::apply(Widget &parent) const {
  struct Item {
    Widget *child;        // 参与布局的子控件
    float desired_width;  // 水平方向的期望宽度
    float height;         // 分配给子控件的高度
    float capacity = 0.f; // 本轮可伸缩的高度
  };

  std::vector<Item> items;
  items.reserve(parent.children().size());
  float reserved_height = 0.f;
  float total_height = 0.f;

  // 可见的零高度控件也参与外边距和间距计算。
  for (auto *const child : parent.children()) {
    if (!child->visible()) continue;
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    reserved_height += margin.top + margin.bottom;
    total_height += desired.height();
    items.push_back(
      {
        .child = child,
        .desired_width = desired.width(),
        .height = desired.height(),
      }
    );
  }
  if (items.empty()) return;
  reserved_height += spacing_ * static_cast<float>(items.size() - 1);

  const auto available_height = parent.height() - reserved_height;
  for (const bool stretch : { true, false }) {
    const auto remaining_height = available_height - total_height;
    const bool grow = remaining_height > 0.f;
    const bool can_grow = stretch && vertical_alignment_ == VerticalAlignment::Stretch;
    if (remaining_height == 0.f || (grow && !can_grow)) break;

    std::vector<float> capacities;
    capacities.reserve(items.size());
    for (auto &item : items) {
      item.capacity = 0.f;
      const bool child_stretches = item.child->vertical_alignment() == VerticalAlignment::Stretch;
      if (child_stretches != stretch) continue;
      const auto &constraints = item.child->size_constraints();
      item.capacity = grow ? constraints.max_h - item.height : item.height - constraints.min_h;
      if (item.capacity > 0.f) capacities.push_back(item.capacity);
    }
    if (capacities.empty()) continue;

    // 先满足伸缩余量最小的控件，再把剩余变化量均分给其他控件。
    std::ranges::sort(capacities);
    float remaining = std::abs(remaining_height);
    float share = 0.f;
    for (std::size_t i = 0; i < capacities.size(); ++i) {
      share = remaining / static_cast<float>(capacities.size() - i);
      if (share <= capacities[i]) break;
      remaining -= capacities[i];
    }

    total_height = 0.f;
    for (auto &item : items) {
      const auto change = std::min(share, item.capacity);
      const auto &constraints = item.child->size_constraints();
      item.height = constraints.clamp_height(item.height + (grow ? change : -change));
      total_height += item.height;
    }
  }

  // 最小高度仍超出容器时，从顶部排列，保留可见的起点。
  const auto free_height = std::max(0.f, available_height - total_height);
  float y = calc_aligned_offset(vertical_alignment_, free_height, 0.f);
  for (const auto &item : items) {
    const auto margin = item.child->margin();
    const auto alignment = item.child->horizontal_alignment();
    const auto available_width = std::max(0.f, parent.width() - margin.left - margin.right);
    const auto width = alignment == HorizontalAlignment::Stretch ?
                         available_width :
                         std::min(item.desired_width, available_width);
    const auto child_width = item.child->size_constraints().clamp_width(width);
    const auto x = margin.left + calc_aligned_offset(alignment, available_width, child_width);
    y += margin.top;
    item.child->apply_layout_geometry(SkRect::MakeXYWH(x, y, child_width, item.height));
    y += item.height + margin.bottom + spacing_;
  }
}

SkSize VBoxLayout::measure(const Widget &parent) const {
  float h = 0.f, w = 0.f;
  std::size_t count = 0;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) continue;
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto width = std::max(0.f, desired.width() + margin.left + margin.right);
    const auto height = std::max(0.f, desired.height() + margin.top + margin.bottom);
    h += height;
    w = std::max(w, width);
    if (count++ > 0) {
      h += spacing_;
    }
  }
  return SkSize::Make(w, h);
}

} // namespace ui::layout
