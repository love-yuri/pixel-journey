//
// 可交互控件：需要鼠标的控件继承 MouseWidget。纯 Widget 不参与鼠标分发，
// 悬停路径和按键捕获由宿主的 MouseRouter 集中保存，控件自身只保留查询用的状态位。
//
export module yuri.ui.core:mouse_widget;

import :widget_base;
import yuri.platform;
import std;

export namespace yuri::ui {

using platform::CursorShape; // 指针形状
using platform::MouseButton; // 鼠标按键

/**
 * 某个按键的位掩码， pressed_ 用它记录在本控件上按下的按键。
 * @param button 鼠标按键
 * @return 该按键对应的位
 */
constexpr std::uint8_t button_mask(const MouseButton button) noexcept {
  return static_cast<std::uint8_t>(1u << static_cast<unsigned>(button));
}

class MouseWidget; // 可交互控件，定义见下

/**
 * 控件是否是当前悬停路径的最内层可交互控件，即指针正下方的事件目标。
 * 嵌套的可交互控件用它区分“事件发给我”和“事件发给我的内层控件”。
 * 实现在 :window_base，通过控件所属宿主的路由器查询。
 * @param widget 待查询的控件
 * @return 控件是事件目标时为真，未挂载到宿主时为假
 */
bool is_mouse_target(const MouseWidget &widget) noexcept;

/**
 * 开始或结束对指针的显式捕获。实现在 :window_base。
 * @param widget 发起捕获的控件
 * @param grabbed 为真时捕获，为假时释放
 */
void set_mouse_grab(MouseWidget &widget, bool grabbed) noexcept;

/**
 * 可交互控件改变了悬停时的指针形状，让所属宿主立即重新解析。实现在 :window_base。
 * @param widget 改变了指针形状的控件
 */
void notify_cursor_changed(MouseWidget &widget) noexcept;

/**
 * 可交互控件：参与鼠标命中并接收鼠标事件。
 * 事件沿命中路径由内向外传播，处理器返回 true 表示已处理，外层控件不再收到这一事件。
 * 处理器在宿主分发事件时同步调用，其中的坐标是本控件坐标系（左上角为原点）。
 */
class MouseWidget : public Widget {
public:
  /**
   * 创建可交互控件。
   * @param parent 父控件，可为空
   */
  explicit MouseWidget(Widget *parent = nullptr);

  /** 在交互状态的生命周期结束之前摘掉路由引用。 */
  ~MouseWidget() override;

  /** 指针当前是否悬停在本控件上。 */
  [[nodiscard]] inline bool is_hovered() const noexcept {
    return hovered_;
  }

  /**
   * 指定按键是否在本控件上按下且尚未松开。
   * @param button 鼠标按键
   * @return 按键仍处于按下状态时为真
   */
  [[nodiscard]] inline bool
  is_pressed(const MouseButton button = MouseButton::Left) const noexcept {
    return (pressed_ & button_mask(button)) != 0;
  }

  /** 本控件是否是指针正下方的事件目标；嵌套的可交互控件用它区分事件该由谁处理。 */
  [[nodiscard]] inline bool is_mouse_target() const noexcept {
    return ui::is_mouse_target(*this); // 限定名字，避免递归调用本成员函数
  }

  /** 获取悬停在本控件上时使用的指针形状，空值表示沿用外层控件或窗口的指针。 */
  [[nodiscard]] inline std::optional<CursorShape> cursor() const noexcept {
    return cursor_;
  }

  /**
   * 设置悬停在本控件上时使用的指针形状，立即生效。
   * 由内向外找到的第一个显式设置的形状生效，离开控件后自动恢复外层的指针。
   * 可以在移动回调里随指针位置反复设置，不要求悬停路径发生变化。
   * @param shape 指针形状，空值表示沿用外层
   */
  inline void set_cursor(const std::optional<CursorShape> shape) noexcept {
    if (cursor_ == shape) {
      return;
    }
    cursor_ = shape;
    notify_cursor_changed(*this);
  }

  /**
   * 捕获指针：之后的移动、按键和滚轮事件都只发给本控件及其外层，
   * 直到松开按键后调用 release_mouse()，或本控件被销毁。
   */
  inline void grab_mouse() noexcept {
    set_mouse_grab(*this, true);
  }

  /** 结束 grab_mouse() 建立的捕获，悬停在下一次指针移动时重新计算。 */
  inline void release_mouse() noexcept {
    set_mouse_grab(*this, false);
  }

  /** 本控件是否正持有指针捕获。 */
  [[nodiscard]] inline bool has_mouse_grab() const noexcept {
    return grabbed_;
  }

protected:
  /**
   * 指针进入本控件，由外向内逐级调用。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   */
  virtual void on_mouse_enter(float x, float y) {
  }

  /**
   * 指针离开本控件，由内向外逐级调用；按住按键拖出时同样触发，但按下记录保留，松开仍然到达。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   */
  virtual void on_mouse_leave(float x, float y) {
  }

  /**
   * 指针在本控件上移动，或捕获期间在控件外移动。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 保留兼容，移动发给整条路径，返回值不影响分发
   */
  virtual bool on_mouse_move(float x, float y) {
    return false;
  }

  /**
   * 鼠标按键按下。只有悬停路径上的控件才会收到。
   * @param button 按下的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 是否已处理；处理后外层控件不再收到这次按下，松开也只发给收到按下的控件
   */
  virtual bool on_mouse_press(MouseButton button, float x, float y) {
    return false;
  }

  /**
   * 鼠标按键松开，只发给曾收到该按键按下的控件，位置可能在本控件之外。
   * @param button 松开的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 保留兼容，松开总与按下配对，返回值不影响分发
   */
  virtual bool on_mouse_release(MouseButton button, float x, float y) {
    return false;
  }

  /**
   * 系统取消按键捕获，只清理交互状态，不提交点击或拖动。
   * @param button 被取消的按键
   */
  virtual void on_mouse_cancel(MouseButton button) {
  }

  /**
   * 滚轮。由内向外传播，适合让嵌套的滚动区域在边界处把滚动交给外层。
   * @param delta_x 水平滚动量，单位为档，正值向右
   * @param delta_y 垂直滚动量，单位为档，正值向上
   * @return 是否已处理；处理后外层控件不再收到这次滚动
   */
  virtual bool on_mouse_wheel(float delta_x, float delta_y) {
    return false;
  }

  /**
   * 命中检测：指针位于本控件 (x, y) 且同时命中子控件时，是否由本控件接管而不下发给子控件。
   * 分隔条、滚动条这类画在子控件上方的区域用它优先于子控件获得事件。
   * 本函数在命中检测期间调用，必须是纯查询，不能改动控件树。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 为真时本控件成为命中路径的终点
   */
  virtual bool intercept_children(float x, float y) {
    return false;
  }

private:
  friend class MouseRouter; // 路由器维护悬停、按下与捕获状态
  friend class WindowBase;  // 宿主按悬停路径解析指针形状

  std::optional<CursorShape> cursor_; // 悬停时使用的指针形状，空值表示沿用外层
  std::uint32_t dispatch_stamp_ = 0;  // 最近一次收到移动事件时的分发序号
  std::uint8_t pressed_ = 0;          // 在本控件上按下且尚未松开的按键位掩码
  bool hovered_ = false;              // 指针是否悬停在本控件上
  bool grabbed_ = false;              // 本控件是否持有指针捕获
};

MouseWidget::~MouseWidget() {
  if (attached_window()) {
    attach_tree(*this, nullptr);
  }
}

MouseWidget::MouseWidget(Widget *parent) : Widget(parent) {
  // 标记在基类构造完成之后才生效，此前不会有事件到达本控件
  mouse_handler_ = true;
}

} // namespace yuri::ui
