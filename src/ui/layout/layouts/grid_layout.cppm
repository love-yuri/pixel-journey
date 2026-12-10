//
// 等分网格布局
//

export module yuri.ui.layout:grid_layout;

import std;
import yuri.ui.layout.core;
import yuri.ui.widgets;
import yuri.skia.api;

using ui::widgets::Widget;
using namespace skia;

export namespace ui::layout {

/** 将可用区域按列等分的网格布局，每个单元等宽等高。 */
class UniformGridLayout final : public Layout<Widget> {
public:
  /**
   * 创建等分网格布局。
   * @param columns 列数，至少为一
   * @param spacing 单元间距
   */
  explicit UniformGridLayout(int columns, float spacing = 0.0f);

  /**
   * 设置列数并触发重新布局。
   * @param columns 列数，至少为一
   */
  void set_columns(int columns);

  /** 获取列数。 */
  [[nodiscard]] int columns() const noexcept {
    return columns_;
  }

  /**
   * 按行列等分可用区域排列可见子控件。
   * @param parent 拥有此布局的控件
   */
  void apply(Widget &parent) const override;

  /**
   * 测量容纳全部可见子控件所需的网格尺寸。
   * @param parent 待测量的父控件
   * @return 网格内容的期望尺寸
   */
  [[nodiscard]] SkSize measure(const Widget &parent) const override;

private:
  int columns_ = 1; // 列数
};

} // namespace ui::layout

namespace ui::layout {

UniformGridLayout::UniformGridLayout(const int columns, const float spacing) :
  columns_(std::max(1, columns)) {
  spacing_ = std::max(0.0f, spacing);
}

void UniformGridLayout::set_columns(const int columns) {
  const auto next = std::max(1, columns);
  if (next == columns_) {
    return;
  }
  columns_ = next;
  invalidate();
}

void UniformGridLayout::apply(Widget &parent) const {
  std::vector<Widget *> children;
  children.reserve(parent.children().size());
  for (auto *const child : parent.children()) {
    if (child->visible()) {
      children.push_back(child);
    }
  }
  if (children.empty()) {
    return;
  }

  const int columns = columns_;
  const int rows = static_cast<int>(
    (children.size() + static_cast<std::size_t>(columns) - 1) / static_cast<std::size_t>(columns)
  );
  const float cell_width = std::max(
    0.0f,
    (parent.width() - spacing_ * static_cast<float>(columns - 1)) / static_cast<float>(columns)
  );
  const float cell_height = std::max(
    0.0f, (parent.height() - spacing_ * static_cast<float>(rows - 1)) / static_cast<float>(rows)
  );

  for (std::size_t index = 0; index < children.size(); ++index) {
    auto *const child = children[index];
    const auto margin = child->margin();
    const auto &constraints = child->size_constraints();
    const int column = static_cast<int>(index % static_cast<std::size_t>(columns));
    const int row = static_cast<int>(index / static_cast<std::size_t>(columns));
    const float x = static_cast<float>(column) * (cell_width + spacing_) + margin.left;
    const float y = static_cast<float>(row) * (cell_height + spacing_) + margin.top;
    const float width =
      constraints.clamp_width(std::max(0.0f, cell_width - margin.left - margin.right));
    const float height =
      constraints.clamp_height(std::max(0.0f, cell_height - margin.top - margin.bottom));
    child->apply_layout_geometry(SkRect::MakeXYWH(x, y, width, height));
  }
}

SkSize UniformGridLayout::measure(const Widget &parent) const {
  float cell_width = 0.0f;
  float cell_height = 0.0f;
  std::size_t count = 0;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    cell_width = std::max(cell_width, desired.width() + margin.left + margin.right);
    cell_height = std::max(cell_height, desired.height() + margin.top + margin.bottom);
    ++count;
  }
  if (count == 0) {
    return SkSize::MakeEmpty();
  }

  const int columns = columns_;
  const int rows = static_cast<int>(
    (count + static_cast<std::size_t>(columns) - 1) / static_cast<std::size_t>(columns)
  );
  return SkSize::Make(
    static_cast<float>(columns) * cell_width + spacing_ * static_cast<float>(columns - 1),
    static_cast<float>(rows) * cell_height + spacing_ * static_cast<float>(rows - 1)
  );
}

} // namespace ui::layout
