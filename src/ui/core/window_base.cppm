//
// 控件树宿主：接收平台事件，把指针事件路由到控件树，并跟踪重绘请求。
// Window 在此基础上接入原生窗口和渲染；不接平台的宿主（如测试）可以直接驱动控件树。
//
export module yuri.ui.core:window_base;

import :widget_base;
import :mouse_widget;
import :mouse_router;
import :overlay_manager;
import yuri.core;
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
 * 覆盖层属于宿主：由宿主持有，绘制在控件树之上，优先参与命中检测。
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

  /** 取消本宿主的动画，销毁覆盖层，并把控件树从宿主上摘除。 */
  ~WindowBase() override;

  /** 获取作为事件入口的根控件。 */
  [[nodiscard]] inline Widget &content() const noexcept {
    return *root_;
  }

  /**
   * 获取窗口的事件连接作用域，窗口销毁时断开其中全部连接。
   * @return 连接作用域
   */
  [[nodiscard]] inline Scope &events() noexcept {
    return events_;
  }

  /**
   * 添加覆盖层并接管其所有权。覆盖层由宿主持有，不属于控件树：绘制在整棵控件树之上，
   * 优先参与命中检测，坐标与事件入口相同；它没有处理的事件向外传播到事件入口。
   * 覆盖层在内容区每次排列之后重新排列，锚定到某个控件的浮层在 layout_children() 里
   * 按控件树的最新几何定位。
   * @param overlay 挂到宿主上的覆盖层，须为没有父控件的新建控件；已是本宿主的覆盖层时不做任何事
   * @param options 浮层的定位与交互策略
   * @throws std::invalid_argument overlay 为空、已有父控件或就是事件入口
   */
  void add_overlay(Widget *overlay, OverlayOptions options = {});

  /** 显示已挂载的浮层并将其置于同一层级的最上方。 */
  void show_overlay(Widget *overlay);

  /** 隐藏浮层并通知拥有者。 */
  void hide_overlay(Widget *overlay) const;

  /** 布局完成后同步静止指针的悬停和光标，不伪造移动。 */
  void refresh_hover();

  /**
   * 移除覆盖层并销毁。覆盖层立即脱离宿主，本帧后续的布局、绘制和命中检测不再访问它；
   * 对象延迟到任务队列销毁，可以在覆盖层自己的事件回调里调用。
   * @param overlay 要移除的覆盖层，不是本宿主的覆盖层时不做任何事
   */
  void remove_overlay(Widget *overlay) const;

  /** 获取全部覆盖层，按层级及同层内的打开顺序从下到上排列。 */
  [[nodiscard]] inline std::span<Widget *const> overlays() const noexcept {
    return overlays_.ordered();
  }

  /** 排列全部覆盖层。内容区每次排列之后调用，让覆盖层跟上控件树的最新几何。 */
  void arrange_overlays();

  /**
   * 查找锚点在指定层的浮层。
   * @param anchor 锚点
   * @param layer 浮层类型
   */
  [[nodiscard]] Widget *overlay_for(const Widget &anchor, const OverlayLayer layer) const {
    for (auto *overlay : overlays_.order_) {
      const auto &options = overlays_.options_.at(overlay);
      if (options.anchor == &anchor && options.layer == layer && options.remove_with_anchor) {
        return overlay;
      }
    }
    return nullptr;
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

  /** 获取最近一次按键按下的事件序号；开始交互式移动或缩放窗口时回传，没有按键按下时为零。 */
  [[nodiscard]] inline std::uint32_t press_serial() const noexcept {
    return press_serial_;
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

  /** 自绘动画在绘制时请求下一个刷新周期，停止请求时自动休眠。 */
  void request_animation_frame() noexcept {
    animation_requested_ = true;
  }

  /** 当前窗口是否需要按刷新率连续采样。 */
  [[nodiscard]] bool animating() const noexcept {
    return animation_requested_ || animation_manager->has_animations(this);
  }

  /** 悬停回调再次改变几何时，需要在下一帧继续命中。 */
  [[nodiscard]] bool needs_hit_refresh() const noexcept {
    return hit_test_dirty_ && !router_.has_grab();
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

  /**
   * 连接信号，连接归窗口所有，窗口销毁时自动断开。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   * @param slot 槽函数
   */
  template <typename... Args>
  void connect(Signal<Args...> &signal, Signal<Args...>::SlotType slot) {
    events_.store(signal.connect(std::move(slot)));
  }

  /**
   * 连接信号，连接归窗口所有，窗口销毁时自动断开。成员函数版，槽为本窗口的成员函数。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam ptr 本窗口的成员函数
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   */
  template <auto ptr, typename... Args>
  void connect(Signal<Args...> &signal) {
    using ClassType = meta::member_class_t<decltype(ptr)>;
    events_.store(signal.connect(
      function_ref<void(Args...)>::template from<ptr>(static_cast<ClassType *>(this))
    ));
  }

  /**
   * 连接信号，连接归窗口所有，窗口销毁时自动断开。成员函数版，槽为指定对象的成员函数。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam ptr 目标对象的成员函数
   * @tparam T 目标对象类型
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   * @param object 目标对象
   */
  template <auto ptr, typename T, typename... Args>
  void connect(Signal<Args...> &signal, T *object) {
    events_.store(signal.connect(function_ref<void(Args...)>::template from<ptr>(object)));
  }

  /**
   * 转发信号，连接归窗口所有，窗口销毁时自动断开。
   * 原信号发射时把参数原样传给目标信号，用于把子控件的信号汇总到窗口。
   * @tparam Args 信号参数类型列表
   * @param origin 原信号
   * @param target 待转发的信号
   */
  template <typename... Args>
  void forwarded_signal(Signal<Args...> &origin, Signal<Args...> &target) {
    connect<&Signal<Args...>::emit>(origin, &target);
  }

  /**
   * 订阅属性变化，连接归窗口所有，窗口销毁时自动断开。
   * 订阅时立即以当前值回调一次；Property 的后台写入由调度器转到 UI 线程。
   * @tparam Source 提供 bind(slot) 的订阅源，例如 Property<T>
   * @tparam Slot 槽函数类型
   * @param source 订阅源
   * @param slot 槽函数
   */
  template <typename Source, typename Slot>
    requires requires(Source &source, Slot &slot) { source.bind(std::move(slot)); }
  void bind(Source &source, Slot &&slot) {
    events_.append(source.bind(std::forward<Slot>(slot)));
  }

protected:
  /**
   * 把指针形状交给原生窗口，接入平台的派生类重写它。
   * @param shape 新的指针形状
   */
  virtual void apply_cursor(CursorShape shape) {
  }

  /**
   * 同步指针捕获状态，接入平台的派生类重写它。捕获期间平台不应把本次指针手势
   * 转成滚动或其它非移动事件。
   * @param captured 是否由界面控件独占指针
   */
  virtual void apply_pointer_capture(bool captured) noexcept {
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

  bool animation_requested_ = false; // 自绘动画请求的下一帧
  bool redraw_requested_ =
    true; // 是否有尚未绘制的重绘请求，首帧总是绘制；接入平台的派生类在呈现一帧后清除它

private:
  friend void attach_tree(Widget &root, WindowBase *host) noexcept; // 挂载与摘除控件树
  friend void forget_widget(const Widget &widget) noexcept;         // 控件销毁时丢弃鼠标状态
  friend void notify_cursor_changed(MouseWidget &widget) noexcept; // 控件改变指针形状时立即重新解析

  /** 控件子树即将销毁或脱离宿主：丢弃它的鼠标状态，并放弃对它的覆盖层持有。 */
  void forget(const Widget &subtree) noexcept;

  /** 绑定事件入口并采用控件树的当前尺寸。 */
  void attach_content();

  friend void invalidate_hit_test(WindowBase *host) noexcept;
  bool hit_test_dirty_ = true;                 // 布局完成后重新命中静止指针
  MouseRouter router_;                         // 鼠标路由器；先声明，控件树销毁时它仍然有效
  std::unique_ptr<Widget> owned_content_;      // 宿主拥有的根控件，引用外部控件树时为空
  Widget *root_ = nullptr;                     // 事件入口控件，控件树销毁后置空
  OverlayManager overlays_;                    // 覆盖层，由宿主持有，由下到上
  Point cursor_position_;                      // 最近一次指针事件的位置
  std::uint32_t press_serial_ = 0;             // 最近一次按键按下的事件序号
  std::optional<CursorShape> cursor_override_; // 显式设置的指针形状，空值表示由悬停路径决定
  CursorShape cursor_ = CursorShape::Arrow;    // 当前生效的指针形状
  std::uint32_t width_ = 0;                    // 内容区宽度（逻辑像素）
  std::uint32_t height_ = 0;                   // 内容区高度（逻辑像素）
  float scale_ = 1.f;                          // 内容缩放
  bool escape_consumed_ = false;               // 关闭弹层的 Esc 不再触发窗口的松键快捷键
  bool focused_ = false;                       // 是否拥有输入焦点
  bool pointer_captured_ = false;              // 是否已向平台同步指针捕获
  Scope events_;                               // 事件连接作用域，最后析构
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
  if (root_ != nullptr) {
    attach_tree(*root_, nullptr);
  }
  // 覆盖层由宿主持有：逐个摘除后销毁，析构期间它们不再回调本宿主
  while (!overlays_.order_.empty()) {
    auto *const overlay = overlays_.order_.back();
    attach_tree(*overlay, nullptr);
    delete overlay;
  }
}

inline void WindowBase::handle_event(const WindowEvent &event) {
  if (root_ == nullptr) {
    return;
  }
  using namespace platform;
  std::visit(
    [this]<typename T0>(const T0 &current) {
      using Event = std::decay_t<T0>;
      if constexpr (std::is_same_v<Event, PointerEnter>) {
        on_pointer_enter(current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerMotion>) {
        on_pointer_motion(current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerButton>) {
        // 记下按键按下的事件序号：开始交互式移动或缩放窗口时要把它回传给平台
        if (current.pressed) {
          press_serial_ = current.serial;
        }
        on_pointer_button(current.button, current.pressed, current.x, current.y);
      } else if constexpr (std::is_same_v<Event, PointerAxis>) {
        on_pointer_axis(current.x, current.y, current.delta_x, current.delta_y);
      } else if constexpr (std::is_same_v<Event, PointerLeave>) {
        on_pointer_leave();
      } else if constexpr (std::is_same_v<Event, PointerCancel>) {
        reset_mouse_state();
        settle_mouse();
      } else if constexpr (std::is_same_v<Event, KeyPress>) {
        if (current.key == Key::Escape && current.repeat && escape_consumed_) {
          return;
        }
        on_key_press(current.key, current.modifiers);
      } else if constexpr (std::is_same_v<Event, KeyRelease>) {
        if (current.key == Key::Escape && std::exchange(escape_consumed_, false)) {
          return;
        }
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
    if (
      !router_.has_grab() && overlays_.outside_press(x, y, *root_, button == MouseButton::Right)
    ) {
      router_.hover(x, y);
    } else {
      router_.press(x, y, button);
    }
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
  if (!overlays_.menu_wheel(x, y)) {
    router_.wheel(x, y, delta_x, delta_y);
  }
  settle_mouse();
}

void WindowBase::on_pointer_leave() {
  router_.leave();
  settle_mouse();
}

void WindowBase::on_key_press(const platform::Key key, const platform::Modifiers modifiers) {
  if (key == platform::Key::Escape) {
    router_.cancel_capture();
    settle_mouse();
    escape_consumed_ = overlays_.dismiss_transient(false);
  }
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
  if (root_ != nullptr) {
    root_->set_geometry(0.f, 0.f, static_cast<float>(width), static_cast<float>(height));
  }
  request_redraw();
}

void WindowBase::on_scale_changed(const float scale) {
  scale_ = scale;
  request_redraw();
}

void WindowBase::on_focus_changed(const bool focused) {
  focused_ = focused;
  if (!focused) {
    escape_consumed_ = false;
    reset_mouse_state();
    settle_mouse();
    overlays_.dismiss_transient(true);
  }
}

void WindowBase::on_close_requested() {
}

void WindowBase::on_frame_presented() {
}

void WindowBase::set_cursor(const CursorShape shape) {
  cursor_override_ = shape;
  if (cursor_ == shape) {
    return;
  }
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
  const bool captured = router_.has_grab();
  if (captured != pointer_captured_) {
    pointer_captured_ = captured;
    apply_pointer_capture(captured);
  }
}

void WindowBase::update_cursor() noexcept {
  auto next = CursorShape::Arrow;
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
  if (cursor_ == next) {
    return;
  }
  cursor_ = next;
  apply_cursor(next);
}

void WindowBase::forget(const Widget &subtree) noexcept {
  router_.forget(subtree);
  if (root_ == &subtree) {
    root_ = nullptr;
  }
  for (auto *overlay : overlays_.forget(subtree)) {
    remove_overlay(overlay);
  }
  invalidate_hit_test(this);
}

void WindowBase::add_overlay(Widget *const overlay, OverlayOptions options) {
  if (
    !overlay || overlay->root_widget() != overlay || overlay == root_
    || (options.anchor && (options.anchor == overlay || options.anchor->attached_window() != this))
  ) {
    throw std::invalid_argument("覆盖层不能有父控件，锚点须位于本窗口");
  }
  if (overlays_.options_.contains(overlay)) {
    return;
  }
  if (overlay->attached_window()) {
    throw std::invalid_argument("覆盖层已属于其他窗口");
  }
  if (options.layer == OverlayLayer::Modal) {
    options.modal = true;
  }
  if (options.modal) {
    options.layer = OverlayLayer::Modal;
  }
  overlays_.options_.emplace(overlay, std::move(options));
  overlays_.raise(overlay);
  attach_tree(*overlay, this);
  invalidate_overlay(*overlay);
  if (overlay->visible() && overlays_.options_.at(overlay).modal) {
    router_.cancel_capture();
  }
  invalidate_hit_test(this);
}

void WindowBase::show_overlay(Widget *const overlay) {
  if (!overlays_.options_.contains(overlay)) {
    return;
  }
  const auto layer = overlays_.options_.at(overlay).layer;
  if (layer == OverlayLayer::Menu) {
    const auto snapshot = overlays_.order_;
    for (auto *other : snapshot) {
      if (
        other != overlay && overlays_.options_.contains(other)
        && overlays_.options_.at(other).layer == layer
      ) {
        overlays_.dismiss(other);
      }
    }
    if (!overlays_.options_.contains(overlay)) {
      return;
    }
  }
  overlays_.raise(overlay);
  overlay->set_visible(true);
  if (overlays_.options_.at(overlay).modal) {
    router_.cancel_capture();
  }
  if (!overlays_.options_.contains(overlay)) {
    return;
  }
  overlays_.position(*overlay, *root_);
  invalidate_hit_test(this);
}

void WindowBase::hide_overlay(Widget *const overlay) const {
  if (overlays_.options_.contains(overlay)) {
    overlays_.dismiss(overlay);
  }
}

void WindowBase::remove_overlay(Widget *const overlay) const {
  if (!overlays_.options_.contains(overlay)) {
    return;
  }
  // 立即摘除，回调结束后再销毁。
  attach_tree(*overlay, nullptr);
  dispatcher.post([overlay] {
    delete overlay;
  });
}

void WindowBase::arrange_overlays() {
  // 锚点可能在滚动时仅改变坐标，按几何失效标记跟随，纯绘制帧跳过布局。
  if (hit_test_dirty_ && std::ranges::any_of(overlays_.order_, &Widget::visible)) {
    const auto snapshot = overlays_.order_;
    for (auto *overlay : snapshot) {
      if (!overlays_.options_.contains(overlay) || !overlay->visible()) {
        continue;
      }
      overlays_.position(*overlay, *root_);
      if (!overlays_.options_.contains(overlay) || !overlay->visible()) {
        continue;
      }
      invalidate_overlay(*overlay);
      overlay->update_layout();
    }
  }
  refresh_hover();
}

void WindowBase::refresh_hover() {
  if (!hit_test_dirty_ || router_.has_grab()) {
    return;
  }
  hit_test_dirty_ = false;
  if (router_.is_pointer_inside()) {
    router_.hover(cursor_position_.x, cursor_position_.y);
  }
  settle_mouse();
}

void invalidate_hit_test(WindowBase *const host) noexcept {
  if (host) {
    host->hit_test_dirty_ = true;
    host->request_redraw();
  }
}

void WindowBase::attach_content() {
  router_.set_root(root_);
  router_.set_overlays(overlays_);
  attach_tree(*root_, this);
  width_ = static_cast<std::uint32_t>(std::max(0.f, root_->width()));
  height_ = static_cast<std::uint32_t>(std::max(0.f, root_->height()));
}

} // namespace yuri::ui

// 控件树与宿主之间的挂载钩子：声明在 :widget_base，这里宿主和控件都已完整定义。
namespace yuri::ui {

void attach_tree(Widget &root, WindowBase *host) noexcept {
  if (root.host_ == host) {
    return;
  }
  if (root.host_ != nullptr) {
    root.host_->forget(root);
  }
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

void invalidate_overlay(Widget &overlay) noexcept {
  overlay.layout_dirty_ |= LayoutDirty::Self;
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
      if (widget.has_mouse_grab()) {
        host->mouse_router().ungrab();
        invalidate_hit_test(host);
      }
    }
  }
}

void notify_cursor_changed(MouseWidget &widget) noexcept {
  // 不在悬停路径上的控件重新解析后仍是原来的结果，所以不必先判断它是否被悬停
  if (auto *const host = widget.attached_window()) {
    host->update_cursor();
  }
}

} // namespace yuri::ui
