// ReSharper disable CppTooWideScopeInitStatement
export module yuri.glfw.window;

import yuri.glfw.api;
import yuri.glfw.context;
import yuri.vulkan;
import yuri.configuration;
import yuri.core;
import yuri.skia;
import std;
import yuri.ui;
#ifdef __linux__
import yuri.glfw.wayland_cursor;
#endif

using namespace ui::widgets;

export namespace glfw {

class Window : public Widget, public WindowBase {

protected:
  std::string title_;                                        // 窗口标题
  GLFWwindow *window_ = nullptr;                             // 窗口指针
  WindowContext context_;                                    // context
  float cursor_x = 0.0f;                                     // 鼠标位置—x
  float cursor_y = 0.0f;                                     // 鼠标位置-y
  skia::SkColor background_color = skia::skia_colors::white; // 背景色

public:
  Window(int width, int height, std::string_view title = "yuri");
  ~Window() override;

  /**
   * 检查窗口状态
   * @return 是否应该关闭窗口
   */
  [[nodiscard]] bool shouldClose() const;

  /**
   * 展示窗口
   */
  void show();

  /**
   * 获取下一个渲染帧数据
   * 仅保证该帧在当前周期内有效，
   * 请不要保存该指针
   */
  render_frame *acquireNextFrame();

  /**
   * 开始执行绘制
   */
  void run();

  /**
   * 获取当前鼠标指针位置
   * @return 鼠标位置
   */
  [[nodiscard]] skia::SkPoint cursorPosition() const override;

  /**
   * 展示debug信息
   */
  void showDebugInfo() const;

  /**
   * 设置鼠标指针
   */
  void doSetCursor(CursorType type) override;

protected:
  /** 根据当前鼠标坐标更新窗口的 hover 路径，窗口外的捕获事件只清除 hover。 */
  void update_mouse_hover();

  friend void onResizeStatic(GLFWwindow *window, int width, int height);
  friend void onMouseMoveStatic(GLFWwindow *window, double x, double y);
  friend void onMouseEnterStatic(GLFWwindow *window, int is_entered);
  friend void onMouseButtonStatic(GLFWwindow *window, int button, int action, int mods);
  friend void onScrollStatic(GLFWwindow *window, double xoffset, double yoffset);
  friend void onSetWindowIconifyStatic(GLFWwindow *window, int iconified);

#ifdef __linux__
private:
  std::optional<WaylandCursor> wayland_cursor_; // 当前窗口的合成器光标设备
#endif
};

/**
 * 静态size更改回调函数
 */
void onResizeStatic(GLFWwindow *window, const int width, const int height) {
  // 忽略最小化
  if (width > 0 && height > 0) {
    const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
    if (width == static_cast<int>(self->width_) && height == static_cast<int>(self->height_)) {
      return;
    }
    // 重建交换链
    self->context_.destroy_swapchain();
    self->context_.create_swapchain();

    // 调用resize
    self->resize(static_cast<float>(width), static_cast<float>(height));
  }
}

/**
 * 静态 鼠标移动事件回调
 */
void onMouseMoveStatic(GLFWwindow *window, const double x, const double y) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  self->cursor_x = static_cast<float>(x);
  self->cursor_y = static_cast<float>(y);
  if (self->visible_) {
    self->update_mouse_hover();
    self->mouse_move(self->cursor_x, self->cursor_y);
  }
}

/**
 * 静态 鼠标进入/进出事件回调
 */
void onMouseEnterStatic(GLFWwindow *window, const int is_entered) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  double x, y;
  glfwGetCursorPos(window, &x, &y);
  self->cursor_x = static_cast<float>(x);
  self->cursor_y = static_cast<float>(y);
  if (self->visible_) {
    if (is_entered) {
      self->update_mouse_hover();
    } else {
      self->clear_hover_state(self->cursor_x, self->cursor_y);
    }
  }
}

/**
 * 静态 鼠标点击回调
 */
void onMouseButtonStatic(GLFWwindow *window, const int button, const int action, const int mods) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  if (!self->visible_) {
    return;
  }

  // 按下前可能没有发生 move，直接读取当前位置，避免使用过期坐标。
  double x, y;
  glfwGetCursorPos(window, &x, &y);
  self->cursor_x = static_cast<float>(x);
  self->cursor_y = static_cast<float>(y);

  self->update_mouse_hover();
  if (button == left_mouse_button) {
    if (action == button_pressed) {
      self->mouse_left_pressed(self->cursor_x, self->cursor_y);
    } else if (action == button_released) {
      self->mouse_left_released(self->cursor_x, self->cursor_y);
    }
  } else if (button == right_mouse_button) {
    if (action == button_pressed) {
      self->mouse_right_pressed(self->cursor_x, self->cursor_y);
    } else if (action == button_released) {
      self->mouse_right_released(self->cursor_x, self->cursor_y);
    }
  }
}

/**
 * 静态 鼠标滚轮回调
 */
void onScrollStatic(GLFWwindow *window, const double xoffset, const double yoffset) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  if (self->visible_) {
    // 空闲等待可能跨过整个动画时长，滚轮动画从事件到达时开始计时。
    profiling::frame_clock.update();
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    self->cursor_x = static_cast<float>(x);
    self->cursor_y = static_cast<float>(y);
    self->update_mouse_hover();
    self->mouse_wheel(self->cursor_x, self->cursor_y, static_cast<float>(xoffset), static_cast<float>(yoffset));
  }
}

void onSetWindowIconifyStatic(GLFWwindow *window, const int iconified) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  self->visible_ = !iconified;
}

void Window::update_mouse_hover() {
  // GLFW 在按住鼠标拖出窗口后仍会送达捕获事件，不能据此让窗口重新进入 hover。
  if (local_bounds().contains(cursor_x, cursor_y)) {
    update_hover_state(cursor_x, cursor_y);
  } else {
    clear_hover_state(cursor_x, cursor_y);
  }
}

Window::Window(const int width, const int height, const std::string_view title) :
  Widget(nullptr),
  title_(title),
  window_(create_window(width, height, title_)),
  context_(window_) {

  // 更新几何信息
  set_geometry(0, 0, width, height); // NOLINT(*-narrowing-conversions)

#ifdef __linux__
  wayland_cursor_.emplace(window_);
#else
  // 窗口居中
  auto [w, h] = getPrimaryMonitorSize();
  glfwSetWindowPos(window_, (w - width_) / 2, (h - height_) / 2);  // NOLINT(*-narrowing-conversions)
#endif

  // GLFW 窗口大小回调
  glfwSetWindowUserPointer(window_, this);
  glfwSetFramebufferSizeCallback(window_, onResizeStatic);
  glfwSetCursorPosCallback(window_, onMouseMoveStatic);
  glfwSetMouseButtonCallback(window_, onMouseButtonStatic);
  glfwSetCursorEnterCallback(window_, onMouseEnterStatic);
  glfwSetScrollCallback(window_, onScrollStatic);
  glfwSetWindowIconifyCallback(window_, onSetWindowIconifyStatic);

  // 打印debug信息
  if constexpr (is_debug_mode) {
    showDebugInfo();
  }
}

Window::~Window() {
#ifdef __linux__
  wayland_cursor_.reset();
#endif
  destroy_window(window_);
}

bool Window::shouldClose() const {
  return glfwWindowShouldClose(window_);
}

void Window::show() {
  glfwShowWindow(window_);
  run();
}

render_frame *Window::acquireNextFrame() {
  return context_.acquire_next_frame();
}

void Window::run() {
  while (!shouldClose()) {
    profiling::frame_clock.update();

    // 最小化时也要处理后台线程投递的任务。
    ui::dispatcher.processPending();

    if (!visible_) {
      // 不可见时阻塞等待事件
      glfwWaitEvents();
      continue;
    }

    // 获取下一帧图像
    const auto frame = acquireNextFrame();

    // 更新动画
    const bool update_animation_success = animation_manager->update();

    // 更新布局
    update_layout();

    // 清空背景
    frame->sk_surface->getCanvas()->clear(background_color);

    // 渲染
    render(frame->sk_surface->getCanvas());

    // 提交并展示渲染内容
    frame->submit();
    frame->present();

    // 空闲时交由等待函数分发事件，让输入启动的动画在下一帧继续。
    if (update_animation_success) {
      glfwPollEvents();
    } else {
      glfwWaitEvents();
    }
  }
}

skia::SkPoint Window::cursorPosition() const {
  return {cursor_x, cursor_y};
}

void Window::showDebugInfo() const { // NOLINT(*-convert-member-functions-to-static)
  auto caps = context_.capabilities;
  yuri::info("Surface capabilities:");
  yuri::info("  minImageCount: {}", caps.minImageCount);
  yuri::info("  maxImageCount: {}", caps.maxImageCount);
  yuri::info("  currentExtent: {} x {}", caps.currentExtent.width, caps.currentExtent.height);

  const auto formats = vulkan_context->physical_device.getSurfaceFormatsKHR(context_.surface);
  auto res = vk::check_surface_format_support(formats.value, vk::defaults::default_surface_format, vk::defaults::default_surface_color_space);
  yuri::info("format: {}, space_khr: {} 支持情况 -> {}", vk::to_string(vk::defaults::default_surface_format), vk::to_string(vk::defaults::default_surface_color_space), res);
}

void Window::doSetCursor(const CursorType type) {
#ifdef __linux__
  if (wayland_cursor_->set_cursor(type)) {
    return;
  }
#endif
  setStandardCursor(window_, type);
}

} // namespace glfw
