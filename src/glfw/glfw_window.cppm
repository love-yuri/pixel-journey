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

using namespace ui;
using namespace ui::components;

export namespace glfw {

/**
 * 窗口的帧插件，接管取帧和呈现，供画面不经过交换链显示的窗口使用。
 * 普通窗口不安装插件，直接使用交换链。
 */
class FramePlugin {
public:
  virtual ~FramePlugin() = default;

  /**
   * 开始一帧，取出本帧的画布。
   * @return 本帧的画布，暂时取不到时返回空指针，本帧跳过
   */
  [[nodiscard]] virtual skia::SkCanvas *begin_frame() = 0;

  /**
   * 提交并呈现 begin_frame 返回的画布上的内容。
   * @return 是否需要重建渲染目标后重试
   */
  virtual bool end_frame() = 0;
};

class Window : public Widget, public WindowBase {
public:
  /**
   * 创建带独立渲染资源的窗口。
   * @param width 初始宽度。
   * @param height 初始高度。
   * @param title 窗口标题。
   * @param hints 原生窗口样式。
   */
  Window(int width, int height, std::string_view title = "yuri", const WindowHints &hints = {});

  /** 按渲染资源、原生窗口的顺序释放资源。 */
  ~Window() override;

  /** 获取、绘制并呈现一帧，返回是否需要重建渲染目标后重试。 */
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

  /** 窗口当前是否拥有输入焦点。 */
  [[nodiscard]] bool is_focused() const noexcept override;

  /**
   * 获取窗口客户区的屏幕位置和大小，单位为屏幕坐标。
   * @return <x, y, width, height>
   */
  [[nodiscard]] std::tuple<int, int, int, int> native_bounds() const;

  /**
   * 按内容像素设置客户区大小，高 DPI 下由系统缩放换算屏幕坐标，控件尺寸随帧缓冲更新。
   * @param width 内容宽度（像素）
   * @param height 内容高度（像素）
   */
  void set_content_size(int width, int height) const;

  /** 请求窗口在下一个事件循环重新绘制。 */
  void request_redraw() override;

  /** 窗口是否有待绘制的内容，包括尚未重建的交换链。 */
  [[nodiscard]] bool needs_redraw() const noexcept;

  Signal<> closed; // 窗口关闭并即将释放渲染资源时触发

  /**
   * 获取当前鼠标指针位置
   * @return 鼠标位置
   */
  [[nodiscard]] skia::SkPoint cursor_position() const override;

  /**
   * 设置鼠标指针。
   * @param type 光标样式。
   */
  void do_set_cursor(CursorType type) override;

protected:
  /**
   * 创建画面由帧插件提供的窗口，不建立交换链。
   * @param width 初始宽度。
   * @param height 初始高度。
   * @param title 窗口标题。
   * @param hints 原生窗口样式。
   * @param plugin 帧插件，必须比窗口活得久；为空时画面走交换链
   */
  Window(
    int width,
    int height,
    std::string_view title,
    const WindowHints &hints,
    FramePlugin *plugin
  );

  /** 系统请求关闭窗口时调用，返回 false 可保留窗口。 */
  virtual bool on_close_requested();

  /** 原生窗口句柄，窗口释放后为空指针。 */
  [[nodiscard]] GLFWwindow *native_handle() const noexcept {
    return window_;
  }

  skia::SkColor background_color_ = skia::skia_colors::white; // 背景色

private:
  /** 输出窗口表面和格式信息。 */
  void show_debug_info() const;

  /** 根据当前鼠标坐标更新窗口的 hover 路径，窗口外的捕获事件只清除 hover。 */
  void update_mouse_hover();

  /** 从交换链取出下一帧的画布，取不到时返回空指针。 */
  [[nodiscard]] skia::SkCanvas *acquire_swapchain_frame() const;

  /** 提交并呈现交换链中的当前帧。 */
  [[nodiscard]] bool present_swapchain_frame() const;

  friend void onResizeStatic(GLFWwindow *window, int width, int height);
  friend void onMouseMoveStatic(GLFWwindow *window, double x, double y);
  friend void onMouseEnterStatic(GLFWwindow *window, int is_entered);
  friend void onMouseButtonStatic(GLFWwindow *window, int button, int action, int mods);
  friend void onScrollStatic(GLFWwindow *window, double xoffset, double yoffset);
  friend void onSetWindowIconifyStatic(GLFWwindow *window, int iconified);

  GLFWwindow *window_;                     // 原生窗口句柄
  FramePlugin *plugin_ = nullptr;          // 帧插件，为空时画面走交换链
  std::unique_ptr<WindowContext> context_; // Vulkan 窗口上下文，安装了帧插件的窗口没有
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

Window::Window(
  const int width,
  const int height,
  const std::string_view title,
  const WindowHints &hints
) : Window(width, height, title, hints, nullptr) {
}

Window::Window(
  const int width,
  const int height,
  const std::string_view title,
  const WindowHints &hints,
  FramePlugin *const plugin
) :
  Widget(nullptr), window_(create_window(width, height, std::string(title), hints)),
  plugin_(plugin) {
  if (!plugin_) {
    // 透明窗口请求交换链按预乘 Alpha 合成，普通窗口保持不透明
    context_ = std::make_unique<WindowContext>(
      window_,
      hints.transparent ? vk::CompositeAlphaFlagBitsKHR::ePreMultiplied :
                          vk::CompositeAlphaFlagBitsKHR::eOpaque
    );
  }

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
    if (context_) {
      show_debug_info();
    }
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
  set_visible(true);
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
  // 隐藏期间主循环不再为本窗口取帧，重新显示时恢复
  set_visible(false);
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

bool Window::is_focused() const noexcept {
  return window_ != nullptr && is_window_focused(window_);
}

std::tuple<int, int, int, int> Window::native_bounds() const {
  if (!window_) {
    return { 0, 0, 0, 0 };
  }
  return get_window_bounds(window_);
}

void Window::set_content_size(const int width, const int height) const {
  if (!window_) {
    return;
  }

  // 控件使用帧缓冲像素，屏幕坐标按帧缓冲与客户区大小的比例换算。
  const auto [buffer_width, buffer_height] = get_buffer_size(window_);
  const auto client = get_window_bounds(window_);
  const auto client_width = std::get<2>(client);
  const auto client_height = std::get<3>(client);
  const auto scale_x = client_width > 0 ? static_cast<float>(buffer_width) / client_width : 1.0f;
  const auto scale_y = client_height > 0 ? static_cast<float>(buffer_height) / client_height : 1.0f;
  resize_window(
    window_,
    std::ceil(static_cast<float>(width) / scale_x),
    std::ceil(static_cast<float>(height) / scale_y)
  );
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

skia::SkCanvas *Window::acquire_swapchain_frame() const {
  if (rebuild_swapchain_) {
    context_->destroy_swapchain();
    context_->create_swapchain();
  }

  // 获取下一帧图像
  const auto frame = context_->acquire_next_frame();
  return frame != nullptr ? frame->sk_surface->getCanvas() : nullptr;
}

bool Window::present_swapchain_frame() const {
  auto &frame = *context_->current_frame;
  frame.submit();
  return frame.present();
}

bool Window::draw_frame() {
  redraw_requested_ = false;

  const auto frame_started_us = profiling::now_microseconds();
  const bool had_layout_work = layout_dirty_ != ui::layout::LayoutDirty::None;

  // 获取下一帧的画布：安装了帧插件的窗口由插件提供，其余窗口从交换链取
  auto *const canvas = plugin_ ? plugin_->begin_frame() : acquire_swapchain_frame();
  const auto acquired_us = profiling::now_microseconds();
  if (canvas == nullptr) {
    rebuild_swapchain_ = true;
    profiling::render_stats->record_skipped_frame(this);
    return true;
  }

  // 更新布局
  update_layout();
  const auto layout_finished_us = profiling::now_microseconds();

  // 清空背景
  canvas->clear(background_color_);

  // 渲染
  render(canvas);
  const auto rendered_us = profiling::now_microseconds();

  // 提交并展示渲染内容
  const bool rebuild_swapchain = plugin_ ? plugin_->end_frame() : present_swapchain_frame();
  const auto presented_us = profiling::now_microseconds();

  const profiling::FrameTiming timing {
    .start_us = frame_started_us,
    .acquire_us = static_cast<std::uint32_t>(acquired_us - frame_started_us),
    .layout_us = static_cast<std::uint32_t>(layout_finished_us - acquired_us),
    .render_us = static_cast<std::uint32_t>(rendered_us - layout_finished_us),
    .submit_us = static_cast<std::uint32_t>(presented_us - rendered_us),
    // 安装了帧插件的窗口没有 GPU 计时
    .gpu_ms = context_ ? context_->take_gpu_frame_ms() : -1.0f,
    .idle = !had_layout_work && !profiling::render_stats->animating(),
    .width = static_cast<std::uint32_t>(width_),
    .height = static_cast<std::uint32_t>(height_),
  };
  profiling::render_stats->record_frame(this, timing);

  // 展示渲染内容
  return rebuild_swapchain_ = rebuild_swapchain;
}

skia::SkPoint Window::cursor_position() const {
  return { cursor_x_, cursor_y_ };
}

void Window::show_debug_info() const {
  const auto &caps = context_->capabilities;
  yuri::info("Surface capabilities:");
  yuri::info("  minImageCount: {}", caps.minImageCount);
  yuri::info("  maxImageCount: {}", caps.maxImageCount);
  yuri::info("  currentExtent: {} x {}", caps.currentExtent.width, caps.currentExtent.height);

  const auto formats = vulkan_context->physical_device.getSurfaceFormatsKHR(context_->surface);
  auto res = vk::check_surface_format_support(formats.value, vk::defaults::default_surface_format, vk::defaults::default_surface_color_space);
  yuri::info("format: {}, space_khr: {} 支持情况 -> {}", vk::to_string(vk::defaults::default_surface_format), vk::to_string(vk::defaults::default_surface_color_space), res);
}

void Window::do_set_cursor(const CursorType type) {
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
