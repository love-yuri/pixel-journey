//
// Created by love-yuri on 2026/1/26.
//

export module yuri.ui.layout:vbox_layout;

import yuri.ui.layout.core;
import yuri.ui.core;
import yuri.graphics.types;
import yuri.log;
import std;

using namespace yuri::graphics;

export namespace yuri::ui::layout {

/** 垂直排列子控件的布局策略。 */
class VBoxLayout : public Layout<Widget> {
public:
  /** 创建垂直布局，多余空间分给垂直拉伸的子控件。 */
  VBoxLayout() = default;

  /**
   * 创建指定整组垂直对齐方式的布局。
   * @param alignment Top、Center、Bottom 按期望高度排列，Stretch 分配多余空间
   * @param padding 布局内边距
   */
  explicit VBoxLayout(VerticalAlignment alignment, Insets padding = {}) noexcept;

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
  [[nodiscard]] Size measure(const Widget &parent) const override;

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
  Insets padding_;                                                    // 内容内边距
  VerticalAlignment vertical_alignment_ = VerticalAlignment::Stretch; // 整组子控件的垂直对齐
};

VBoxLayout::VBoxLayout(const VerticalAlignment alignment, const Insets padding) noexcept :
  padding_(padding), vertical_alignment_(alignment) {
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
  float reserved_height = padding_.top + padding_.bottom;
  float total_height = 0.f;

  // 可见的零高度控件也参与外边距和间距计算。
  for (auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    reserved_height += margin.top + margin.bottom;
    total_height += desired.height;
    items.push_back(
      {
        .child = child,
        .desired_width = desired.width,
        .height = desired.height,
      }
    );
  }
  if (items.empty()) {
    return;
  }
  reserved_height += spacing_ * static_cast<float>(items.size() - 1);

  const auto available_height = parent.height() - reserved_height;
  const auto remaining_height = available_height - total_height;

  if (remaining_height < 0.0f) {
    // 先让滚动视口等拉伸项让出空间，触及下限后再压缩标题等其余控件。
    std::vector<Item *> group;
    group.reserve(items.size());
    for (const bool stretch : { true, false }) {
      float remaining = total_height - available_height;
      if (remaining <= 0.f) {
        break;
      }
      group.clear();
      for (auto &item : items) {
        if ((item.child->vertical_alignment() == VerticalAlignment::Stretch) != stretch) {
          continue;
        }
        item.capacity = std::max(0.f, item.height - item.child->size_constraints().min_h);
        if (item.capacity > 0.f) {
          group.push_back(&item);
        }
      }
      std::ranges::sort(group, {}, &Item::capacity);
      for (std::size_t i = 0; i < group.size(); ++i) {
        const auto share = remaining / static_cast<float>(group.size() - i);
        const auto change = std::min(share, group[i]->capacity);
        group[i]->height -= change;
        total_height -= change;
        remaining -= change;
      }
    }
  } else if (remaining_height > 0.0f && vertical_alignment_ == VerticalAlignment::Stretch) {
    // 按 flex 权重分配剩余高度，权重为 0 的控件不参与伸缩
    float remaining = remaining_height;
    while (remaining > 0.001f) {
      float total_flex = 0.0f;
      for (const auto &item : items) {
        if (item.child->vertical_alignment() != VerticalAlignment::Stretch) {
          continue;
        }
        if (item.child->size_constraints().max_h > item.height) {
          total_flex += item.child->flex();
        }
      }
      if (total_flex <= 0.0f) {
        break;
      }

      float distributed = 0.0f;
      for (auto &item : items) {
        if (item.child->vertical_alignment() != VerticalAlignment::Stretch) {
          continue;
        }
        const auto flex = item.child->flex();
        if (flex <= 0.0f) {
          continue;
        }
        const auto &constraints = item.child->size_constraints();
        const auto capacity = constraints.max_h - item.height;
        if (capacity <= 0.0f) {
          continue;
        }
        const auto take = std::min(remaining * flex / total_flex, capacity);
        item.height = constraints.clamp_height(item.height + take);
        distributed += take;
      }
      if (distributed <= 0.001f) {
        break;
      }
      remaining -= distributed;
    }

    total_height = 0.0f;
    for (const auto &item : items) {
      total_height += item.height;
    }
  }

  // 最小高度仍超出容器时，从顶部排列，保留可见的起点。
  const auto free_height = std::max(0.f, available_height - total_height);
  float y = padding_.top + calc_aligned_offset(vertical_alignment_, free_height, 0.f);
  for (const auto &item : items) {
    const auto margin = item.child->margin();
    const auto alignment = item.child->horizontal_alignment();
    const auto available_width =
      std::max(0.f, parent.width() - (padding_.left + padding_.right) - margin.left - margin.right);
    const auto width = alignment == HorizontalAlignment::Stretch ?
                         available_width :
                         std::min(item.desired_width, available_width);
    const auto child_width = item.child->size_constraints().clamp_width(width);
    const auto x =
      padding_.left + margin.left + calc_aligned_offset(alignment, available_width, child_width);
    y += margin.top;
    item.child->apply_layout_geometry(Rect::make_xywh(x, y, child_width, item.height));
    y += item.height + margin.bottom + spacing_;
  }
}

Size VBoxLayout::measure(const Widget &parent) const {
  float h = 0.f, w = 0.f;
  std::size_t count = 0;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto width = std::max(0.f, desired.width + margin.left + margin.right);
    const auto height = std::max(0.f, desired.height + margin.top + margin.bottom);
    h += height;
    w = std::max(w, width);
    if (count++ > 0) {
      h += spacing_;
    }
  }
  return Size::make(w + padding_.left + padding_.right, h + padding_.top + padding_.bottom);
}

} // namespace yuri::ui::layout
