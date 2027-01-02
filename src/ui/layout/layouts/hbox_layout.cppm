//
// Created by love-yuri on 2026/3/30.
//

export module yuri.ui.layout:hbox_layout;

import yuri.ui.layout.core;
import yuri.ui.core;
import yuri.graphics.types;
import std;

export namespace yuri::ui::layout {

/** 水平排列子控件的布局策略。 */
class HBoxLayout : public Layout<Widget> {
public:
  /** 创建水平布局，多余空间分给水平拉伸的子控件。 */
  HBoxLayout() = default;

  /**
   * 创建指定整组水平对齐方式的布局。
   * @param alignment Left、Center、Right 按期望宽度排列，Stretch 分配多余空间
   * @param padding 布局内边距
   */
  explicit HBoxLayout(HorizontalAlignment alignment, Insets padding = {}) noexcept;

  /**
   * 按期望尺寸、外边距和约束排列可见子控件，并将整组子控件水平对齐。
   * @param parent 需要排列子控件的父控件
   */
  void apply(Widget &parent) const override;

  /**
   * 汇总可见子控件的期望尺寸、外边距和间距。
   * @param parent 待测量的父控件
   * @return 容器内容的期望尺寸
   */
  [[nodiscard]] yuri::graphics::Size measure(const Widget &parent) const override;

  /**
   * 设置内容内边距并触发重新布局。
   * @param padding 内容内边距
   */
  void set_padding(const Insets &padding) noexcept override {
    if (padding_ == padding) {
      return;
    }
    padding_ = padding;
    invalidate();
  }

private:
  Insets padding_;                                                          // 内容内边距
  HorizontalAlignment horizontal_alignment_ = HorizontalAlignment::Stretch; // 整组子控件的水平对齐
};

HBoxLayout::HBoxLayout(const HorizontalAlignment alignment, const Insets padding) noexcept :
  padding_(padding), horizontal_alignment_(alignment) {
}

void HBoxLayout::apply(Widget &parent) const {
  struct Item {
    Widget *child;        // 参与布局的子控件
    float desired_height; // 垂直方向的期望高度
    float width;          // 分配给子控件的宽度
    float capacity = 0.f; // 本轮可伸缩的宽度
  };

  std::vector<Item> items;
  items.reserve(parent.children().size());
  float reserved_width = padding_.left + padding_.right;
  float total_width = 0.f;

  // 可见的零宽度控件也参与外边距和间距计算。
  for (auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    reserved_width += margin.left + margin.right;
    total_width += desired.width;
    items.push_back(
      {
        .child = child,
        .desired_height = desired.height,
        .width = desired.width,
      }
    );
  }
  if (items.empty()) {
    return;
  }
  reserved_width += spacing_ * static_cast<float>(items.size() - 1);

  const auto available_width = parent.width() - reserved_width;
  const auto remaining_width = available_width - total_width;

  if (remaining_width < 0.0f) {
    // 空间不足时按最小宽度分摊收缩量
    std::vector<float> capacities;
    capacities.reserve(items.size());
    for (auto &item : items) {
      item.capacity = std::max(0.0f, item.width - item.child->size_constraints().min_w);
      if (item.capacity > 0.0f) {
        capacities.push_back(item.capacity);
      }
    }

    std::ranges::sort(capacities);
    float remaining = std::abs(remaining_width);
    float share = 0.0f;
    for (std::size_t i = 0; i < capacities.size(); ++i) {
      share = remaining / static_cast<float>(capacities.size() - i);
      if (share <= capacities[i]) {
        break;
      }
      remaining -= capacities[i];
    }

    total_width = 0.0f;
    for (auto &item : items) {
      const auto change = std::min(share, item.capacity);
      const auto &constraints = item.child->size_constraints();
      item.width = constraints.clamp_width(item.width - change);
      total_width += item.width;
    }
  } else if (remaining_width > 0.0f && horizontal_alignment_ == HorizontalAlignment::Stretch) {
    // 按 flex 权重分配剩余宽度，权重为 0 的控件不参与伸缩
    float remaining = remaining_width;
    while (remaining > 0.001f) {
      float total_flex = 0.0f;
      for (const auto &item : items) {
        if (item.child->horizontal_alignment() != HorizontalAlignment::Stretch) {
          continue;
        }
        if (item.child->size_constraints().max_w > item.width) {
          total_flex += item.child->flex();
        }
      }
      if (total_flex <= 0.0f) {
        break;
      }

      float distributed = 0.0f;
      for (auto &item : items) {
        if (item.child->horizontal_alignment() != HorizontalAlignment::Stretch) {
          continue;
        }
        const auto flex = item.child->flex();
        if (flex <= 0.0f) {
          continue;
        }
        const auto &constraints = item.child->size_constraints();
        const auto capacity = constraints.max_w - item.width;
        if (capacity <= 0.0f) {
          continue;
        }
        const auto take = std::min(remaining * flex / total_flex, capacity);
        item.width = constraints.clamp_width(item.width + take);
        distributed += take;
      }
      if (distributed <= 0.001f) {
        break;
      }
      remaining -= distributed;
    }

    total_width = 0.0f;
    for (const auto &item : items) {
      total_width += item.width;
    }
  }

  // 最小宽度仍超出容器时，从左侧排列，保留可见的起点。
  const auto free_width = std::max(0.f, available_width - total_width);
  float x = padding_.left + calc_aligned_offset(horizontal_alignment_, free_width, 0.f);
  for (const auto &item : items) {
    const auto margin = item.child->margin();
    const auto alignment = item.child->vertical_alignment();
    const auto available_height = std::max(
      0.f, parent.height() - (padding_.top + padding_.bottom) - margin.top - margin.bottom
    );
    const auto height = alignment == VerticalAlignment::Stretch ?
                          available_height :
                          std::min(item.desired_height, available_height);
    const auto child_height = item.child->size_constraints().clamp_height(height);
    const auto y =
      padding_.top + margin.top + calc_aligned_offset(alignment, available_height, child_height);
    x += margin.left;
    item.child->apply_layout_geometry(
      yuri::graphics::Rect::make_xywh(x, y, item.width, child_height)
    );
    x += item.width + margin.right + spacing_;
  }
}

yuri::graphics::Size HBoxLayout::measure(const Widget &parent) const {
  float w = 0.f, h = 0.f;
  std::size_t count = 0;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto width = std::max(0.f, desired.width + margin.left + margin.right);
    const auto height = std::max(0.f, desired.height + margin.top + margin.bottom);
    w += width;
    h = std::max(h, height);
    if (count++ > 0) {
      w += spacing_;
    }
  }
  return yuri::graphics::Size::make(
    w + padding_.left + padding_.right, h + padding_.top + padding_.bottom
  );
}

} // namespace yuri::ui::layout
