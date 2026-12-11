//
// Created by yuri on 2026/1/29.
//

export module yuri.ui.widgets:window_base;

import yuri.glfw.api;
import yuri.skia.api;
import yuri.ui.runtime;

using namespace glfw;

export namespace ui::widgets {

class WindowBase {
public:
  virtual ~WindowBase() = default;

  /**
   * 设置鼠标
   * @param type 鼠标指针类型
   */
  void set_cursor(CursorType type);

  /**
   * 获取当前鼠标在窗口内的位置
   * @return 鼠标坐标
   */
  [[nodiscard]] virtual skia::SkPoint cursor_position() const = 0;

  /**
   * 获取当前鼠标类型
   */
  [[nodiscard]] CursorType cursor() const noexcept {
    return cursor_;
  }

  // 子类重写设置鼠标指针
  virtual void do_set_cursor(CursorType type) = 0;

  /** 窗口当前是否拥有输入焦点，未附着原生窗口的控件树视为没有焦点。 */
  [[nodiscard]] virtual bool is_focused() const noexcept {
    return false;
  }

  /** 请求窗口在下一个事件循环重新绘制。 */
  virtual void request_redraw() {
  }

protected:
  CursorType cursor_ = CursorType::Arrow; // 当前cursor
};

void WindowBase::set_cursor(const CursorType type) {
  if (type == cursor_) {
    return;
  }
  cursor_ = type;
  do_set_cursor(type);
}

} // namespace ui::widgets
