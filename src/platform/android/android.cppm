//
// Android 平台后端（NativeActivity + android_native_app_glue）。
// 本模块是第三方屏障：Android NDK 与 NativeActivity 胶水头文件只出现在全局模块片段里，
// 对外只导出 connect() 与登记 android_app 的入口。事件循环线程即胶水创建的 native 线程，
// 窗口与输入事件都由它轮询 ALooper 处理；Activity 进入后台时释放 Vulkan 交换链，恢复后重建。
//
module;
#include <android/choreographer.h>
#include <android/input.h>
#include <android/keycodes.h>
#include <android/looper.h>
#include <android/native_activity.h>
#include <android/native_window.h>
#include <android/window.h>
#include <android_native_app_glue.h>
#include <cmath>
#include <cstdint>
export module yuri.platform.android;

import std;
import yuri.core;
import yuri.platform;

export namespace yuri::platform::android {

/**
 * 登记 NativeActivity 的 android_app 指针。
 * Application::init() 通过 connect() 创建平台连接，因此必须在 init() 之前调用。
 * @param application android_app 指针，空指针表示清除登记
 */
void set_application(void *application) noexcept;

/** 在手势转为鼠标或滚轮之前允许宿主接管触摸，偏移量为内容区域的物理像素原点。 */
inline std::function<bool(const AInputEvent *, int, int)> touch_filter;

/** 原生事件线程上的显示刷新信号，时间戳为单调时钟纳秒。 */
inline Signal<std::int64_t> vsync;

/**
 * 与窗口提交共享下一次显示刷新，无需为等待刷新而提交空帧。
 * @return 当前线程是否有可用的 Choreographer
 */
[[nodiscard]] bool request_vsync();

/**
 * 连接 Android 平台。
 * @param hide_status_bar 是否隐藏系统状态栏
 * @return 平台连接
 * @throws std::runtime_error 尚未登记 android_app
 */
[[nodiscard]] std::unique_ptr<Display> connect(bool hide_status_bar);

} // namespace yuri::platform::android

namespace yuri::platform::android {

constexpr float kScrollSlop = 24.f; // 单指滑动判定为滚动的起始距离（物理像素）
constexpr float kTouchStep = 36.f;  // 单指、双指每档滚动对应的滑动距离（物理像素）

android_app *registered_app = nullptr; // 由应用入口登记的 android_app

class AndroidDisplay;
class AndroidWindow;

/**
 * 把 Android 按键码转换为框架按键。
 * @param keycode Android 按键码
 * @return 框架按键，未映射时返回 Key::None
 */
Key translate_key(const std::int32_t keycode) noexcept {
  if (keycode >= AKEYCODE_A && keycode <= AKEYCODE_Z) {
    return static_cast<Key>(static_cast<std::uint32_t>(Key::A) + (keycode - AKEYCODE_A));
  }
  if (keycode >= AKEYCODE_0 && keycode <= AKEYCODE_9) {
    return static_cast<Key>(static_cast<std::uint32_t>(Key::Num0) + (keycode - AKEYCODE_0));
  }
  if (keycode >= AKEYCODE_F1 && keycode <= AKEYCODE_F12) {
    return static_cast<Key>(static_cast<std::uint32_t>(Key::F1) + (keycode - AKEYCODE_F1));
  }
  switch (keycode) {
    case AKEYCODE_SPACE: return Key::Space;
    case AKEYCODE_APOSTROPHE: return Key::Apostrophe;
    case AKEYCODE_COMMA: return Key::Comma;
    case AKEYCODE_MINUS: return Key::Minus;
    case AKEYCODE_PERIOD: return Key::Period;
    case AKEYCODE_SLASH: return Key::Slash;
    case AKEYCODE_SEMICOLON: return Key::Semicolon;
    case AKEYCODE_EQUALS: return Key::Equal;
    case AKEYCODE_LEFT_BRACKET: return Key::BracketLeft;
    case AKEYCODE_BACKSLASH: return Key::Backslash;
    case AKEYCODE_RIGHT_BRACKET: return Key::BracketRight;
    case AKEYCODE_GRAVE: return Key::Grave;
    case AKEYCODE_ESCAPE: return Key::Escape;
    case AKEYCODE_ENTER: return Key::Enter;
    case AKEYCODE_TAB: return Key::Tab;
    case AKEYCODE_DEL: return Key::Backspace;
    case AKEYCODE_FORWARD_DEL: return Key::Delete;
    case AKEYCODE_INSERT: return Key::Insert;
    case AKEYCODE_MOVE_HOME: return Key::Home;
    case AKEYCODE_MOVE_END: return Key::End;
    case AKEYCODE_PAGE_UP: return Key::PageUp;
    case AKEYCODE_PAGE_DOWN: return Key::PageDown;
    case AKEYCODE_DPAD_LEFT: return Key::Left;
    case AKEYCODE_DPAD_UP: return Key::Up;
    case AKEYCODE_DPAD_RIGHT: return Key::Right;
    case AKEYCODE_DPAD_DOWN: return Key::Down;
    case AKEYCODE_SHIFT_LEFT: return Key::ShiftLeft;
    case AKEYCODE_SHIFT_RIGHT: return Key::ShiftRight;
    case AKEYCODE_CTRL_LEFT: return Key::ControlLeft;
    case AKEYCODE_CTRL_RIGHT: return Key::ControlRight;
    case AKEYCODE_ALT_LEFT: return Key::AltLeft;
    case AKEYCODE_ALT_RIGHT: return Key::AltRight;
    case AKEYCODE_META_LEFT: return Key::SuperLeft;
    case AKEYCODE_META_RIGHT: return Key::SuperRight;
    case AKEYCODE_MENU: return Key::Menu;
    case AKEYCODE_CAPS_LOCK: return Key::CapsLock;
    case AKEYCODE_NUM_LOCK: return Key::NumLock;
    case AKEYCODE_NUMPAD_0: return Key::Keypad0;
    case AKEYCODE_NUMPAD_1: return Key::Keypad1;
    case AKEYCODE_NUMPAD_2: return Key::Keypad2;
    case AKEYCODE_NUMPAD_3: return Key::Keypad3;
    case AKEYCODE_NUMPAD_4: return Key::Keypad4;
    case AKEYCODE_NUMPAD_5: return Key::Keypad5;
    case AKEYCODE_NUMPAD_6: return Key::Keypad6;
    case AKEYCODE_NUMPAD_7: return Key::Keypad7;
    case AKEYCODE_NUMPAD_8: return Key::Keypad8;
    case AKEYCODE_NUMPAD_9: return Key::Keypad9;
    case AKEYCODE_NUMPAD_MULTIPLY: return Key::KeypadMultiply;
    case AKEYCODE_NUMPAD_ADD: return Key::KeypadAdd;
    case AKEYCODE_NUMPAD_SUBTRACT: return Key::KeypadSubtract;
    case AKEYCODE_NUMPAD_DOT: return Key::KeypadDecimal;
    case AKEYCODE_NUMPAD_DIVIDE: return Key::KeypadDivide;
    case AKEYCODE_NUMPAD_ENTER: return Key::KeypadEnter;
    default: return Key::None;
  }
}

/**
 * 把 Android 元状态转换为框架修饰键。
 * @param meta_state Android 元状态
 * @return 框架修饰键
 */
Modifiers translate_modifiers(const std::int32_t meta_state) noexcept {
  auto modifiers = Modifiers::None;
  if ((meta_state & AMETA_SHIFT_ON) != 0) {
    modifiers |= Modifiers::Shift;
  }
  if ((meta_state & (AMETA_CTRL_ON | AMETA_CTRL_LEFT_ON | AMETA_CTRL_RIGHT_ON)) != 0) {
    modifiers |= Modifiers::Control;
  }
  if ((meta_state & (AMETA_ALT_ON | AMETA_ALT_LEFT_ON | AMETA_ALT_RIGHT_ON)) != 0) {
    modifiers |= Modifiers::Alt;
  }
  if ((meta_state & (AMETA_META_ON | AMETA_META_LEFT_ON | AMETA_META_RIGHT_ON)) != 0) {
    modifiers |= Modifiers::Super;
  }
  if ((meta_state & AMETA_CAPS_LOCK_ON) != 0) {
    modifiers |= Modifiers::CapsLock;
  }
  if ((meta_state & AMETA_NUM_LOCK_ON) != 0) {
    modifiers |= Modifiers::NumLock;
  }
  return modifiers;
}

/**
 * 把 Android 鼠标按键位转换为框架鼠标按键。
 * @param button Android 鼠标按键位
 * @return 框架鼠标按键
 */
MouseButton mouse_button_from_android(const std::int32_t button) noexcept {
  switch (button) {
    case AMOTION_EVENT_BUTTON_SECONDARY: return MouseButton::Right;
    case AMOTION_EVENT_BUTTON_TERTIARY: return MouseButton::Middle;
    case AMOTION_EVENT_BUTTON_BACK: return MouseButton::Extra1;
    case AMOTION_EVENT_BUTTON_FORWARD: return MouseButton::Extra2;
    default: return MouseButton::Left;
  }
}

/**
 * Android 原生窗口。窗口表面由 Activity 创建和销毁，这里只保存当前可用的 ANativeWindow
 * 并把它转换为框架事件。
 */
class AndroidWindow final : public NativeWindow {
public:
  /**
   * 创建 Android 原生窗口包装。
   * @param display 所属平台连接
   * @param handler 事件接收者
   * @param desc 窗口描述
   */
  AndroidWindow(AndroidDisplay &display, WindowHandler &handler, const WindowDesc &desc);

  /** 从平台连接注销窗口，不回调事件接收者。 */
  ~AndroidWindow() override;

  void show() override;
  void hide() override;
  void close() override;
  void set_cursor(CursorShape shape) override;

  void set_pointer_capture(bool captured) noexcept override {
    pointer_captured_ = captured;
  }

  void request_frame() override;
  [[nodiscard]] bool is_visible() const noexcept override;
  [[nodiscard]] bool is_focused() const noexcept override;
  [[nodiscard]] bool is_ready() const noexcept override;
  [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> content_size() const noexcept override;
  [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> pixel_size() const noexcept override;
  [[nodiscard]] float scale() const noexcept override;
  [[nodiscard]] NativeWindowHandle native_handle() const noexcept override;
  [[nodiscard]] std::tuple<int, int, int, int> native_bounds() const override;

  [[nodiscard]] std::optional<ContentRect> content_rect() const noexcept override {
    return content_rect_;
  }

  /** 绑定 Activity 的新窗口表面并通知宿主尺寸和缩放。 */
  void attach_window(ANativeWindow *window);

  /** 解绑 Activity 的窗口表面并释放依赖表面的渲染资源。 */
  void detach_window();

  /** 窗口尺寸变化后重新计算逻辑尺寸与缩放并通知宿主。 */
  void handle_resize();

  /** 窗口重绘请求：按当前尺寸触发一次重绘。 */
  void handle_redraw();

  /**
   * 更新输入焦点并通知宿主。
   * @param focused 是否拥有输入焦点
   */
  void set_focused(bool focused);

  /**
   * 向宿主投递一个平台事件。
   * @param event 平台事件
   */
  void dispatch(const WindowEvent &event) {
    handler_.handle_event(event);
  }

  /**
   * 处理运动事件（触摸、鼠标）。
   * @param event AInputEvent
   * @return 是否已处理
   */
  bool handle_motion_event(const AInputEvent *event);

  /**
   * 处理按键事件。
   * @param event AInputEvent
   * @return 是否已处理
   */
  bool handle_key_event(const AInputEvent *event);

private:
  /** 从当前 ANativeWindow 读取帧缓冲尺寸和内容区并更新缩放。 */
  void update_size();

  /**
   * 把屏幕像素坐标换算为内容区坐标。
   * @param x 像素横坐标
   * @param y 像素纵坐标
   * @return 内容区坐标
   */
  [[nodiscard]] std::pair<float, float> to_content_point(float x, float y) const noexcept;

  /**
   * 处理触摸事件。
   * @param event AInputEvent
   * @return 是否已处理
   */
  bool handle_touch_event(const AInputEvent *event);

  /**
   * 处理鼠标事件。
   * @param event AInputEvent
   * @return 是否已处理
   */
  bool handle_mouse_event(const AInputEvent *event);

  /**
   * 在指定位置的指针上投递滚轮事件。
   * @param x 逻辑横坐标
   * @param y 逻辑纵坐标
   * @param delta_y 垂直滚动档数
   */
  void emit_wheel(float x, float y, float delta_y);

  /** 清除触摸状态并向宿主取消未完成的指针捕获。 */
  void cancel_touch();

  /**
   * 计算当前触摸事件中某个指针索引的位置。
   * @param event AInputEvent
   * @param index 指针索引
   * @return 逻辑坐标和指针是否有效
   */
  [[nodiscard]] std::pair<bool, std::pair<float, float>>
  pointer_position(const AInputEvent *event, std::size_t index) const noexcept;

  /**
   * 计算多指触摸的平均垂直位置。
   * @param event AInputEvent
   * @param count 参与平均的指针数量
   * @return 平均纵坐标（像素）
   */
  [[nodiscard]] static float average_y(const AInputEvent *event, std::size_t count) noexcept;

  AndroidDisplay &display_;                       // 所属平台连接
  WindowHandler &handler_;                        // 事件接收者
  ANativeWindow *window_ = nullptr;               // 当前窗口表面，由 Activity 持有
  ContentRect content_rect_;                      // 避开系统栏的实际绘制区域
  bool visible_ = false;                          // 是否请求显示
  bool focused_ = false;                          // 是否拥有输入焦点
  std::uint32_t width_ = 0;                       // 内容宽度（像素，与物理像素 1:1）
  std::uint32_t height_ = 0;                      // 内容高度（像素，与物理像素 1:1）
  std::uint32_t pixel_width_ = 0;                 // 帧缓冲宽度（像素）
  std::uint32_t pixel_height_ = 0;                // 帧缓冲高度（像素）
  CursorShape cursor_ = CursorShape::Arrow;       // 最近一次请求的指针形状
  int touch_pointer_id_ = -1;                     // 正在跟踪的触摸指针 ID
  bool touch_active_ = false;                     // 是否有触摸指针按下
  bool touch_scrolling_ = false;                  // 单指滑动是否已进入滚动模式
  bool multi_touch_ = false;                      // 是否处于双指滚动
  bool pointer_captured_ = false;                 // 界面控件是否独占本次指针手势
  bool pointer_entered_ = false;                  // 指针是否已进入内容区
  float touch_start_x_ = 0.f;                     // 触摸按下起点横坐标（逻辑像素）
  float touch_start_y_ = 0.f;                     // 触摸按下起点纵坐标（逻辑像素）
  float touch_last_x_ = 0.f;                      // 最近一次触摸横坐标（逻辑像素）
  float touch_last_y_ = 0.f;                      // 最近一次触摸纵坐标（逻辑像素）
  float scroll_accumulator_ = 0.f;                // 尚未投递的滚动距离（逻辑像素）
  float multi_last_y_ = 0.f;                      // 双指平均纵坐标（像素）
  MouseButton mouse_pressed_ = MouseButton::Left; // 最近按下的鼠标按键
  std::uint32_t serial_ = 0;                      // 按键事件序号
};

/**
 * Android 平台连接：驱动 android_native_app_glue 的事件循环并管理主窗口。
 */
class AndroidDisplay final : public Display {
public:
  /**
   * 接管 android_app 的生命周期回调。
   * @param app Android 应用对象
   */
  explicit AndroidDisplay(android_app *app);

  /** 恢复胶水回调并注销尚未释放的窗口。 */
  ~AndroidDisplay() override;

  bool poll() override;
  bool wait(std::optional<std::chrono::milliseconds> timeout) override;
  void wake() noexcept override;
  [[nodiscard]] bool is_alive() const noexcept override;

  [[nodiscard]] bool supports_multiple_windows() const noexcept override {
    return false;
  }

  [[nodiscard]] std::unique_ptr<NativeWindow>
  create_window(const WindowDesc &desc, WindowHandler &handler) override;

  /**
   * 每次显示刷新最多放行一帧，等待期间仍可处理触摸和生命周期事件。
   * @param window 请求帧的窗口
   */
  void request_frame(AndroidWindow &window);

  /** 合并同一轮窗口提交和内容采样的刷新请求。 */
  bool post_vsync();

  /**
   * 窗口销毁时清除登记的主窗口指针。
   * @param window 正在销毁的窗口
   */
  void remove_window(AndroidWindow &window) noexcept;

  /**
   * 处理胶水投递的 Activity 命令。
   * @param cmd APP_CMD_* 命令
   */
  void handle_command(std::int32_t cmd);

  /**
   * 处理输入队列投递的原生输入事件。
   * @param event AInputEvent
   * @return 是否已处理
   */
  std::int32_t handle_input(AInputEvent *event);

  /** 获取当前 android_app 指针。 */
  [[nodiscard]] android_app *application() const noexcept {
    return app_;
  }

private:
  /**
   * 胶水命令回调，转交给所属平台连接。
   * @param app Android 应用对象
   * @param cmd APP_CMD_* 命令
   */
  static void on_app_command(android_app *app, std::int32_t cmd);

  /**
   * 胶水输入回调，转交给所属平台连接。
   * @param app Android 应用对象
   * @param event AInputEvent
   * @return 是否已处理
   */
  static std::int32_t on_input_event(android_app *app, AInputEvent *event);

  /**
   * 以指定超时轮询 ALooper 并处理事件。
   * @param timeout_ms 超时毫秒数，-1 表示一直等待
   * @return 是否处理了事件
   */
  bool pump(int timeout_ms);

  /** 向仍在等待本次刷新信号的窗口投递 FramePresented。 */
  bool deliver_frame();

  android_app *app_ = nullptr;              // Android 应用对象
  AndroidWindow *primary_ = nullptr;        // Activity 主窗口
  AChoreographer *choreographer_ = nullptr; // 绑定到当前原生线程的 Looper
  AndroidWindow *pending_frame_ = nullptr;  // 等待刷新信号的唯一窗口
  bool vsync_posted_ = false;               // 已在原生 Looper 登记刷新回调
  bool destroy_requested_ = false;          // 是否已收到销毁命令
};

AndroidWindow::AndroidWindow(
  AndroidDisplay &display,
  WindowHandler &handler,
  const WindowDesc &desc
) : display_(display), handler_(handler), width_(desc.width), height_(desc.height) {
}

AndroidWindow::~AndroidWindow() {
  display_.remove_window(*this);
}

void AndroidWindow::show() {
  visible_ = true;
}

void AndroidWindow::hide() {
  visible_ = false;
  cancel_touch();
}

void AndroidWindow::close() {
  dispatch(CloseRequested {});
}

void AndroidWindow::set_cursor(const CursorShape shape) {
  cursor_ = shape;
}

void AndroidWindow::request_frame() {
  display_.request_frame(*this);
}

bool AndroidWindow::is_visible() const noexcept {
  return visible_;
}

bool AndroidWindow::is_focused() const noexcept {
  return focused_;
}

bool AndroidWindow::is_ready() const noexcept {
  return window_ != nullptr && pixel_width_ > 0 && pixel_height_ > 0;
}

std::pair<std::uint32_t, std::uint32_t> AndroidWindow::content_size() const noexcept {
  return { width_, height_ };
}

std::pair<std::uint32_t, std::uint32_t> AndroidWindow::pixel_size() const noexcept {
  return { pixel_width_, pixel_height_ };
}

float AndroidWindow::scale() const noexcept {
  // 车机内容区按物理像素 1:1 布局和绘制。
  return 1.f;
}

NativeWindowHandle AndroidWindow::native_handle() const noexcept {
  NativeWindowHandle handle;
  if (window_ != nullptr) {
    handle.kind = NativeWindowHandle::Kind::Android;
    handle.window = window_;
  }
  return handle;
}

std::tuple<int, int, int, int> AndroidWindow::native_bounds() const {
  return { 0, 0, static_cast<int>(pixel_width_), static_cast<int>(pixel_height_) };
}

void AndroidWindow::attach_window(ANativeWindow *const window) {
  window_ = window;
  update_size();
  if (pixel_width_ == 0 || pixel_height_ == 0) {
    return;
  }
  dispatch(Resize { width_, height_ });
}

void AndroidWindow::detach_window() {
  if (window_ == nullptr) {
    return;
  }
  window_ = nullptr;
  pixel_width_ = 0;
  pixel_height_ = 0;
  cancel_touch();
  multi_touch_ = false;
  // 先让宿主释放依赖表面的交换链，再丢弃原生窗口指针
  dispatch(Resize { 0, 0 });
}

void AndroidWindow::handle_resize() {
  if (window_ == nullptr) {
    return;
  }
  const ContentRect previous_rect = content_rect_;
  const std::uint32_t previous_pixel_width = pixel_width_;
  const std::uint32_t previous_pixel_height = pixel_height_;
  update_size();
  if (pixel_width_ == 0 || pixel_height_ == 0) {
    return;
  }
  if (
    pixel_width_ == previous_pixel_width && pixel_height_ == previous_pixel_height
    && content_rect_.x == previous_rect.x && content_rect_.y == previous_rect.y
    && content_rect_.width == previous_rect.width && content_rect_.height == previous_rect.height
  ) {
    return;
  }
  dispatch(Resize { width_, height_ });
}

void AndroidWindow::handle_redraw() {
  if (!is_ready()) {
    return;
  }
  dispatch(Resize { width_, height_ });
}

void AndroidWindow::set_focused(const bool focused) {
  if (focused_ == focused) {
    return;
  }
  focused_ = focused;
  if (!focused) {
    cancel_touch();
  }
  dispatch(FocusChanged { focused });
}

void AndroidWindow::update_size() {
  const int width = ANativeWindow_getWidth(window_);
  const int height = ANativeWindow_getHeight(window_);
  if (width <= 0 || height <= 0) {
    pixel_width_ = 0;
    pixel_height_ = 0;
    return;
  }
  pixel_width_ = width;
  pixel_height_ = height;

  // NativeActivity 在主线程更新内容区。首次回调前或旋转后旧区域越界时暂用整个表面。
  // 底部导航栏上滑瞬态显示时内容区底部会被 inset 缩掉，这里只采用顶部 inset，底部由系统栏覆盖绘制。
  auto *const app = display_.application();
  pthread_mutex_lock(&app->mutex);
  const ARect rect = app->contentRect;
  pthread_mutex_unlock(&app->mutex);
  if (
    rect.left >= 0 && rect.top >= 0 && rect.right <= width && rect.bottom <= height
    && rect.right > rect.left && rect.bottom > rect.top
  ) {
    content_rect_ = { rect.left, rect.top, rect.right - rect.left, height - rect.top };
  } else {
    content_rect_ = { 0, 0, width, height };
  }
  width_ = static_cast<std::uint32_t>(content_rect_.width);
  height_ = static_cast<std::uint32_t>(content_rect_.height);
}

std::pair<float, float>
AndroidWindow::to_content_point(const float x, const float y) const noexcept {
  if (width_ == 0 || height_ == 0) {
    return { 0.f, 0.f };
  }
  return { std::clamp(x - content_rect_.x, 0.f, static_cast<float>(width_)),
           std::clamp(y - content_rect_.y, 0.f, static_cast<float>(height_)) };
}

void AndroidWindow::cancel_touch() {
  if (!touch_active_ && !multi_touch_) {
    return;
  }
  pointer_captured_ = false;
  touch_active_ = false;
  touch_scrolling_ = false;
  multi_touch_ = false;
  touch_pointer_id_ = -1;
  scroll_accumulator_ = 0.f;
  if (pointer_entered_) {
    pointer_entered_ = false;
    dispatch(PointerCancel {});
    dispatch(PointerLeave {});
  }
}

void AndroidWindow::emit_wheel(const float x, const float y, const float delta_y) {
  scroll_accumulator_ += delta_y;
  while (scroll_accumulator_ >= kTouchStep) {
    dispatch(PointerAxis { x, y, 0.f, 1.f });
    scroll_accumulator_ -= kTouchStep;
  }
  while (scroll_accumulator_ <= -kTouchStep) {
    dispatch(PointerAxis { x, y, 0.f, -1.f });
    scroll_accumulator_ += kTouchStep;
  }
}

std::pair<bool, std::pair<float, float>> AndroidWindow::pointer_position(
  const AInputEvent *const event,
  const std::size_t index
) const noexcept {
  if (index >= static_cast<std::size_t>(AMotionEvent_getPointerCount(event))) {
    return { false, { 0.f, 0.f } };
  }
  return { true,
           to_content_point(AMotionEvent_getX(event, index), AMotionEvent_getY(event, index)) };
}

float AndroidWindow::average_y(const AInputEvent *const event, const std::size_t count) noexcept {
  if (count == 0) {
    return 0.f;
  }
  float sum = 0.f;
  for (std::size_t i = 0; i < count; ++i) {
    sum += AMotionEvent_getY(event, i);
  }
  return sum / static_cast<float>(count);
}

bool AndroidWindow::handle_motion_event(const AInputEvent *const event) {
  const std::int32_t source = AInputEvent_getSource(event);
  if ((source & AINPUT_SOURCE_MOUSE) == AINPUT_SOURCE_MOUSE) {
    return handle_mouse_event(event);
  }
  return handle_touch_event(event);
}

bool AndroidWindow::handle_touch_event(const AInputEvent *const event) {
  if (touch_filter && touch_filter(event, content_rect_.x, content_rect_.y)) {
    return true;
  }
  const std::int32_t action = AMotionEvent_getAction(event);
  const std::int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
  const std::size_t pointer_index = static_cast<std::size_t>(
    (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK) >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT
  );
  const std::size_t pointer_count = static_cast<std::size_t>(AMotionEvent_getPointerCount(event));

  switch (masked) {
    case AMOTION_EVENT_ACTION_DOWN: {
      const auto [ok, position] = pointer_position(event, 0);
      if (!ok) {
        return false;
      }
      pointer_captured_ = false;
      touch_pointer_id_ = AMotionEvent_getPointerId(event, 0);
      touch_active_ = true;
      touch_scrolling_ = false;
      multi_touch_ = false;
      touch_start_x_ = touch_last_x_ = position.first;
      touch_start_y_ = touch_last_y_ = position.second;
      scroll_accumulator_ = 0.f;
      pointer_entered_ = true;
      dispatch(PointerEnter { position.first, position.second });
      dispatch(PointerMotion { position.first, position.second });
      dispatch(
        PointerButton { position.first, position.second, MouseButton::Left, true, ++serial_ }
      );
      return true;
    }
    case AMOTION_EVENT_ACTION_POINTER_DOWN:
      // 界面控件已独占指针：忽略额外手指，不取消正在进行的拖动。
      if (pointer_captured_) {
        return true;
      }
      // 第二根手指按下：取消单指按压，切换为双指滚动，避免触发点击或拖动
      if (touch_active_ && !touch_scrolling_) {
        if (pointer_entered_) {
          pointer_entered_ = false;
          dispatch(PointerCancel {});
        }
        touch_active_ = false;
      }
      multi_touch_ = true;
      scroll_accumulator_ = 0.f;
      multi_last_y_ = average_y(event, pointer_count);
      return true;
    case AMOTION_EVENT_ACTION_MOVE: {
      if (multi_touch_) {
        if (pointer_count < 2) {
          return true;
        }
        const float y = average_y(event, pointer_count);
        const float dy = y - multi_last_y_;
        multi_last_y_ = y;
        emit_wheel(touch_last_x_, touch_last_y_, dy);
        return true;
      }
      if (!touch_active_) {
        return false;
      }
      std::size_t index = pointer_count;
      for (std::size_t i = 0; i < pointer_count; ++i) {
        if (AMotionEvent_getPointerId(event, i) == touch_pointer_id_) {
          index = i;
          break;
        }
      }
      if (index == pointer_count) {
        return false;
      }
      const auto [ok, position] = pointer_position(event, index);
      if (!ok) {
        return false;
      }
      const float x = position.first;
      const float y = position.second;
      if (touch_scrolling_) {
        const float dy = y - touch_last_y_;
        touch_last_x_ = x;
        touch_last_y_ = y;
        emit_wheel(x, y, dy);
        return true;
      }
      if (!pointer_captured_) {
        const float total_x = x - touch_start_x_;
        const float total_y = y - touch_start_y_;
        if (std::abs(total_y) > kScrollSlop && std::abs(total_y) > std::abs(total_x) * 1.5f) {
          // 手指主要沿垂直方向移动：取消按压并转为滚轮滚动
          touch_scrolling_ = true;
          if (pointer_entered_) {
            pointer_entered_ = false;
            dispatch(PointerCancel {});
          }
          touch_last_x_ = x;
          touch_last_y_ = y;
          scroll_accumulator_ = 0.f;
          emit_wheel(x, y, total_y);
          return true;
        }
      }
      touch_last_x_ = x;
      touch_last_y_ = y;
      dispatch(PointerMotion { x, y });
      return true;
    }
    case AMOTION_EVENT_ACTION_POINTER_UP:
      if (pointer_captured_) {
        return true;
      }
      if (multi_touch_ && pointer_count > 1) {
        float sum = 0.f;
        std::size_t remaining = 0;
        for (std::size_t i = 0; i < pointer_count; ++i) {
          if (i == pointer_index) {
            continue;
          }
          sum += AMotionEvent_getY(event, i);
          ++remaining;
        }
        multi_last_y_ = remaining > 0 ? sum / static_cast<float>(remaining) : 0.f;
      }
      return true;
    case AMOTION_EVENT_ACTION_UP:
    case AMOTION_EVENT_ACTION_CANCEL: {
      if (multi_touch_) {
        multi_touch_ = false;
        touch_active_ = false;
        touch_scrolling_ = false;
        scroll_accumulator_ = 0.f;
        return true;
      }
      if (!touch_active_) {
        return false;
      }
      const auto [ok, position] = pointer_position(event, 0);
      const float x = ok ? position.first : touch_last_x_;
      const float y = ok ? position.second : touch_last_y_;
      const bool cancelled = masked == AMOTION_EVENT_ACTION_CANCEL;
      if (cancelled && pointer_entered_) {
        dispatch(PointerCancel {});
      } else if (!touch_scrolling_ && !cancelled) {
        dispatch(PointerButton { x, y, MouseButton::Left, false, ++serial_ });
      }
      if (pointer_entered_) {
        pointer_entered_ = false;
        dispatch(PointerLeave {});
      }
      touch_active_ = false;
      touch_scrolling_ = false;
      touch_pointer_id_ = -1;
      scroll_accumulator_ = 0.f;
      return true;
    }
    default: return false;
  }
}

bool AndroidWindow::handle_mouse_event(const AInputEvent *const event) {
  const std::int32_t action = AMotionEvent_getAction(event);
  const std::int32_t masked = action & AMOTION_EVENT_ACTION_MASK;
  const auto [ok, position] = pointer_position(event, 0);
  if (!ok) {
    return false;
  }
  const float x = position.first;
  const float y = position.second;
  switch (masked) {
    case AMOTION_EVENT_ACTION_HOVER_ENTER:
    case AMOTION_EVENT_ACTION_HOVER_MOVE:
      if (pointer_captured_) {
        return true;
      }
      if (!pointer_entered_) {
        pointer_entered_ = true;
        dispatch(PointerEnter { x, y });
      }
      if (masked == AMOTION_EVENT_ACTION_HOVER_MOVE) {
        dispatch(PointerMotion { x, y });
      }
      return true;
    case AMOTION_EVENT_ACTION_HOVER_EXIT:
      if (pointer_captured_) {
        return true;
      }
      if (pointer_entered_) {
        pointer_entered_ = false;
        dispatch(PointerLeave {});
      }
      return true;
    case AMOTION_EVENT_ACTION_DOWN:
      if (pointer_captured_) {
        return true;
      }
      if (!pointer_entered_) {
        pointer_entered_ = true;
        dispatch(PointerEnter { x, y });
      }
      mouse_pressed_ = mouse_button_from_android(AMotionEvent_getActionButton(event));
      dispatch(PointerMotion { x, y });
      dispatch(PointerButton { x, y, mouse_pressed_, true, ++serial_ });
      return true;
    case AMOTION_EVENT_ACTION_UP:
      dispatch(PointerMotion { x, y });
      dispatch(PointerButton { x, y, mouse_pressed_, false, ++serial_ });
      return true;
    case AMOTION_EVENT_ACTION_MOVE: dispatch(PointerMotion { x, y }); return true;
    case AMOTION_EVENT_ACTION_CANCEL:
      if (pointer_entered_) {
        pointer_entered_ = false;
        dispatch(PointerCancel {});
        dispatch(PointerLeave {});
      }
      return true;
    case AMOTION_EVENT_ACTION_SCROLL: {
      if (pointer_captured_) {
        return true;
      }
      const float axis_x = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_HSCROLL, 0);
      const float axis_y = AMotionEvent_getAxisValue(event, AMOTION_EVENT_AXIS_VSCROLL, 0);
      if (axis_x != 0.f || axis_y != 0.f) {
        dispatch(PointerAxis { x, y, axis_x, axis_y });
      }
      return true;
    }
    default: return false;
  }
}

bool AndroidWindow::handle_key_event(const AInputEvent *const event) {
  const Key key = translate_key(AKeyEvent_getKeyCode(event));
  if (key == Key::None) {
    return false;
  }
  const Modifiers modifiers = translate_modifiers(AKeyEvent_getMetaState(event));
  const std::int32_t action = AKeyEvent_getAction(event);
  if (action == AKEY_EVENT_ACTION_DOWN) {
    dispatch(KeyPress { key, modifiers, AKeyEvent_getRepeatCount(event) > 0 });
    return true;
  }
  if (action == AKEY_EVENT_ACTION_UP) {
    dispatch(KeyRelease { key, modifiers });
    return true;
  }
  return false;
}

AndroidDisplay::AndroidDisplay(android_app *const app) : app_(app) {
  choreographer_ = AChoreographer_getInstance();
  app_->userData = this;
  app_->onAppCmd = &AndroidDisplay::on_app_command;
  app_->onInputEvent = &AndroidDisplay::on_input_event;
}

AndroidDisplay::~AndroidDisplay() {
  pending_frame_ = nullptr;
  if (app_ != nullptr && app_->userData == this) {
    app_->userData = nullptr;
    app_->onAppCmd = nullptr;
    app_->onInputEvent = nullptr;
  }
}

void AndroidDisplay::on_app_command(android_app *const app, const std::int32_t cmd) {
  if (auto *const display = static_cast<AndroidDisplay *>(app->userData); display != nullptr) {
    display->handle_command(cmd);
  }
}

std::int32_t AndroidDisplay::on_input_event(android_app *const app, AInputEvent *const event) {
  auto *const display = static_cast<AndroidDisplay *>(app->userData);
  return display != nullptr ? display->handle_input(event) : 0;
}

bool AndroidDisplay::deliver_frame() {
  auto *const window = std::exchange(pending_frame_, nullptr);
  if (!window) {
    return false;
  }
  window->dispatch(FramePresented {});
  return true;
}

bool AndroidDisplay::pump(const int timeout_ms) {
  bool processed = false;
  int events = 0;
  void *data = nullptr;
  const int ident = ALooper_pollOnce(timeout_ms, nullptr, &events, &data);
  if (ident >= 0 && data != nullptr) {
    auto *const source = static_cast<android_poll_source *>(data);
    if (source->process != nullptr) {
      source->process(app_, source);
      processed = true;
    }
  }
  return processed;
}

bool AndroidDisplay::poll() {
  bool processed = false;
  for (;;) {
    int events = 0;
    void *data = nullptr;
    const int ident = ALooper_pollOnce(0, nullptr, &events, &data);
    if (ident < 0) {
      break;
    }
    if (data != nullptr) {
      auto *const source = static_cast<android_poll_source *>(data);
      if (source->process != nullptr) {
        source->process(app_, source);
        processed = true;
      }
    }
    if (app_->destroyRequested) {
      break;
    }
  }
  if (!choreographer_) {
    processed = deliver_frame() || processed;
  }
  return processed;
}

bool AndroidDisplay::wait(const std::optional<std::chrono::milliseconds> timeout) {
  if (!choreographer_ && deliver_frame()) {
    return true;
  }
  int timeout_ms = -1;
  if (timeout.has_value()) {
    const auto count = std::clamp<std::int64_t>(timeout->count(), 0, 1'000'000'000);
    timeout_ms = static_cast<int>(count);
  }
  const bool processed = pump(timeout_ms);
  const bool more = poll() || processed;
  return more;
}

void AndroidDisplay::wake() noexcept {
  if (app_ != nullptr && app_->looper != nullptr) {
    ALooper_wake(app_->looper);
  }
}

bool AndroidDisplay::is_alive() const noexcept {
  return app_ != nullptr && !destroy_requested_ && app_->destroyRequested == 0;
}

std::unique_ptr<NativeWindow>
AndroidDisplay::create_window(const WindowDesc &desc, WindowHandler &handler) {
  if (primary_ != nullptr) {
    throw std::runtime_error("同一个 NativeActivity 只能创建一个顶层窗口");
  }
  auto window = std::make_unique<AndroidWindow>(*this, handler, desc);
  primary_ = window.get();
  if (app_->window != nullptr) {
    window->attach_window(app_->window);
  }
  return window;
}

void AndroidDisplay::request_frame(AndroidWindow &window) {
  if (pending_frame_) {
    return;
  }
  pending_frame_ = &window;
  post_vsync();
}

bool AndroidDisplay::post_vsync() {
  if (!choreographer_) {
    return false;
  }
  if (std::exchange(vsync_posted_, true)) {
    return true;
  }
  // 回调仅在原生线程轮询 Looper 时触发。通过胶水对象查找仍存活的显示连接。
  AChoreographer_postFrameCallback64(
    choreographer_,
    [](const std::int64_t time_ns, void *const data) {
      auto *const app = static_cast<android_app *>(data);
      if (auto *const display = static_cast<AndroidDisplay *>(app->userData)) {
        display->vsync_posted_ = false;
        display->deliver_frame();
        if (display->primary_ && display->primary_->is_ready() && !display->destroy_requested_) {
          vsync.emit(time_ns);
        }
      }
    },
    app_
  );
  return true;
}

bool request_vsync() {
  auto *const display =
    registered_app ? static_cast<AndroidDisplay *>(registered_app->userData) : nullptr;
  return display && display->post_vsync();
}

void AndroidDisplay::remove_window(AndroidWindow &window) noexcept {
  if (pending_frame_ == &window) {
    pending_frame_ = nullptr;
  }
  if (primary_ == &window) {
    primary_ = nullptr;
  }
}

void AndroidDisplay::handle_command(const std::int32_t cmd) {
  switch (cmd) {
    case APP_CMD_INIT_WINDOW:
      if (primary_ != nullptr && app_->window != nullptr) {
        primary_->attach_window(app_->window);
      }
      break;
    case APP_CMD_TERM_WINDOW:
      if (primary_ != nullptr) {
        primary_->detach_window();
      }
      break;
    case APP_CMD_CONTENT_RECT_CHANGED:
    case APP_CMD_WINDOW_RESIZED:
      if (primary_ != nullptr) {
        primary_->handle_resize();
      }
      break;
    case APP_CMD_WINDOW_REDRAW_NEEDED:
      if (primary_ != nullptr) {
        primary_->handle_redraw();
      }
      break;
    case APP_CMD_CONFIG_CHANGED:
      if (primary_ != nullptr) {
        primary_->handle_resize();
      }
      break;
    case APP_CMD_GAINED_FOCUS:
      if (primary_ != nullptr) {
        primary_->set_focused(true);
      }
      break;
    case APP_CMD_LOST_FOCUS:
      if (primary_ != nullptr) {
        primary_->set_focused(false);
      }
      break;
    case APP_CMD_DESTROY:
      destroy_requested_ = true;
      if (primary_ != nullptr) {
        primary_->dispatch(CloseRequested {});
      }
      break;
    default: break;
  }
}

std::int32_t AndroidDisplay::handle_input(AInputEvent *const event) {
  if (event == nullptr) {
    return 0;
  }
  if (primary_ == nullptr) {
    return 0;
  }
  switch (AInputEvent_getType(event)) {
    case AINPUT_EVENT_TYPE_MOTION: return primary_->handle_motion_event(event) ? 1 : 0;
    case AINPUT_EVENT_TYPE_KEY: return primary_->handle_key_event(event) ? 1 : 0;
    default: return 0;
  }
}

void set_application(void *const application) noexcept {
  registered_app = static_cast<android_app *>(application);
}

std::unique_ptr<Display> connect(const bool hide_status_bar) {
  if (registered_app == nullptr) {
    throw std::runtime_error("Android 平台连接尚未登记 android_app");
  }
  // 仅控制状态栏，导航栏由系统管理。
  ANativeActivity_setWindowFlags(
    registered_app->activity,
    hide_status_bar ? AWINDOW_FLAG_FULLSCREEN : 0,
    hide_status_bar ? 0 : AWINDOW_FLAG_FULLSCREEN
  );
  return std::make_unique<AndroidDisplay>(registered_app);
}

} // namespace yuri::platform::android
