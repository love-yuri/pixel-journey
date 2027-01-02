export module yuri.ui.components:drag_handle;

import std;
import yuri.ui.core;
import yuri.core;

export namespace yuri::ui::components {

/** 横向拖柄，按窗口坐标计算位移，控件自身跟随手指移动不会改变增量。按下后独占指针直到松开。 */
class DragHandle final : public MouseWidget {
public:
  /**
   * 设置区分点击与拖动的水平阈值。
   * @param threshold 本地布局单位
   * @param parent 父控件
   */
  DragHandle(const float threshold, Widget *parent) : MouseWidget(parent), threshold_(threshold) {
  }

  /**
   * 限定允许开始拖动的顶部区域，子控件仍优先响应点击。
   * @param height 起始区域高度，默认整个控件可拖动
   */
  void set_activation_height(const float height) {
    activation_height_ = std::max(0.f, height);
  }

  Signal<> clicked;      // 未达到阈值并在原控件内释放
  Signal<float> dragged; // 相对按下点的水平位移
  Signal<bool> finished; // 拖动结束，参数表示是否取消
  Signal<> pressed;      // 按下并捕获指针
  Signal<> released;     // 松开或系统取消捕获
  Property<bool> active; // 触摸或悬停反馈

protected:
  /** 指针进入时高亮。 */
  void on_mouse_enter(float, float) override {
    active = true;
  }

  /** 离开时仅在手势期间保持高亮。 */
  void on_mouse_leave(float, float) override {
    active = is_pressed();
  }

  /** 记录按下位置并捕获指针；手势进行中忽略其它按键。 */
  bool on_mouse_press(MouseButton button, float left, float top) override;

  /** 按水平阈值分离点击和拖动。 */
  bool on_mouse_move(float left, float top) override;

  /** 释放指针并提交手势。 */
  bool on_mouse_release(MouseButton button, float left, float top) override;

  /** 系统中断时只回滚拖动。 */
  void on_mouse_cancel(MouseButton button) override;

  /** 手势期间吞掉滚轮，避免其它控件响应。 */
  bool on_mouse_wheel(float delta_x, float delta_y) override;

private:
  float threshold_;                                             // 水平移动阈值
  float activation_height_ = std::numeric_limits<float>::max(); // 顶部可拖动区域高度
  bool tracking_ = false;                                       // 按下点位于起始区域
  float origin_ = 0;                                            // 窗口内按下位置
  bool dragging_ = false;                                       // 是否已经进入拖动
};

} // namespace yuri::ui::components

namespace yuri::ui::components {

bool DragHandle::on_mouse_press(const MouseButton button, const float, const float top) {
  if (tracking_) {
    return true;
  }
  if (button != MouseButton::Left) {
    return false;
  }
  tracking_ = top >= 0 && top < activation_height_;
  if (!tracking_) {
    return false;
  }
  origin_ = window().cursor_position().x;
  dragging_ = false;
  active = true;
  // 按下后到松开前只接收移动事件，其它控件的悬停、滚轮和按键都被挡住。
  grab_mouse();
  pressed.emit();
  return true;
}

bool DragHandle::on_mouse_move(const float left, const float) {
  if (!tracking_) {
    return false;
  }
  // 两点按同一帧的布局换算，拖柄自身移动不会改变位移。
  const float delta = left - map_from_ancestor(&window().content(), { origin_, 0.f }).x;
  if (!dragging_ && std::abs(delta) < threshold_) {
    return true;
  }
  dragging_ = true;
  dragged.emit(delta);
  return true;
}

bool DragHandle::on_mouse_release(const MouseButton button, const float left, const float top) {
  if (!tracking_) {
    return false;
  }
  if (button != MouseButton::Left) {
    return true;
  }
  tracking_ = false;
  const bool inside = left >= 0.f && top >= 0.f && left < width() && top < height();
  active = false;
  release_mouse();
  released.emit();
  if (std::exchange(dragging_, false)) {
    finished.emit(false);
  } else if (inside) {
    clicked.emit();
  }
  return true;
}

void DragHandle::on_mouse_cancel(const MouseButton button) {
  if (!tracking_) {
    return;
  }
  tracking_ = false;
  active = false;
  release_mouse();
  released.emit();
  if (std::exchange(dragging_, false)) {
    finished.emit(true);
  }
}

bool DragHandle::on_mouse_wheel(float, float) {
  return tracking_;
}

} // namespace yuri::ui::components
