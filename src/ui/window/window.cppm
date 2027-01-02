//
// 顶层窗口：把一棵控件树呈现到原生窗口。
// 三个职责在这里分开：platform::NativeWindow 负责系统窗口，WindowBase 负责把平台事件路由到控件树，
// Window 负责帧调度与呈现（布局、绘制、交换链）。
// 按需渲染：只有收到重绘请求才绘制。零星的重绘等合成器回传上一帧的帧回调后再画；
// 动画期间下一帧紧接着提交，由交换链的队列限速，每个刷新周期都能提交一帧。
//
export module yuri.ui.window;

import yuri.graphics;
import yuri.ui.core;
import yuri.ui.animation;
import yuri.ui.runtime;
import yuri.core;
import yuri.profiling;
import yuri.platform;
import yuri.log;
import std;

using namespace yuri::graphics;

export namespace yuri::ui {

using platform::WindowHints; // 窗口样式

class Window;

/** 当前平台是否支持同时打开多个顶层窗口。 */
[[nodiscard]] bool supports_multiple_windows() noexcept {
  const auto *const display = platform::default_display();
  return display != nullptr && display->supports_multiple_windows();
}

/**
 * 获取全部尚未释放的窗口，按创建顺序排列。
 * @return 窗口列表
 */
[[nodiscard]] std::span<Window *const> inline windows() noexcept;

/**
 * 顶层窗口。窗口本身不是控件：控件树由 content() 给出，窗口只负责原生窗口、交换链和帧调度。
 * 空闲时不绘制任何帧；控件请求重绘、动画推进或平台事件改变窗口后才会绘制下一帧。
 * 覆盖层由窗口持有：绘制在控件树之上，优先于控件树接收指针事件，见 add_overlay()。
 */
class Window : public WindowBase {
public:
  Signal<> closed; // 窗口关闭并即将释放渲染资源时触发

  /**
   * 创建带独立渲染资源的窗口，窗口初始隐藏。
   * 需要先建立平台连接（Application::init），连接在窗口之前销毁会导致未定义行为。
   * @param width 初始内容宽度（逻辑像素）
   * @param height 初始内容高度（逻辑像素）
   * @param title 窗口标题
   * @param hints 原生窗口样式
   * @throws std::runtime_error 平台连接尚未建立，或原生窗口创建失败
   */
  Window(
    std::uint32_t width,
    std::uint32_t height,
    std::string_view title = "yuri",
    const WindowHints &hints = {}
  );

  /** 按交换链、原生窗口的顺序释放渲染资源。 */
  ~Window() override;

  /** 显示窗口并请求绘制首帧。 */
  void show();

  /** 隐藏窗口，保留资源供再次显示。 */
  void hide();

  /** 请求关闭窗口；由 Application 在事件回调之外释放资源。 */
  void close();

  /** 请求操作系统把输入焦点切换到本窗口。 */
  void focus() const;

  /**
   * 开始交互式移动窗口，之后的拖动由系统接管，用于没有标题栏的窗口。
   * 必须在按键按下的事件处理中调用；位置由合成器决定的平台（Wayland）只能用它移动窗口。
   * 移动开始后这次按键的松开不会再到达控件，控件树的鼠标状态随之丢弃。
   */
  void begin_move();

  /**
   * 设置窗口标题。
   * @param title 新标题
   */
  void set_title(std::string_view title) const;

  /**
   * 设置内容区允许的最小尺寸（逻辑像素）。
   * @param min_width 最小宽度
   * @param min_height 最小高度
   */
  void set_size_limits(std::uint32_t min_width, std::uint32_t min_height) const;

  /**
   * 按内容逻辑尺寸设置窗口大小；尺寸由合成器决定的窗口可能忽略该请求。
   * @param width 内容宽度
   * @param height 内容高度
   */
  void set_content_size(std::uint32_t width, std::uint32_t height) const;

  /**
   * 设置窗口背景色。
   * @param color 背景色
   */
  void set_background(const Color color) noexcept {
    background_ = color;
    request_redraw();
  }

  /** 获取窗口背景色。 */
  [[nodiscard]] inline Color background() const noexcept {
    return background_;
  }

  /** 窗口当前是否可见。 */
  [[nodiscard]] bool is_visible() const noexcept;

  /** 是否请求关闭窗口。 */
  [[nodiscard]] inline bool should_close() const noexcept {
    return close_requested_;
  }

  /** 获取帧缓冲宽度（像素）。 */
  [[nodiscard]] std::uint32_t pixel_width() const noexcept;

  /** 获取帧缓冲高度（像素）。 */
  [[nodiscard]] std::uint32_t pixel_height() const noexcept;

  /** 获取原生窗口；窗口释放后不能再调用。 */
  [[nodiscard]] inline platform::NativeWindow &native_window() const noexcept {
    return *native_;
  }

  /**
   * 窗口是否有待绘制的内容，包括尚未跟上尺寸的交换链，以及动画推进中对下一帧的需求。
   */
  [[nodiscard]] inline bool needs_redraw() const noexcept override {
    return WindowBase::needs_redraw() || swapchain_outdated_ || animating();
  }

  /**
   * 现在是否可以绘制：有内容待画、平台已完成首次配置，并且合成器已经显示上一帧。
   * 动画期间不等帧回调，见 animating_ahead()。
   * @return 可以绘制时为真
   */
  [[nodiscard]] bool ready_to_render() const noexcept;

  /**
   * 取得距下一次必须唤醒事件循环的剩余时间，用于等待帧回调或重试取帧。
   * 返回值可以直接交给 platform::Display::wait()。
   * @return 最长等待时间，没有需要等待的事情时为空
   */
  [[nodiscard]] std::optional<std::chrono::milliseconds> wakeup_delay() const noexcept;

  /**
   * 布局、绘制并呈现一帧。
   * @param pace 是否负责当前轮次的垂直同步等待
   * @return 交换链需要在重建后再画一帧时为真
   */
  bool render_frame(bool pace = true);

  /** 释放窗口的渲染资源和原生窗口，窗口对象本身由调用方销毁。 */
  void release_window();

  /**
   * 处理一个平台窗口事件。控件处理器抛出的异常在这里被捕获并记录，
   * 不会穿过平台层的事件派发。
   * @param event 平台窗口事件
   */
  void handle_event(const WindowEvent &event) override;

  void on_resize(std::uint32_t width, std::uint32_t height) override;
  void on_scale_changed(float scale) override;
  void on_close_requested() override;
  void on_frame_presented() override;

protected:
  /**
   * 系统请求关闭窗口时调用，返回 false 保留窗口。
   * @return 是否允许关闭
   */
  [[nodiscard]] virtual bool on_closing() {
    return true;
  }

  void apply_cursor(CursorShape shape) override;

  void apply_pointer_capture(bool captured) noexcept override;

private:
  /**
   * 构造函数里建立原生窗口、交换链和性能统计；Android 等待原生表面就绪。
   * @param width 初始内容宽度
   * @param height 初始内容高度
   * @param title 窗口标题
   * @param hints 原生窗口样式
   */
  void create_resources(
    std::uint32_t width,
    std::uint32_t height,
    std::string_view title,
    const WindowHints &hints
  );

  /** 为当前原生窗口表面创建交换链。 */
  void create_swapchain();

  std::unique_ptr<platform::NativeWindow> native_;           // 原生窗口
  std::unique_ptr<rhi::Swapchain> swapchain_;                // 后端无关的 RHI 交换链
  Color background_ = colors::white;                         // 背景色
  bool transparent_ = false;                                 // 是否创建透明交换链
  std::chrono::steady_clock::time_point frame_requested_at_; // 请求帧回调的时刻
  std::chrono::steady_clock::time_point retry_at_;           // 可以重试取帧缓冲的最早时刻
  bool swapchain_outdated_ = true;                           // 帧缓冲尺寸或缩放变化后需要重建交换链
  bool frame_pending_ = false;   // 已请求帧回调，合成器显示上一帧之前不再绘制
  bool close_requested_ = false; // 是否请求关闭窗口

  /**
   * 动画是否正在把下一帧往前推。
   * 等帧回调到达再画下一帧，提交总是赶不上下一个刷新点，合成器每两个刷新周期才显示一帧；
   * 动画期间改为呈现后紧接着提交下一帧，交换链的队列会把过快的提交挡到刷新率上。
   */
  [[nodiscard]] inline bool animating_ahead() const noexcept {
    return render_ahead_ && animating();
  }

  bool render_ahead_ = true; // 是否允许在帧回调到达前提交下一帧；取帧超时后暂停，收到帧回调时恢复
};

/**
 * 帧缓冲带透明通道的窗口，没有绘制的地方透出桌面。
 * 桌面合成器按预乘 Alpha 混合交换链的内容，背景默认完全透明。
 */
class TransparentWindow final : public Window {
public:
  /**
   * 创建透明窗口。
   * @param width 初始内容宽度（逻辑像素）
   * @param height 初始内容高度（逻辑像素）
   * @param title 窗口标题
   * @param hints 原生窗口样式
   */
  TransparentWindow(
    std::uint32_t width,
    std::uint32_t height,
    std::string_view title,
    const WindowHints &hints = {}
  ) : Window(width, height, title, transparent_hints(hints)) {
  }

private:
  /**
   * 在原有样式上打开透明帧缓冲。
   * @param hints 调用者给出的样式
   * @return 透明帧缓冲已打开的样式
   */
  [[nodiscard]] static WindowHints transparent_hints(const WindowHints &hints) noexcept {
    auto result = hints;
    result.transparent = true;
    return result;
  }
};

} // namespace yuri::ui

namespace yuri::ui {

constexpr auto kFrameCallbackTimeout =
  std::chrono::milliseconds(200); // 等待合成器回传帧回调的兜底时长
constexpr auto kSwapchainRetryDelay = std::chrono::milliseconds(16); // 取不到帧缓冲时的重试间隔

std::vector<Window *> window_registry; // 尚未释放的窗口，按创建顺序排列

std::span<Window *const> windows() noexcept {
  return window_registry;
}

Window::Window(
  const std::uint32_t width,
  const std::uint32_t height,
  const std::string_view title,
  const WindowHints &hints
) : WindowBase(std::make_unique<Widget>()) {
  create_resources(width, height, title, hints);
  Window::on_resize(width, height);
}

Window::~Window() {
  // 窗口进入析构后不再回调派生类：先断开窗口自己持有的连接，再发出 closed
  events().clear();
  release_window();
}

void Window::create_resources(
  const std::uint32_t width,
  const std::uint32_t height,
  const std::string_view title,
  const WindowHints &hints
) {
  auto *const display = platform::default_display();
  if (display == nullptr) {
    throw std::runtime_error("创建窗口需要平台连接，请先调用 Application::init()");
  }
  background_ = hints.transparent ? colors::transparent : colors::white;
  transparent_ = hints.transparent;
  const platform::WindowDesc desc {
    .title = title,
    .width = width,
    .height = height,
    .hints = hints,
  };
  native_ = display->create_window(desc, *this);
  // 内容缩放的初值取自原生窗口。Wayland 的缩放随后由合成器告知；Win32 在窗口创建时没有缩放事件，
  // 不在这里读取的话，缩放不为 1 的显示器上内容不会随帧缓冲一起放大
  on_scale_changed(native_->scale());
  if (native_->native_handle().kind != platform::NativeWindowHandle::Kind::None) {
    create_swapchain();
  }
  profiling::render_stats->add_window(this, title);
  window_registry.push_back(this);
}

void Window::create_swapchain() {
  const auto [pixel_width, pixel_height] = native_->pixel_size();
  swapchain_ = rhi::default_device().create_swapchain(
    {
      native_->native_handle(),
      pixel_width,
      pixel_height,
      transparent_,
      rhi::PresentMode::Fifo,
    }
  );
}

void Window::show() {
  if (native_ == nullptr || native_->is_visible()) {
    return;
  }
  native_->show();
  // 重新显示后合成器会重新配置窗口，交换链按新的帧缓冲尺寸重建
  swapchain_outdated_ = true;
  frame_pending_ = false;
  profiling::render_stats->set_window_visible(this, true);
  request_redraw();
}

void Window::hide() {
  if (native_ == nullptr || !native_->is_visible()) {
    return;
  }
  reset_mouse_state();
  native_->hide();
  frame_pending_ = false;
  profiling::render_stats->set_window_visible(this, false);
}

void Window::close() {
  // 程序主动关闭不经 on_closing() 否决；由 Application 在事件回调之外释放
  close_requested_ = true;
}

void Window::focus() const {
  if (native_ != nullptr) {
    native_->focus();
  }
}

void Window::begin_move() {
  if (native_ == nullptr) {
    return;
  }
  // 拖动由系统接管，这次按键的松开不会再到达控件，不留下一个没有配对的按下
  reset_mouse_state();
  settle_mouse();
  native_->begin_move(press_serial());
}

void Window::set_title(const std::string_view title) const {
  if (native_ != nullptr) {
    native_->set_title(title);
  }
}

void Window::set_size_limits(const std::uint32_t min_width, const std::uint32_t min_height) const {
  if (native_ != nullptr) {
    native_->set_size_limits(min_width, min_height);
  }
}

void Window::set_content_size(const std::uint32_t width, const std::uint32_t height) const {
  if (native_ != nullptr) {
    native_->set_content_size(width, height);
  }
}

bool Window::is_visible() const noexcept {
  return native_ != nullptr && native_->is_visible();
}

std::uint32_t Window::pixel_width() const noexcept {
  return native_ == nullptr ? 0 : native_->pixel_size().first;
}

std::uint32_t Window::pixel_height() const noexcept {
  return native_ == nullptr ? 0 : native_->pixel_size().second;
}

bool Window::ready_to_render() const noexcept {
  if (native_ == nullptr || !native_->is_ready() || !needs_redraw()) {
    return false;
  }
  const auto now = std::chrono::steady_clock::now();
  if (now < retry_at_) {
    return false;
  }
  // Android 的刷新回调标记下一帧可开始绘制，提前提交会把输入阻塞在交换队列中。
  if (
    animating_ahead()
    && native_->native_handle().kind != platform::NativeWindowHandle::Kind::Android
  ) {
    return true;
  }
  // 合成器迟迟不回传帧回调（窗口被遮挡或最小化）时按兜底间隔绘制，避免永远停在旧画面
  return !frame_pending_ || now - frame_requested_at_ >= kFrameCallbackTimeout;
}

std::optional<std::chrono::milliseconds> Window::wakeup_delay() const noexcept {
  std::optional<std::chrono::steady_clock::time_point> deadline;
  if (!native_ || !native_->is_ready()) {
    return std::nullopt;
  }
  if (std::chrono::steady_clock::now() < retry_at_) {
    deadline = retry_at_;
  } else if (frame_pending_ && needs_redraw()) {
    // 正在等合成器显示上一帧时，最多等到兜底时长
    deadline = frame_requested_at_ + kFrameCallbackTimeout;
  }
  if (!deadline.has_value()) {
    return std::nullopt;
  }
  const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
    *deadline - std::chrono::steady_clock::now()
  );
  return std::max(std::chrono::milliseconds(0), remaining);
}

bool Window::render_frame(const bool pace) {
  const auto frame_started = yuri::profiling::now_microseconds();
  const bool had_layout_work = content().is_layout_dirty();

  // 原生窗口就绪后按当前帧缓冲尺寸创建交换链；窗口表面更换时也会走到这里
  if (native_ == nullptr || !native_->is_ready()) {
    return false;
  }
  const auto [pixel_width, pixel_height] = native_->pixel_size();
  if (pixel_width == 0 || pixel_height == 0) {
    return false;
  }
  if (swapchain_ == nullptr) {
    create_swapchain();
    swapchain_outdated_ = false;
  } else if (
    swapchain_outdated_ || pixel_width != swapchain_->width()
    || pixel_height != swapchain_->height()
  ) {
    swapchain_->recreate(pixel_width, pixel_height);
    swapchain_outdated_ = false;
  }

  auto *const canvas = swapchain_->begin_frame(pace);
  const auto acquired = yuri::profiling::now_microseconds();
  if (canvas == nullptr) {
    if (swapchain_->acquire_timed_out()) {
      if (!pace) {
        // 跟随窗口尚未就绪，保留重绘请求，下一轮继续参与调度。
        request_redraw();
        return false;
      }
      // 合成器迟迟不取走已呈现的帧（例如窗口被完全遮挡）：交换链没有过期，不必重建。
      // 暂停提前提交，回到等帧回调的节奏，合成器再次回传帧回调时恢复
      render_ahead_ = false;
    } else {
      // 交换链暂时取不到帧缓冲（例如窗口正在改变尺寸），稍后重建再试
      swapchain_outdated_ = true;
    }
    retry_at_ = std::chrono::steady_clock::now() + kSwapchainRetryDelay;
    yuri::profiling::render_stats->record_skipped_frame(this);
    return false;
  }

  // 取帧可能等了一个刷新周期：动画按当前时刻重新采样，画面不落后一帧
  yuri::profiling::frame_clock.update();
  const bool animation_frame = animating();
  animation_requested_ = false;
  if (animation_frame) {
    animation_manager->update_for(this);
  }

  content().update_layout();
  arrange_overlays();
  const auto laid_out = yuri::profiling::now_microseconds();

  // 已完成的布局和动画包含在本帧内。悬停回调和绘制中新发起的失效留到下一帧。
  redraw_requested_ = content().is_layout_dirty() || needs_hit_refresh();
  canvas->clear(background_);
  // 控件树和覆盖层使用逻辑像素，缩放不为 1 时整体映射到帧缓冲像素
  canvas->save();
  if (const auto rect = native_->content_rect()) {
    canvas->translate(rect->x, rect->y);
    canvas->clip_rect(Rect::make_wh(rect->width, rect->height));
  }
  if (const float content_scale = scale(); content_scale != 1.f) {
    canvas->scale(content_scale, content_scale);
  }
  content().render(canvas);
  // 绘制和命中共用同一份浮层顺序。
  for (auto *const overlay : overlays()) {
    if (overlay->visible()) {
      overlay->render(canvas);
    }
  }
  canvas->restore();
  const auto rendered = yuri::profiling::now_microseconds();

  // 帧回调随这一次提交生效，上一帧显示后才会回传 FramePresented
  native_->request_frame();
  frame_pending_ = true;
  frame_requested_at_ = std::chrono::steady_clock::now();
  const bool rebuild = swapchain_->end_frame(yuri::profiling::render_stats->monitoring());
  const auto presented = yuri::profiling::now_microseconds();
  swapchain_outdated_ = swapchain_outdated_ || rebuild;

  const yuri::profiling::FrameTiming timing {
    .start_us = frame_started,
    .acquire_us = static_cast<std::uint32_t>(acquired - frame_started),
    .layout_us = static_cast<std::uint32_t>(laid_out - acquired),
    .render_us = static_cast<std::uint32_t>(rendered - laid_out),
    .submit_us = static_cast<std::uint32_t>(presented - rendered),
    .counters = swapchain_->counters(),
    .gpu_ms = swapchain_->take_gpu_frame_ms(),
    .idle = !had_layout_work && !animation_frame,
    .width = pixel_width,
    .height = pixel_height,
  };
  yuri::profiling::render_stats->record_frame(this, timing);
  return rebuild;
}

void Window::release_window() {
  yuri::profiling::render_stats->remove_window(this);
  std::erase(window_registry, this);
  if (native_ == nullptr) {
    return;
  }
  closed.emit();
  reset_mouse_state();
  frame_pending_ = false;
  // 先销毁依赖表面的交换链，再销毁原生窗口
  swapchain_.reset();
  native_.reset();
}

void Window::handle_event(const platform::WindowEvent &event) {
  try {
    // 平台等待输入期间时钟会停留在上一帧，先校准再启动交互动画。
    yuri::profiling::frame_clock.update();
    WindowBase::handle_event(event);
  } catch (const std::exception &error) {
    yuri::error("处理窗口事件失败：{}", error.what());
  } catch (...) {
    yuri::error("处理窗口事件失败：未知异常");
  }
}

void Window::on_resize(const std::uint32_t width, const std::uint32_t height) {
  WindowBase::on_resize(width, height);
  swapchain_outdated_ = true;
  // 尺寸变化后立即重画，不等上一次帧回调，避免合成器拉伸旧画面
  frame_pending_ = false;
  // 零尺寸表示原生表面暂时不可用（例如 Android 进入后台），释放依赖表面资源的交换链
  if (native_ && native_->native_handle().kind == platform::NativeWindowHandle::Kind::None) {
    swapchain_.reset();
  }
}

void Window::on_scale_changed(const float scale) {
  WindowBase::on_scale_changed(scale);
  swapchain_outdated_ = true;
  frame_pending_ = false;
}

void Window::on_close_requested() {
  if (on_closing()) {
    close_requested_ = true;
  }
}

void Window::on_frame_presented() {
  frame_pending_ = false;
  // 合成器又在显示本窗口的帧，动画期间恢复提前提交
  render_ahead_ = true;
}

void Window::apply_cursor(const CursorShape shape) {
  if (native_ != nullptr) {
    native_->set_cursor(shape);
  }
}

void Window::apply_pointer_capture(const bool captured) noexcept {
  if (native_ != nullptr) {
    native_->set_pointer_capture(captured);
  }
}

} // namespace yuri::ui
