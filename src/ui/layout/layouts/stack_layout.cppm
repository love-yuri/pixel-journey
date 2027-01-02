export module yuri.ui.layout:stack_layout;

import yuri.ui.layout.core;
import yuri.ui.core;
import yuri.graphics.types;
import std;

using namespace yuri::graphics;

export namespace yuri::ui::layout {

/** 按声明顺序叠放所有可见子项，使用与单页堆叠布局相同的约束和对齐规则。 */
class LayersLayout final : public Layout<Widget> {
public:
  /**
   * 在指定内容区域内按外边距、约束和对齐方式放置子项。
   * @param area 内容区域
   * @param current 子项
   */
  static void arrange(Rect area, Widget *current);

  /**
   * 排列可见图层，不接管子项的可见性。
   * @param parent 图层容器
   */
  void apply(Widget &parent) const override;
};

/**
 * 同一时间只显示一个子控件的堆叠布局。
 * 子控件的可见性由布局接管，未选中的子控件不绘制、不参与命中，切换子控件应使用 show。
 * 期望尺寸取所有子控件占用尺寸的最大值，切换子控件不会改变容器大小。
 */
class StackLayout : public Layout<Widget> {
public:
  /** 创建堆叠布局，默认显示第一个子控件。 */
  StackLayout() = default;

  /**
   * 显示指定位置的子控件，并在下一次布局时生效。
   * @param index 子控件在父控件中的位置
   * @return 当前显示的子控件发生变化时返回 true，位置越界或布局尚未设置到控件上时返回 false
   */
  bool show(std::size_t index) const;

  /**
   * 显示指定的直接子控件，并在下一次布局时生效。
   * @param child 属于父控件的直接子控件
   * @return 当前显示的子控件发生变化时返回 true，child 不是直接子控件时返回 false
   */
  bool show(const Widget &child) const;

  /**
   * 仅显示当前子控件，并按期望尺寸、外边距、对齐和约束将其排列到父控件的内容区域。
   * @param parent 需要排列子控件的父控件
   */
  void apply(Widget &parent) const override;

  /**
   * 取所有子控件的期望尺寸与外边距之和的最大值，隐藏的子控件也参与测量。
   * @param parent 待测量的父控件
   * @return 容器内容的期望尺寸
   */
  [[nodiscard]] Size measure(const Widget &parent) const override;

  /**
   * 获取当前子控件在父控件中的位置。
   * @return 当前位置，没有子控件时返回 0
   */
  [[nodiscard]] std::size_t current_index() const noexcept;

  /**
   * 获取当前显示的子控件。
   * @return 当前子控件，没有子控件时返回空指针
   */
  [[nodiscard]] Widget *current_child() const noexcept;

private:
  /**
   * 切换当前子控件，并使所属控件重新布局。
   * @param index 子控件在父控件中的位置
   * @param child 与 index 对应的直接子控件
   * @return 当前显示的子控件发生变化时返回 true
   */
  bool select(std::size_t index, Widget *child) const;

  /**
   * 找出实际显示的子控件并同步位置；子控件被移除后优先保持原控件，否则退回原位置上的控件。
   * @param children 父控件的子控件列表
   * @return 当前子控件，列表为空时返回空指针
   */
  [[nodiscard]] Widget *resolve(const std::vector<Widget *> &children) const;

  mutable std::size_t index_ = 0;     // 当前子控件的位置
  mutable Widget *current_ = nullptr; // 当前子控件，尚未解析或已没有子控件时为空指针
};

bool StackLayout::show(const std::size_t index) const {
  const auto *const parent = owner();
  if (parent == nullptr || index >= parent->children().size()) {
    return false;
  }
  return select(index, parent->children()[index]);
}

bool StackLayout::show(const Widget &child) const {
  const auto *const parent = owner();
  if (parent == nullptr) {
    return false;
  }

  const auto &children = parent->children();
  const auto it = std::ranges::find(children, &child);
  if (it == children.end()) {
    return false;
  }
  return select(static_cast<std::size_t>(it - children.begin()), *it);
}

void LayersLayout::arrange(const Rect area, Widget *const current) {
  const auto margin = current->margin();
  const auto desired = current->desired_size();
  const auto &constraints = current->size_constraints();
  const auto available_width = std::max(0.f, area.width() - margin.left - margin.right);
  const auto available_height = std::max(0.f, area.height() - margin.top - margin.bottom);
  const auto horizontal = current->horizontal_alignment();
  const auto vertical = current->vertical_alignment();
  // 拉伸的子控件填满扣除外边距的区域，其余对齐方式使用不超过可用区域的期望尺寸。
  const auto width = horizontal == HorizontalAlignment::Stretch ?
                       available_width :
                       std::min(desired.width, available_width);
  const auto height = vertical == VerticalAlignment::Stretch ?
                        available_height :
                        std::min(desired.height, available_height);
  const auto child_width = constraints.clamp_width(width);
  const auto child_height = constraints.clamp_height(height);
  const auto x =
    area.x() + margin.left + calc_aligned_offset(horizontal, available_width, child_width);
  const auto y =
    area.y() + margin.top + calc_aligned_offset(vertical, available_height, child_height);
  current->apply_layout_geometry(Rect::make_xywh(x, y, child_width, child_height));
}

void LayersLayout::apply(Widget &parent) const {
  for (auto *const child : parent.children()) {
    if (child->visible()) {
      arrange(parent.local_bounds(), child);
    }
  }
}

void StackLayout::apply(Widget &parent) const {
  auto &children = parent.children();
  auto *const current = resolve(children);
  for (auto *const child : children) {
    child->set_visible(child == current);
  }
  if (current) {
    LayersLayout::arrange(parent.local_bounds(), current);
  }
}

Size StackLayout::measure(const Widget &parent) const {
  auto size = Size::make_empty();
  for (const auto *const child : parent.children()) {
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    size.set(
      std::max(size.width, desired.width + margin.left + margin.right),
      std::max(size.height, desired.height + margin.top + margin.bottom)
    );
  }
  return size;
}

std::size_t StackLayout::current_index() const noexcept {
  return current_child() == nullptr ? 0 : index_;
}

Widget *StackLayout::current_child() const noexcept {
  if (owner() == nullptr) {
    return nullptr;
  }
  return resolve(owner()->children());
}

bool StackLayout::select(const std::size_t index, Widget *const child) const {
  if (child == resolve(owner()->children())) {
    return false;
  }

  index_ = index;
  current_ = child;
  invalidate();
  return true;
}

Widget *StackLayout::resolve(const std::vector<Widget *> &children) const {
  if (children.empty()) {
    current_ = nullptr;
    return nullptr;
  }

  if (current_ == nullptr) {
    // 尚未解析过子控件，显示第一个。
    index_ = 0;
  } else if (const auto it = std::ranges::find(children, current_); it != children.end()) {
    // 原控件仍在，其前面的控件被移除时位置随之前移。
    index_ = static_cast<std::size_t>(it - children.begin());
  } else {
    // 原控件已被移除，退回同一位置上的控件；它是最后一个时取末位。
    index_ = std::min(index_, children.size() - 1);
  }
  return current_ = children[index_];
}

} // namespace yuri::ui::layout
