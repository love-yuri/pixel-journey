//
// Created by love-yuri on 2026/1/29.
//
export module yuri.ui.components:splitter;

import std;
import yuri.skia;
import yuri.ui.layout.core;
import yuri.glfw.api;
import yuri.ui.core;

using namespace ui::layout;
using namespace skia;
using namespace glfw;

export namespace ui::components {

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
    split_position_ = std::clamp(pos, min_left_width_, configured_max_left());
    mark_layout_dirty();
  }

  /**
   * 设置是否绘制分隔线，拖拽区域保持可用。
   * @param visible 是否绘制分隔线
   */
  void set_handle_visible(const bool visible) noexcept {
    handle_visible_ = visible;
  }

  /**
   * 设置左侧面板最小宽度。
   * @param w 非负且有限的宽度，有上限时不大于最大宽度
   */
  void set_min_left_width(const float w) {
    min_left_width_ = w;
    set_split_position(split_position_);
  }

  /**
   * 设置左侧面板最大宽度。
   * @param w 非负且有限的宽度，0 表示无限制，其余值不小于最小宽度
   */
  void set_max_left_width(const float w) {
    max_left_width_ = w;
    set_split_position(split_position_);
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
  /**
   * 拖动时更新分隔位置，其余移动事件照常分发并刷新光标。
   * @param x 鼠标本地横坐标
   * @param y 鼠标本地纵坐标
   */
  void mouse_move(const float x, const float y) override {
    if (dragging_) {
      const auto max_left = std::min(configured_max_left(), width());
      set_split_position(std::min(x, max_left));
      Widget::mouse_move(x, y);
      window()->set_cursor(CursorType::HResize);
      return;
    }

    const bool near = hovered_ && near_handle(x);
    handle_width_ = near ? kActiveHandleWidth : kDefaultHandleWidth;
    if (has_near_set_ && !near) {
      window()->set_cursor(CursorType::Arrow);
    }
    has_near_set_ = near;
    Widget::mouse_move(x, y);
    if (near) {
      window()->set_cursor(CursorType::HResize);
    }
  }

  /**
   * 分隔条捕获左键，避免同时按下其下方的面板控件。
   * @param x 鼠标本地横坐标
   * @param y 鼠标本地纵坐标
   */
  void mouse_left_pressed(const float x, const float y) override {
    if (!hovered_ || pressed_ || !near_handle(x)) {
      Widget::mouse_left_pressed(x, y);
      return;
    }
    // 分隔条单独捕获按下，普通面板点击仍由基类向子控件分发。
    pressed_ = true;
    dragging_ = true;
    handle_width_ = kActiveHandleWidth;
    window()->set_cursor(CursorType::HResize);
  }

  /**
   * 鼠标移出时恢复光标，已有的拖拽捕获继续生效。
   * @param x 鼠标本地横坐标
   * @param y 鼠标本地纵坐标
   */
  void on_mouse_leave(float x, float y) override {
    if (has_near_set_ && !dragging_) {
      window()->set_cursor(CursorType::Arrow);
    }

    if (!dragging_) {
      handle_width_ = kDefaultHandleWidth;
    }
    has_near_set_ = false;
  }

  /**
   * 结束拖动，按松开的位置更新分隔条和鼠标光标。
   * @param x 鼠标本地横坐标
   * @param y 鼠标本地纵坐标
   */
  void on_mouse_left_released(const float x, float y) override {
    if (!dragging_) return;
    dragging_ = false;
    has_near_set_ = hovered_ && near_handle(x);
    handle_width_ = has_near_set_ ? kActiveHandleWidth : kDefaultHandleWidth;
    window()->set_cursor(has_near_set_ ? CursorType::HResize : CursorType::Arrow);
  }

public:
  void paint(SkCanvas *canvas) override {
    if (!handle_visible_ || children_.size() < 2) return;
    canvas->drawRect(
      SkRect::MakeXYWH(
        std::min(split_position_, width()) - handle_width_ / 2.f, 0, handle_width_, height()
      ),
      paint_
    );
  }

private:
  /**
   * 判断鼠标是否靠近容器内的实际分隔位置。
   * @param x 鼠标本地横坐标
   */
  [[nodiscard]] bool near_handle(const float x) const noexcept {
    return children_.size() == 2
           && std::abs(x - std::min(split_position_, width())) <= handle_width_ / 2.f + kHitZone;
  }

  /** 获取配置的左侧上限，未限制时返回正无穷。 */
  [[nodiscard]] float configured_max_left() const noexcept {
    return max_left_width_ > 0.0f ? max_left_width_ : std::numeric_limits<float>::infinity();
  }

  float split_position_ = 220.f;                    // 分割位置
  float min_left_width_ = 0.f;                      // 左侧面板最小宽度，0 表示无限制
  float max_left_width_ = 0.f;                      // 左侧面板最大宽度，0 表示无限制
  static constexpr float kDefaultHandleWidth = 1.f; // 默认分割条宽度
  static constexpr float kActiveHandleWidth = 5.f;  // 激活后的分割条宽度
  static constexpr float kHitZone = 3.f;            // 分割条额外命中范围
  float handle_width_ = kDefaultHandleWidth;        // 当前分割条宽度
  bool dragging_ = false;                           // 是否从分隔条开始拖动
  bool has_near_set_ = false;                       // 是否因靠近分割条而设置鼠标样式
  bool handle_visible_ = true;                      // 是否绘制分隔条
  SkPaint paint_;                                   // 分割条画笔
};

void SplitterLayout::apply(Widget &parent) const {
  const auto &children = parent.children();
  const auto count = std::min(children.size(), std::size_t { 2 });
  if (count == 0) return;

  const auto parent_width = std::max(0.f, parent.width());
  const auto &splitter = static_cast<const Splitter &>(parent);
  // 单个面板占满容器，容器缩小时两个面板的区域宽度仍为非负值。
  const auto split =
    count == 1 ? parent_width : std::clamp(splitter.split_position(), 0.f, parent_width);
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
  const auto count = std::min(children.size(), std::size_t { 2 });
  for (std::size_t index = 0; index < count; ++index) {
    const auto &child = *children[index];
    if (!child.visible()) continue;
    const auto desired = child.desired_size();
    const auto margin = child.margin();
    const auto &constraints = child.size_constraints();
    width += std::max(0.f, constraints.clamp_width(desired.width()) + margin.left + margin.right);
    height =
      std::max(height, constraints.clamp_height(desired.height()) + margin.top + margin.bottom);
  }
  return SkSize::Make(width, height);
}

} // namespace ui::components
