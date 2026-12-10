// ReSharper disable CppTooWideScopeInitStatement
export module yuri.glfw:window;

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
public:
  /**
   * 创建带独立渲染资源的窗口。
   * @param width 初始宽度。
   * @param height 初始高度。
   * @param title 窗口标题。
   */
  Window(int width, int height, std::string_view title = "yuri");

  /** 按渲染资源、原生窗口的顺序释放资源。 */
  ~Window() override;

  /** 获取、绘制并呈现一帧，返回是否需要重建交换链后重试。 */
  bool draw_frame();

  /** 释放窗口的 Vulkan 资源和原生句柄。 */
  void release_window();

  /**
   * 检查窗口状态
   * @return 是否应该关闭窗口
   */
  [[nodiscard]] bool should_close() const;

  /**
   * 展示窗口
   */
  void show();

  /** 隐藏窗口，保留资源供下次显示。 */
  void hide();

  /** 请求关闭窗口，由 Application 在事件回调之外释放资源。 */
  void close() const;

  /** 请求操作系统将焦点切换到本窗口。 */
  void focus() const;

  /**
   * 请求操作系统将窗口移动到指定屏幕坐标。
   * @param x 屏幕横坐标
   * @param y 屏幕纵坐标
   */
  void set_position(int x, int y) const;

  /**
   * 设置窗口允许的最小原生尺寸。
   * @param min_width 最小宽度
   * @param min_height 最小高度
   */
  void set_size_limits(int min_width, int min_height) const;

  /**
   * 设置窗口标题栏使用深色模式（仅 Windows 生效）。
   * @param enabled 是否使用深色标题栏
   */
  void set_dark_title_bar(bool enabled) const;

  /** 请求窗口在下一个事件循环重新绘制。 */
  void request_redraw() override;

  /** 窗口是否有待绘制的内容，包括尚未重建的交换链。 */
  [[nodiscard]] bool needs_redraw() const noexcept;

  Signal<> closed; // 窗口关闭并即将释放渲染资源时触发

  /**
   * 获取当前鼠标指针位置
   * @return 鼠标位置
   */
  [[nodiscard]] skia::SkPoint cursorPosition() const override;

  /**
   * 设置鼠标指针。
   * @param type 光标样式。
   */
  void doSetCursor(CursorType type) override;

protected:
  /** 系统请求关闭窗口时调用，返回 false 可保留窗口。 */
  virtual bool on_close_requested();

  skia::SkColor background_color_ = skia::skia_colors::white; // 背景色

private:
  /** 输出窗口表面和格式信息。 */
  void show_debug_info() const;

  /** 根据当前鼠标坐标更新窗口的 hover 路径，窗口外的捕获事件只清除 hover。 */
  void update_mouse_hover();

  friend void onResizeStatic(GLFWwindow *window, int width, int height);
  friend void onMouseMoveStatic(GLFWwindow *window, double x, double y);
  friend void onMouseEnterStatic(GLFWwindow *window, int is_entered);
  friend void onMouseButtonStatic(GLFWwindow *window, int button, int action, int mods);
  friend void onScrollStatic(GLFWwindow *window, double xoffset, double yoffset);
  friend void onSetWindowIconifyStatic(GLFWwindow *window, int iconified);

  GLFWwindow *window_;             // 原生窗口句柄
  WindowContext context_;          // Vulkan 窗口上下文
  bool rebuild_swapchain_ = false; // 下次绘制前是否重建交换链
  bool redraw_requested_ = true;   // 下一轮事件循环是否需要绘制
  float cursor_x_ = 0.0f;          // 鼠标横坐标
  float cursor_y_ = 0.0f;          // 鼠标纵坐标
#ifdef __linux__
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
    // 合并事件循环中连续到达的尺寸变化，下一帧只重建一次交换链。
    self->rebuild_swapchain_ = true;
    self->resize(static_cast<float>(width), static_cast<float>(height));
    self->request_redraw();
  }
}

/**
 * 静态 鼠标移动事件回调
 */
void onMouseMoveStatic(GLFWwindow *window, const double x, const double y) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  self->cursor_x_ = static_cast<float>(x);
  self->cursor_y_ = static_cast<float>(y);
  self->request_redraw();
  if (self->visible_) {
    self->update_mouse_hover();
    self->mouse_move(self->cursor_x_, self->cursor_y_);
  }
}

/**
 * 静态 鼠标进入/进出事件回调
 */
void onMouseEnterStatic(GLFWwindow *window, const int is_entered) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  double x, y;
  glfwGetCursorPos(window, &x, &y);
  self->cursor_x_ = static_cast<float>(x);
  self->cursor_y_ = static_cast<float>(y);
  self->request_redraw();
  if (self->visible_) {
    if (is_entered) {
      self->update_mouse_hover();
    } else {
      self->clear_hover_state(self->cursor_x_, self->cursor_y_);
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
  self->cursor_x_ = static_cast<float>(x);
  self->cursor_y_ = static_cast<float>(y);
  self->request_redraw();
  self->update_mouse_hover();
  if (button == left_mouse_button) {
    if (action == button_pressed) {
      self->mouse_left_pressed(self->cursor_x_, self->cursor_y_);
    } else if (action == button_released) {
      self->mouse_left_released(self->cursor_x_, self->cursor_y_);
    }
  } else if (button == right_mouse_button) {
    if (action == button_pressed) {
      self->mouse_right_pressed(self->cursor_x_, self->cursor_y_);
    } else if (action == button_released) {
      self->mouse_right_released(self->cursor_x_, self->cursor_y_);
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
    self->request_redraw();
    double x, y;
    glfwGetCursorPos(window, &x, &y);
    self->cursor_x_ = static_cast<float>(x);
    self->cursor_y_ = static_cast<float>(y);
    self->update_mouse_hover();
    self->mouse_wheel(
      self->cursor_x_, self->cursor_y_, static_cast<float>(xoffset), static_cast<float>(yoffset)
    );
  }
}

void onSetWindowIconifyStatic(GLFWwindow *window, const int iconified) {
  const auto self = static_cast<Window *>(glfwGetWindowUserPointer(window));
  self->visible_ = !iconified;
  self->request_redraw();
}

void Window::update_mouse_hover() {
  // GLFW 在按住鼠标拖出窗口后仍会送达捕获事件，不能据此让窗口重新进入 hover。
  if (local_bounds().contains(cursor_x_, cursor_y_)) {
    update_hover_state(cursor_x_, cursor_y_);
  } else {
    clear_hover_state(cursor_x_, cursor_y_);
  }
}

Window::Window(const int width, const int height, const std::string_view title) :
  Widget(nullptr), window_(create_window(width, height, std::string(title))),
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

  // 用原生窗口关联回调和当前窗口对象。
  auto *const window = window_;
  glfwSetWindowUserPointer(window, this);
  glfwSetFramebufferSizeCallback(window, onResizeStatic);
  glfwSetCursorPosCallback(window, onMouseMoveStatic);
  glfwSetMouseButtonCallback(window, onMouseButtonStatic);
  glfwSetCursorEnterCallback(window, onMouseEnterStatic);
  glfwSetScrollCallback(window, onScrollStatic);
  glfwSetWindowIconifyCallback(window, onSetWindowIconifyStatic);
  glfwSetWindowCloseCallback(window, [](GLFWwindow *handle) {
    const auto self = static_cast<Window *>(glfwGetWindowUserPointer(handle));
    if (!self->on_close_requested()) {
      glfwSetWindowShouldClose(handle, false);
    }
  });

  // 打印debug信息
  if constexpr (is_debug_mode) {
    show_debug_info();
  }

  // 注册window
  injector.get_required_service<AppHost>()->register_window(this);
  profiling::render_stats->add_window(this, title);
}

Window::~Window() {
  release_window();
}

void Window::release_window() {
  profiling::render_stats->remove_window(this);
  if (!window_) {
    return;
  }

  // 关闭前发送事件
  closed.emit();

#ifdef __linux__
  wayland_cursor_.reset();
#endif
  destroy_window(window_);
  window_ = nullptr;
}

bool Window::should_close() const {
  return window_ != nullptr && glfwWindowShouldClose(window_);
}

void Window::show() {
  if (!window_) {
    return;
  }
  glfwShowWindow(window_);
  profiling::render_stats->set_window_visible(this, true);
  request_redraw();
}

void Window::hide() {
  if (!window_) {
    return;
  }
  clear_hover_state(cursor_x_, cursor_y_);
  glfwHideWindow(window_);
  profiling::render_stats->set_window_visible(this, false);
  request_redraw();
}

void Window::close() const {
  if (!window_) {
    return;
  }
  glfwSetWindowShouldClose(window_, true);
  glfwPostEmptyEvent();
}

void Window::focus() const {
  if (!window_) {
    return;
  }
  glfwFocusWindow(window_);
}

void Window::set_position(const int x, const int y) const {
  if (!window_) {
    return;
  }
#ifdef __linux__
  // Wayland 不允许应用直接定位窗口，保持合成器分配的位置。
  static_cast<void>(x);
  static_cast<void>(y);
#else
  glfwSetWindowPos(window_, x, y);
#endif
}

void Window::set_size_limits(const int min_width, const int min_height) const {
  if (!window_) {
    return;
  }
  // GLFW_DONT_CARE 为 -1，不限制最大尺寸
  glfwSetWindowSizeLimits(window_, min_width, min_height, -1, -1);
}

void Window::set_dark_title_bar(const bool enabled) const {
  if (!window_) {
    return;
  }
  set_window_dark_title_bar(window_, enabled);
}

void Window::request_redraw() {
  redraw_requested_ = true;
}

bool Window::needs_redraw() const noexcept {
  return redraw_requested_ || rebuild_swapchain_;
}

bool Window::on_close_requested() {
  return true;
}

bool Window::draw_frame() {
  redraw_requested_ = false;

  const auto frame_started_us = profiling::now_microseconds();
  const bool had_layout_work = layout_dirty_ != ui::layout::LayoutDirty::None;

  if (rebuild_swapchain_) {
    context_.destroy_swapchain();
    context_.create_swapchain();
  }

  // 获取下一帧图像
  const auto frame = context_.acquire_next_frame();
  const auto acquired_us = profiling::now_microseconds();
  if (!frame) {
    rebuild_swapchain_ = true;
    profiling::render_stats->record_skipped_frame(this);
    return true;
  }

  // 更新布局
  update_layout();
  const auto layout_finished_us = profiling::now_microseconds();

  // 清空背景
  frame->sk_surface->getCanvas()->clear(background_color_);

  // 渲染
  render(frame->sk_surface->getCanvas());
  const auto rendered_us = profiling::now_microseconds();

  // 提交并展示渲染内容
  frame->submit();
  const bool rebuild_swapchain = frame->present();
  const auto presented_us = profiling::now_microseconds();

  const profiling::FrameTiming timing {
    .start_us = frame_started_us,
    .acquire_us = static_cast<std::uint32_t>(acquired_us - frame_started_us),
    .layout_us = static_cast<std::uint32_t>(layout_finished_us - acquired_us),
    .render_us = static_cast<std::uint32_t>(rendered_us - layout_finished_us),
    .submit_us = static_cast<std::uint32_t>(presented_us - rendered_us),
    .gpu_ms = context_.take_gpu_frame_ms(),
    .idle = !had_layout_work && !profiling::render_stats->animating(),
    .width = static_cast<std::uint32_t>(width_),
    .height = static_cast<std::uint32_t>(height_),
  };
  profiling::render_stats->record_frame(this, timing);

  // 展示渲染内容
  return rebuild_swapchain_ = rebuild_swapchain;
}

skia::SkPoint Window::cursorPosition() const {
  return { cursor_x_, cursor_y_ };
}

void Window::show_debug_info() const {
  const auto &caps = context_.capabilities;
  yuri::info("Surface capabilities:");
  yuri::info("  minImageCount: {}", caps.minImageCount);
  yuri::info("  maxImageCount: {}", caps.maxImageCount);
  yuri::info("  currentExtent: {} x {}", caps.currentExtent.width, caps.currentExtent.height);

  const auto formats = vulkan_context->physical_device.getSurfaceFormatsKHR(context_.surface);
  auto res = vk::check_surface_format_support(formats.value, vk::defaults::default_surface_format, vk::defaults::default_surface_color_space);
  yuri::info("format: {}, space_khr: {} 支持情况 -> {}", vk::to_string(vk::defaults::default_surface_format), vk::to_string(vk::defaults::default_surface_color_space), res);
}

void Window::doSetCursor(const CursorType type) {
  if (!window_) {
    return;
  }
#ifdef __linux__
  if (wayland_cursor_->set_cursor(type)) {
    return;
  }
#endif
  setStandardCursor(window_, type);
}

} // namespace glfw
