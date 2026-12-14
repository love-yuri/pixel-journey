//
// 控件树宿主：接收平台事件，把指针事件路由到控件树，并跟踪重绘请求。
// Window 在此基础上接入原生窗口和渲染；不接平台的宿主（如测试）可以直接驱动控件树。
//
export module yuri.ui.core:window_base;

import :widget_base;
import :mouse_widget;
import :mouse_router;
import yuri.graphics.types;
import yuri.ui.animation;
import yuri.platform;
import std;

using namespace yuri::graphics;

export namespace yuri::ui {

using platform::CursorShape; // 指针形状
using platform::WindowHints; // 窗口样式
using platform::WindowEvent; // 平台窗口事件

/**
 * 控件树的宿主。
 * 持有事件入口并把平台事件翻译成鼠标路由，跟踪重绘请求；指针形状取悬停路径上
 * 由内向外第一个显式设置的形状，没有时使用窗口的显式设置或默认箭头。
 * 动画通过 AnimationSink 向宿主请求重绘，宿主销毁时自动取消这些动画。
 */
class WindowBase : public platform::WindowHandler, public AnimationSink {
public:
  /**
   * 创建拥有控件树的宿主。初始内容尺寸取根控件的当前尺寸。
   * @param content 作为事件入口的根控件
   * @throws std::invalid_argument content 为空
   */
  explicit WindowBase(std::unique_ptr<Widget> content);

  /**
   * 创建引用外部控件树的宿主，入口可以是另一棵控件树里的一棵子树。
   * 控件树可以先于宿主销毁，宿主随后忽略全部事件。
   * @param content 作为事件入口的根控件
   */
  explicit WindowBase(Widget &content);

  /** 取消本宿主的动画，并把控件树从宿主上摘除。 */
  ~WindowBase() override;

  /** 获取作为事件入口的根控件。 */
  [[nodiscard]] inline Widget &content() const noexcept {
    return *root_;
  }

  /** 获取控件树的鼠标路由器。 */
  [[nodiscard]] inline MouseRouter &mouse_router() noexcept {
    return router_;
  }

  /** 获取控件树的鼠标路由器。 */
  [[nodiscard]] inline const MouseRouter &mouse_router() const noexcept {
    return router_;
  }

  /** 把平台窗口事件按类型交给下面的事件入口。 */
  void handle_event(const WindowEvent &event) override;

  /** 指针进入内容区：只同步悬停，不发送移动事件。 */
  virtual void on_pointer_enter(float x, float y);

  /** 指针在内容区内移动，坐标为内容区逻辑像素。 */
  virtual void on_pointer_motion(float x, float y);

  /** 指针按下或松开；坐标为内容区逻辑像素。 */
  virtual void on_pointer_button(MouseButton button, bool pressed, float x, float y);

  /** 滚轮，滚动量以档为单位；坐标为内容区逻辑像素。 */
  virtual void on_pointer_axis(float x, float y, float delta_x, float delta_y);

  /** 指针离开内容区；按住按键时移动事件仍会继续到达。 */
  virtual void on_pointer_leave();

  /** 按键按下。 */
  virtual void on_key_press(platform::Key key, platform::Modifiers modifiers);

  /** 按键松开。 */
  virtual void on_key_release(platform::Key key, platform::Modifiers modifiers);

  /** 文本输入，UTF-8 编码。 */
  virtual void on_text_input(std::string_view text);

  /** 内容区逻辑尺寸变化；默认把根控件铺满内容区。 */
  virtual void on_resize(std::uint32_t width, std::uint32_t height);

  /** 内容缩放变化。 */
  virtual void on_scale_changed(float scale);

  /** 输入焦点变化。 */
  virtual void on_focus_changed(bool focused);

  /** 系统或用户请求关闭窗口。 */
  virtual void on_close_requested();

  /** 上一帧已显示，可以绘制下一帧。 */
  virtual void on_frame_presented();

  /** 获取最近一次指针事件在内容区内的位置。 */
  [[nodiscard]] inline Point cursor_position() const noexcept {
    return cursor_position_;
  }

  /** 是否拥有输入焦点。 */
  [[nodiscard]] inline bool is_focused() const noexcept {
    return focused_;
  }

  /** 指针是否位于内容区内。 */
  [[nodiscard]] inline bool is_pointer_inside() const noexcept {
    return router_.is_pointer_inside();
  }

  /** 获取内容区宽度（逻辑像素）。 */
  [[nodiscard]] inline std::uint32_t content_width() const noexcept {
    return width_;
  }

  /** 获取内容区高度（逻辑像素）。 */
  [[nodiscard]] inline std::uint32_t content_height() const noexcept {
    return height_;
  }

  /** 获取内容缩放，即每个逻辑像素占用的帧缓冲像素数。 */
  [[nodiscard]] inline float scale() const noexcept {
    return scale_;
  }

  /** 是否有尚未绘制的重绘请求。 */
  [[nodiscard]] virtual inline bool needs_redraw() const noexcept {
    return redraw_requested_;
  }

  /** 请求重绘；控件内容变化和动画推进时调用，重复请求合并为一次。 */
  inline void request_redraw() noexcept final {
    redraw_requested_ = true;
  }

  /** 获取当前生效的指针形状。 */
  [[nodiscard]] CursorShape cursor() const noexcept {
    return cursor_;
  }

  /**
   * 显式设置指针形状，悬停控件设置的形状不再生效。
   * @param shape 指针形状
   */
  void set_cursor(CursorShape shape);

  /** 取消显式设置的指针形状，恢复由悬停路径决定。 */
  void reset_cursor() noexcept;

protected:
  /**
   * 把指针形状交给原生窗口，接入平台的派生类重写它。
   * @param shape 新的指针形状
   */
  virtual void apply_cursor(CursorShape shape) {
  }

  /** 丢弃整棵控件树的鼠标状态并发出 leave 回调；宿主隐藏时调用。 */
  inline void reset_mouse_state() noexcept {
    router_.reset();
  }

  /**
   * 指针事件处理完毕后的收尾：悬停、按下或捕获状态变了就请求一帧重绘并重新解析指针形状。
   * 控件只在 paint 里读取悬停状态时也依靠这一帧刷新外观；状态不变的指针移动不做任何事。
   */
  void settle_mouse() noexcept;

  /** 重新解析指针形状：显式设置优先，其次悬停路径上由内向外第一个设置了形状的控件。 */
  void update_cursor() noexcept;

  bool redraw_requested_ =
    true; // 是否有尚未绘制的重绘请求，首帧总是绘制；接入平台的派生类在呈现一帧后清除它

private:
  friend void attach_tree(Widget &root, WindowBase *host) noexcept; // 挂载与摘除控件树
  friend void forget_widget(const Widget &widget) noexcept;               // 控件销毁时丢弃鼠标状态
  friend void notify_cursor_changed(MouseWidget &widget) noexcept; // 控件改变指针形状时立即重新解析

  /** 控件子树即将销毁或脱离宿主：丢弃它的鼠标状态。 */
  void forget(const Widget &subtree) noexcept;

  /** 绑定事件入口并采用控件树的当前尺寸。 */
  void attach_content();

  MouseRouter router_;                         // 鼠标路由器；先声明，控件树销毁时它仍然有效
  std::unique_ptr<Widget> owned_content_;      // 宿主拥有的根控件，引用外部控件树时为空
  Widget *root_ = nullptr;                     // 事件入口控件，控件树销毁后置空
  Point cursor_position_;                      // 最近一次指针事件的位置
  std::optional<CursorShape> cursor_override_; // 显式设置的指针形状，空值表示由悬停路径决定
  CursorShape cursor_ = CursorShape::Arrow;    // 当前生效的指针形状
  std::uint32_t width_ = 0;                    // 内容区宽度（逻辑像素）
  std::uint32_t height_ = 0;                   // 内容区高度（逻辑像素）
  float scale_ = 1.f;                          // 内容缩放
  bool focused_ = false;                       // 是否拥有输入焦点
};

WindowBase::WindowBase(std::unique_ptr<Widget> content) :
  owned_content_(std::move(content)), root_(owned_content_.get()) {
  if (root_ == nullptr) {
    throw std::invalid_argument("控件的宿主必须有一棵控件树作为事件入口");
  }
  attach_content();
}

WindowBase::WindowBase(Widget &content) : root_(&content) {
  attach_content();
}

WindowBase::~WindowBase() {
  animation_manager->cancel_owner(this);
  if (root_ != nullptr) attach_tree(*root_, nullptr);
}

inline void WindowBase::handle_event(const WindowEvent &event) {
  if (root_ == nullptr) return;
  using namespace platform;
  std::visit(
    [this]<typename T0>(const T0 &current) {
      using Event = std::decay_t<T0>;
      if constexpr (std::is_same_v<Event, PointerEnter>) {
        on_pointer_enter(current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerMotion>) {
        on_pointer_motion(current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerButton>) {
        on_pointer_button(current.button, current.pressed, current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerAxis>) {
        on_pointer_axis(current.x, current.y, current.delta_x, current.delta_y);
      } else if constexpr (std::is_same_v<Event, PointerLeave>) {
        on_pointer_leave();
      } else if constexpr (std::is_same_v<Event, KeyPress>) {
        on_key_press(current.key, current.modifiers);
      } else if constexpr (std::is_same_v<Event, KeyRelease>) {
        on_key_release(current.key, current.modifiers);
      } else if constexpr (std::is_same_v<Event, TextInput>) {
        on_text_input(current.text);
      } else if constexpr (std::is_same_v<Event, Resize>) {
        on_resize(current.width, current.height);
      } else if constexpr (std::is_same_v<Event, ScaleChanged>) {
        on_scale_changed(current.scale);
      } else if constexpr (std::is_same_v<Event, FocusChanged>) {
        on_focus_changed(current.focused);
      } else if constexpr (std::is_same_v<Event, CloseRequested>) {
        on_close_requested();
      } else if constexpr (std::is_same_v<Event, FramePresented>) {
        on_frame_presented();
      }
    },
    event
  );
}

void WindowBase::on_pointer_enter(const float x, const float y) {
  cursor_position_ = Point::make(x, y);
  router_.hover(x, y);
  settle_mouse();
}

void WindowBase::on_pointer_motion(const float x, const float y) {
  cursor_position_ = Point::make(x, y);
  router_.motion(x, y);
  settle_mouse();
}

void WindowBase::on_pointer_button(
  const MouseButton button,
  const bool pressed,
  const float x,
  const float y
) {
  cursor_position_ = Point::make(x, y);
  if (pressed) {
    router_.press(x, y, button);
  } else {
    router_.release(x, y, button);
  }
  settle_mouse();
}

void WindowBase::on_pointer_axis(
  const float x,
  const float y,
  const float delta_x,
  const float delta_y
) {
  cursor_position_ = Point::make(x, y);
  router_.wheel(x, y, delta_x, delta_y);
  settle_mouse();
}

void WindowBase::on_pointer_leave() {
  router_.leave();
  settle_mouse();
}

void WindowBase::on_key_press(const platform::Key key, const platform::Modifiers modifiers) {
  static_cast<void>(key);
  static_cast<void>(modifiers);
}

void WindowBase::on_key_release(const platform::Key key, const platform::Modifiers modifiers) {
  static_cast<void>(key);
  static_cast<void>(modifiers);
}

void WindowBase::on_text_input(const std::string_view text) {
  static_cast<void>(text);
}

void WindowBase::on_resize(const std::uint32_t width, const std::uint32_t height) {
  width_ = width;
  height_ = height;
  if (root_ != nullptr)
    root_->set_geometry(0.f, 0.f, static_cast<float>(width), static_cast<float>(height));
  request_redraw();
}

void WindowBase::on_scale_changed(const float scale) {
  scale_ = scale;
  request_redraw();
}

void WindowBase::on_focus_changed(const bool focused) {
  focused_ = focused;
}

void WindowBase::on_close_requested() {
}

void WindowBase::on_frame_presented() {
}

void WindowBase::set_cursor(const CursorShape shape) {
  cursor_override_ = shape;
  if (cursor_ == shape) return;
  cursor_ = shape;
  apply_cursor(shape);
}

void WindowBase::reset_cursor() noexcept {
  cursor_override_.reset();
  update_cursor();
}

void WindowBase::settle_mouse() noexcept {
  // 指针形状只取决于悬停路径和显式设置，状态没有变化就不必重新解析
  if (router_.take_state_changed()) {
    redraw_requested_ = true;
    update_cursor();
  }
}

void WindowBase::update_cursor() noexcept {
  CursorShape next = CursorShape::Arrow;
  if (cursor_override_.has_value()) {
    next = *cursor_override_;
  } else {
    // 由内向外找到第一个显式设置的形状
    for (const auto &hit : std::views::reverse(router_.hover_path())) {
      if (hit.handler != nullptr && hit.handler->cursor_.has_value()) {
        next = *hit.handler->cursor_;
        break;
      }
    }
  }
  if (cursor_ == next) return;
  cursor_ = next;
  apply_cursor(next);
}

void WindowBase::forget(const Widget &subtree) noexcept {
  router_.forget(subtree);
  if (root_ == &subtree) root_ = nullptr;
}

void WindowBase::attach_content() {
  router_.set_root(root_);
  attach_tree(*root_, this);
  width_ = static_cast<std::uint32_t>(std::max(0.f, root_->width()));
  height_ = static_cast<std::uint32_t>(std::max(0.f, root_->height()));
}

} // namespace yuri::ui

// 控件树与宿主之间的挂载钩子：声明在 :widget_base，这里宿主和控件都已完整定义。
namespace yuri::ui {

void attach_tree(Widget &root, WindowBase *host) noexcept {
  if (root.host_ == host) return;
  if (root.host_ != nullptr) root.host_->forget(root);
  root.set_host(host);
}

void forget_widget(const Widget &widget) noexcept {
  if (widget.host_ != nullptr) {
    widget.host_->forget(widget);
  }
}

AnimationSink *frame_sink(const Widget &widget) noexcept {
  return widget.host_;
}

bool is_mouse_target(const MouseWidget &widget) noexcept {
  const auto *const host = widget.attached_window();
  return host != nullptr && host->mouse_router().is_mouse_target(widget);
}

void set_mouse_grab(MouseWidget &widget, const bool grabbed) noexcept {
  if (auto *const host = widget.attached_window()) {
    if (grabbed) {
      host->mouse_router().grab(widget);
    } else {
      host->mouse_router().ungrab();
    }
  }
}

void notify_cursor_changed(MouseWidget &widget) noexcept {
  // 不在悬停路径上的控件重新解析后仍是原来的结果，所以不必先判断它是否被悬停
  if (auto *const host = widget.attached_window()) host->update_cursor();
}

} // namespace yuri::ui
