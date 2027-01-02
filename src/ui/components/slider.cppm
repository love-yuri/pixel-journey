export module yuri.ui.components:slider;

import std;
import :progress_bar;
import :border;
import yuri.core;
import yuri.graphics.types;
import yuri.ui.core;

export namespace yuri::ui::components {

/** 可拖动的水平进度条，触摸区域独立于轨道高度。 */
class Slider final : public MouseWidget {
public:
  /**
   * 创建滑杆。
   * @param parent 父控件
   */
  explicit Slider(Widget *parent);

  /**
   * 从外部同步数值，不回发用户操作信号。
   * @param value 归一化数值
   */
  void set_value(float value);

  /**
   * 设置轨道颜色。
   * @param color 未填充部分颜色
   */
  void set_track(graphics::Color color);

  /**
   * 设置进度和滑块颜色。
   * @param color 已填充部分颜色
   */
  void set_fill(graphics::Color color);

  /**
   * 设置轨道和滑块尺寸。
   * @param thickness 轨道高度
   * @param diameter 滑块直径
   */
  void set_metrics(float thickness, float diameter);

  /** 居中排列轨道与滑块。 */
  void layout_children() override;

  Signal<float> changed; // 仅用户修改时发出

protected:
  /** 按下时跳转到触点位置。 */
  bool on_mouse_press(MouseButton button, float left, float top) override;

  /** 拖动时持续更新进度。 */
  bool on_mouse_move(float left, float top) override;

  /** 松开时提交最后的位置。 */
  bool on_mouse_release(MouseButton button, float left, float top) override;

  /** 系统取消操作时恢复原值。 */
  void on_mouse_cancel(MouseButton button) override;

private:
  /**
   * 处理用户输入，跳过重复数值。
   * @param value 归一化位置
   */
  void change(float value);

  ProgressBar *bar_;                  // 进度轨道
  Border *thumb_;                     // 圆形滑块
  graphics::Color fill_ = 0xff287ac5; // 强调色
  float thickness_ = 6;               // 轨道高度
  float diameter_ = 16;               // 滑块直径
  float value_ = 0;                   // 当前进度
  float origin_ = 0;                  // 手势起点
};

} // namespace yuri::ui::components

namespace yuri::ui::components {

Slider::Slider(Widget *parent) :
  MouseWidget(parent), bar_(new ProgressBar(this)), thumb_(new Border(this)) {
  set_preferred_height(44);
  set_fill(fill_);
  thumb_->set_radius(diameter_ / 2);
}

void Slider::set_metrics(const float thickness, const float diameter) {
  thickness_ = std::max(0.f, thickness);
  diameter_ = std::max(0.f, diameter);
  thumb_->set_radius(diameter_ / 2);
  mark_layout_dirty();
}

void Slider::set_track(const graphics::Color color) {
  bar_->set_colors(color, fill_);
}

void Slider::set_fill(const graphics::Color color) {
  fill_ = color;
  bar_->set_fill(color);
  thumb_->set_background(color);
}

void Slider::set_value(const float value) {
  if (!std::isfinite(value)) {
    return;
  }
  const float next = std::clamp(value, 0.f, 1.f);
  if (next == value_) {
    return;
  }
  value_ = next;
  bar_->set_progress(next);
}

void Slider::layout_children() {
  bar_->apply_layout_geometry(
    graphics::Rect::make_xywh(0, (height_ - thickness_) / 2, width_, thickness_)
  );
  thumb_->apply_layout_geometry(
    graphics::Rect::make_xywh(
      value_ * width_ - diameter_ / 2, (height_ - diameter_) / 2, diameter_, diameter_
    )
  );
  Widget::layout_children();
}

void Slider::change(const float value) {
  const auto previous = value_;
  set_value(value);
  if (value_ != previous) {
    changed.emit(value_);
  }
}

bool Slider::on_mouse_press(const MouseButton button, const float left, const float) {
  if (button != MouseButton::Left || width_ <= 0) {
    return false;
  }
  origin_ = value_;
  change(left / width_);
  return true;
}

bool Slider::on_mouse_move(const float left, const float) {
  if (!is_pressed() || width_ <= 0) {
    return false;
  }
  change(left / width_);
  return true;
}

bool Slider::on_mouse_release(const MouseButton button, const float left, const float) {
  if (button != MouseButton::Left || width_ <= 0) {
    return false;
  }
  change(left / width_);
  return true;
}

void Slider::on_mouse_cancel(const MouseButton button) {
  if (button == MouseButton::Left) {
    change(origin_);
  }
}

} // namespace yuri::ui::components
