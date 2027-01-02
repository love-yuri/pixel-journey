//
// Created by love-yuri on 2026/1/29.
//
export module yuri.ui.components:splitter;

import std;
import yuri.graphics;
import yuri.ui.layout.core;
import yuri.ui.core;

using namespace yuri::ui::layout;
using namespace yuri::graphics;

export namespace yuri::ui::components {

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
  [[nodiscard]] Size measure(const Widget &parent) const override;
};

/**
 * 把客户区分成两栏的分隔控件。指针靠近分隔条时分隔条成为悬停目标，
 * 按住后拖动改变分隔位置；其余位置的事件照常交给两侧的面板。
 */
class Splitter : public MouseWidget {
public:
  /**
   * 创建分隔控件并安装左右布局。
   * @param parent 父控件
   */
  explicit Splitter(Widget *parent);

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
    if (children_.size() >= 2) {
      return;
    }
    Widget::add_widget(widget);
    mark_layout_dirty();
  }

protected:
  /**
   * 指针靠近分隔条时由分隔条接管，不再下发给两侧的面板。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 指针在分隔条的命中范围内时为真
   */
  bool intercept_children(float x, float y) override;

  /**
   * 指针进入时按进入位置同步分隔条的粗细和指针形状。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   */
  void on_mouse_enter(float x, float y) override;

  /**
   * 指针离开时分隔条恢复原粗细、指针恢复默认；拖动中的分隔条保持不变。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   */
  void on_mouse_leave(float x, float y) override;

  /**
   * 拖动时让分隔位置跟随指针；否则按指针是否靠近分隔条同步粗细和指针形状。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 正在拖动时为真
   */
  bool on_mouse_move(float x, float y) override;

  /**
   * 在分隔条上按下左键开始拖动。
   * @param button 按下的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 开始拖动时为真，面板不会收到这次按下
   */
  bool on_mouse_press(MouseButton button, float x, float y) override;

  /**
   * 松开左键结束拖动。
   * @param button 松开的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 结束拖动时为真
   */
  bool on_mouse_release(MouseButton button, float x, float y) override;

  /** 捕获丢失时终止拖动。 */
  void on_mouse_cancel(const MouseButton button) override {
    if (button == MouseButton::Left) {
      dragging_ = false;
      set_near_handle(false);
    }
  }

public:
  void paint(Canvas *canvas) override {
    if (!handle_visible_ || children_.size() < 2) {
      return;
    }
    canvas->draw_rect(
      Rect::make_xywh(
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

  /**
   * 指针在分隔条的命中范围内时分隔条加粗、指针换成水平调整，否则两者都恢复。
   * 本控件在两侧面板上也是悬停路径的外层，所以指针形状不能一次设好，必须随位置切换。
   * @param near 指针是否在分隔条上
   */
  void set_near_handle(bool near);

  float split_position_ = 220.f;                    // 分割位置
  float min_left_width_ = 0.f;                      // 左侧面板最小宽度，0 表示无限制
  float max_left_width_ = 0.f;                      // 左侧面板最大宽度，0 表示无限制
  static constexpr float kDefaultHandleWidth = 1.f; // 默认分割条宽度
  static constexpr float kActiveHandleWidth = 5.f;  // 激活后的分割条宽度
  static constexpr float kHitZone = 3.f;            // 分割条额外命中范围
  float handle_width_ = kDefaultHandleWidth;        // 当前分割条宽度
  bool dragging_ = false;                           // 是否从分割条开始拖动
  bool handle_visible_ = true;                      // 是否绘制分割条
  Paint paint_;                                     // 分割条画笔
};

Splitter::Splitter(Widget *parent) :
  MouseWidget(parent), paint_(PaintBuilder().set_color(colors::gray).build()) {
  set_layout(new SplitterLayout());
}

bool Splitter::intercept_children(const float x, const float y) {
  static_cast<void>(y);
  return near_handle(x);
}

void Splitter::on_mouse_enter(const float x, const float y) {
  static_cast<void>(y);
  // 指针直接落在分隔条上时可能没有移动事件，按进入的位置同步一次
  set_near_handle(near_handle(x));
}

void Splitter::on_mouse_leave(const float x, const float y) {
  static_cast<void>(x);
  static_cast<void>(y);
  // 按住分隔条拖出命中范围后分隔条仍然加粗、指针保持调整形状，直到松开
  if (dragging_) {
    return;
  }
  set_near_handle(false);
}

bool Splitter::on_mouse_move(const float x, const float y) {
  static_cast<void>(y);
  if (dragging_) {
    set_split_position(std::min(x, std::min(configured_max_left(), width())));
    return true;
  }
  set_near_handle(near_handle(x));
  return false;
}

bool Splitter::on_mouse_press(const MouseButton button, const float x, const float y) {
  static_cast<void>(y);
  // 只有指针停在分隔条上时本控件才会收到按下，面板上的按下直接由面板处理
  if (button != MouseButton::Left || dragging_ || !near_handle(x)) {
    return false;
  }
  dragging_ = true;
  set_near_handle(true);
  return true;
}

bool Splitter::on_mouse_release(const MouseButton button, const float x, const float y) {
  static_cast<void>(y);
  if (button != MouseButton::Left || !dragging_) {
    return false;
  }
  dragging_ = false;
  set_near_handle(near_handle(x));
  return true;
}

void Splitter::set_near_handle(const bool near) {
  const float next_width = near ? kActiveHandleWidth : kDefaultHandleWidth;
  if (handle_width_ != next_width) {
    handle_width_ = next_width;
    request_repaint();
  }
  set_cursor(near ? std::optional(CursorShape::HResize) : std::nullopt);
}

void SplitterLayout::apply(Widget &parent) const {
  const auto &children = parent.children();
  const auto count = std::min(children.size(), std::size_t { 2 });
  if (count == 0) {
    return;
  }

  const auto parent_width = std::max(0.f, parent.width());
  const auto &splitter = static_cast<const Splitter &>(parent);
  // 单个面板占满容器，容器缩小时两个面板的区域宽度仍为非负值。
  const auto split =
    count == 1 ? parent_width : std::clamp(splitter.split_position(), 0.f, parent_width);
  for (std::size_t index = 0; index < count; ++index) {
    auto &child = *children[index];
    if (!child.visible()) {
      continue;
    }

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
                                                   std::min(available_width, desired.width)
    );
    const auto height = constraints.clamp_height(
      vertical == VerticalAlignment::Stretch ? available_height :
                                               std::min(available_height, desired.height)
    );
    const auto x = panel_x + margin.left + calc_aligned_offset(horizontal, available_width, width);
    const auto y = margin.top + calc_aligned_offset(vertical, available_height, height);
    child.apply_layout_geometry(Rect::make_xywh(x, y, width, height));
  }
}

Size SplitterLayout::measure(const Widget &parent) const {
  float width = 0.f;
  float height = 0.f;
  const auto &children = parent.children();
  const auto count = std::min(children.size(), std::size_t { 2 });
  for (std::size_t index = 0; index < count; ++index) {
    const auto &child = *children[index];
    if (!child.visible()) {
      continue;
    }
    const auto desired = child.desired_size();
    const auto margin = child.margin();
    const auto &constraints = child.size_constraints();
    width += std::max(0.f, constraints.clamp_width(desired.width) + margin.left + margin.right);
    height =
      std::max(height, constraints.clamp_height(desired.height) + margin.top + margin.bottom);
  }
  return Size::make(width, height);
}

} // namespace yuri::ui::components
