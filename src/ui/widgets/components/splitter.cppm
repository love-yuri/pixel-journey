//
// Created by love-yuri on 2026/1/29.
//
export module yuri.ui.widgets:splitter;

import std;
import yuri.skia;
import yuri.ui.layout.core;
import :base;

using namespace ui::layout;
using namespace skia;

export namespace ui::widgets {

enum class SplitterOrientation {
  Horizontal,
  Vertical,
};

class Splitter;

class SplitterLayout : public Layout<Widget> {
public:
  /**
   * 根据分割位置排列面板。
   * @param parent 拥有当前布局的分割控件
   */
  void apply(Widget &parent) const override;

  /**
   * 汇总两个面板的期望尺寸和外边距。
   * @param parent 分割容器
   * @return 面板内容所需的自然尺寸
   */
  [[nodiscard]] SkSize measure(const Widget &parent) const override;
};

class Splitter : public Widget {
public:
  explicit Splitter(Widget *parent) :
    Widget(parent), paint_(SkPaintBuilder().setColor(skia_colors::gray).build()) {
    set_layout(new SplitterLayout());
  }

  // 设置分割位置
  void set_split_position(const float pos) {
    split_position_ = std::clamp(pos, effective_min_left(), effective_max_left());
    mark_layout_dirty();
  }

  // 设置左侧面板最小宽度
  void set_min_left_width(const float w) {
    min_left_width_ = w;
    split_position_ = std::max(split_position_, w);
  }

  // 设置左侧面板最大宽度
  void set_max_left_width(const float w) {
    max_left_width_ = w;
    split_position_ = std::min(split_position_, w);
  }

  // split的位置
  [[nodiscard]] float split_position() const {
    return split_position_;
  }

  // 左侧最小宽度
  [[nodiscard]] float min_left_width() const {
    return min_left_width_;
  }

  // 左侧最大宽度
  [[nodiscard]] float max_left_width() const {
    return max_left_width_;
  }

  void add_widget(Widget *widget) override {
    if (children_.size() >= 2) return;
    Widget::add_widget(widget);
    mark_layout_dirty();
  }

protected:
  void on_mouse_move(const float x, const float y) override {
    if (dragging_) {
      split_position_ = std::clamp(x, effective_min_left(), effective_max_left());
      mark_layout_dirty();
    } else {
      const bool near = std::abs(x - split_position_) <= handle_width_ / 2.f + kHitZone;
      handle_width_ = near ? kActiveHandleWidth : kDefaultHandleWidth;
      if (near) {
        window()->setCursor(CursorType::HResize);
        has_near_set_ = true;
      } else if (has_near_set_) {
        window()->setCursor(CursorType::Arrow);
        has_near_set_ = false;
      }
    }
  }

  void on_mouse_left_pressed(const float x, const float y) override {
    if (std::abs(x - split_position_) <= handle_width_ / 2.f + kHitZone) {
      dragging_ = true;
      handle_width_ = kActiveHandleWidth;
      window()->setCursor(CursorType::HResize);
    }
  }

  void on_mouse_left_released(float x, float y) override {
    if (dragging_) {
      window()->setCursor(CursorType::Arrow);
      dragging_ = false;
    }
    handle_width_ = kDefaultHandleWidth;
  }

public:
  void paint(SkCanvas *canvas) override {
    if (children_.size() < 2) return;
    canvas->drawRect(SkRect::MakeXYWH(split_position_ - handle_width_ / 2.f, 0, handle_width_, height()),
                     paint_);
  }

private:
  // 计算有效的左侧最小宽度
  [[nodiscard]] float effective_min_left() const {
    return min_left_width_ > 0.f ? min_left_width_ : 0.f;
  }
  // 计算有效的左侧最大宽度
  [[nodiscard]] float effective_max_left() const {
    return max_left_width_ > 0.f ? std::min(max_left_width_, width()) : width();
  }

  float split_position_ = 220.f;                    // 分割位置
  float min_left_width_ = 0.f;                      // 左侧面板最小宽度，0 表示无限制
  float max_left_width_ = 0.f;                      // 左侧面板最大宽度，0 表示无限制
  static constexpr float kDefaultHandleWidth = 1.f; // 默认分割条宽度
  static constexpr float kActiveHandleWidth = 5.f;  // 激活后的分割条宽度
  static constexpr float kHitZone = 3.f;            // 分割条额外命中范围
  float handle_width_ = kDefaultHandleWidth;        // 当前分割条宽度
  bool dragging_ = false;                           // 是否正在拖动
  bool has_near_set_ = false;                       // 是否因靠近分割条而设置鼠标样式
  SkPaint paint_;                                   // 分割条画笔
};

void SplitterLayout::apply(Widget &parent) const {
  const auto &children = parent.children();
  const auto count = std::min(children.size(), std::size_t{2});
  if (count == 0) return;

  const auto parent_width = std::max(0.f, parent.width());
  const auto &splitter = static_cast<const Splitter &>(parent);
  // 单个面板占满容器，容器缩小时两个面板的区域宽度仍为非负值。
  const auto split = count == 1 ? parent_width :
                                  std::clamp(splitter.split_position(), 0.f, parent_width);
  for (std::size_t index = 0; index < count; ++index) {
    auto &child = *children[index];
    if (!child.visible()) continue;

    const auto panel_x = index == 0 ? 0.f : split;
    const auto panel_width = index == 0 ? split : parent_width - split;
    const auto margin = child.margin();
    const auto desired = child.desired_size();
    const auto &constraints = child.size_constraints();
    const auto available_width = std::max(0.f, panel_width - margin.left - margin.right);
    const auto available_height = std::max(0.f, parent.height() - margin.top - margin.bottom);
    const auto horizontal = child.horizontal_alignment();
    const auto vertical = child.vertical_alignment();
    const auto width = constraints.clamp_width(
      horizontal == HorizontalAlignment::Stretch ? available_width :
                                                   std::min(available_width, desired.width())
    );
    const auto height = constraints.clamp_height(
      vertical == VerticalAlignment::Stretch ? available_height :
                                               std::min(available_height, desired.height())
    );
    const auto x = panel_x + margin.left + calc_aligned_offset(horizontal, available_width, width);
    const auto y = margin.top + calc_aligned_offset(vertical, available_height, height);
    child.apply_layout_geometry(SkRect::MakeXYWH(x, y, width, height));
  }
}

SkSize SplitterLayout::measure(const Widget &parent) const {
  float width = 0.f;
  float height = 0.f;
  const auto &children = parent.children();
  const auto count = std::min(children.size(), std::size_t{2});
  for (std::size_t index = 0; index < count; ++index) {
    const auto &child = *children[index];
    if (!child.visible()) continue;
    const auto desired = child.desired_size();
    const auto margin = child.margin();
    const auto &constraints = child.size_constraints();
    width += std::max(0.f, constraints.clamp_width(desired.width()) + margin.left + margin.right);
    height = std::max(height, constraints.clamp_height(desired.height()) + margin.top + margin.bottom);
  }
  return SkSize::Make(width, height);
}

} // namespace ui::widgets
