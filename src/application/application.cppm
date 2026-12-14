//
// 应用事件循环：处理平台事件与 UI 任务，推进动画，并只为请求了重绘的窗口绘制帧。
// 空闲时阻塞在平台连接上，不占用处理器；UI 任务从其他线程投递时由调度器唤醒。
// 窗口自己向模块登记，Application 只负责驱动事件循环，控件和窗口不依赖它。
//
export module yuri.application;

import std;
import yuri.core;
import yuri.ui;
import yuri.ui.animation;
import yuri.ui.runtime;
import yuri.profiling;
import yuri.platform;
#ifdef __linux__
import yuri.platform.wayland;
#elifdef _WIN32
import yuri.platform.win32;
#endif

using namespace yuri::profiling;

namespace yuri {

/**
 * 创建当前平台的事件循环后端。
 * @return 平台连接
 * @throws std::runtime_error 当前平台没有后端，或无法连接显示服务
 */
std::unique_ptr<platform::Display> create_display_backend() {
#ifdef __linux__
  return platform::wayland::connect();
#elifdef _WIN32
  return platform::win32::connect();
#else
  throw std::runtime_error("当前平台没有可用的窗口系统后端");
#endif
}

export class Application final {
public:
  /**
   * 连接平台显示服务，并让 UI 任务能够唤醒事件循环。
   * 必须在创建窗口之前、在运行事件循环的线程上调用。
   * @throws std::runtime_error 无法连接显示服务
   */
  static void init();

  /**
   * 运行事件循环，直到全部窗口关闭或调用 quit()。
   * 必须在调用 init() 的线程上执行。
   */
  static void exec();

  /**
   * 全局单例
   * @return 应用实例
   */
  static Application *instance();

  /** 请求事件循环退出。 */
  static void quit();

  /** 获取平台连接；init() 之前为空。 */
  [[nodiscard]] platform::Display *display() const noexcept {
    return display_.get();
  }

private:
  Application() = default;
  Application(const Application &) = delete;
  Application &operator=(const Application &) = delete;

  /** 处理事件并按需绘制各窗口，直到全部窗口关闭或请求退出。 */
  void run() const;

  /**
   * 计算下一次必须唤醒事件循环的最长等待时间。
   * @return 等待时间，没有延迟任务和待绘制窗口时为空
   */
  [[nodiscard]] static std::optional<std::chrono::milliseconds> next_wakeup() noexcept;

  std::unique_ptr<platform::Display> display_; // 平台连接
  bool quit_requested_ = false;                // 是否请求退出事件循环
};

Application *Application::instance() {
  static auto instance = new Application();
  return instance;
}

void Application::init() {
  auto *const app = instance();
  if (app->display_ != nullptr) {
    return;
  }
  app->display_ = create_display_backend();
  platform::set_default_display(app->display_.get());
  // UI 任务可能来自任何线程，投递后要能唤醒阻塞中的事件循环
  ui::dispatcher.set_wake(app->display_.get());
}

void Application::exec() {
  instance()->run();
}

void Application::quit() {
  auto *const app = instance();
  app->quit_requested_ = true;
  if (app->display_ != nullptr) {
    app->display_->wake();
  }
}

std::optional<std::chrono::milliseconds> Application::next_wakeup() noexcept {
  // 延迟任务和等待帧回调的窗口都可能要求在某个时刻前醒来，取其中最早的一个
  std::optional<std::chrono::milliseconds> delay;
  for (const auto *const window : ui::windows()) {
    if (const auto wake = window->wakeup_delay(); wake.has_value() && (!delay || *wake < *delay)) {
      delay = *wake;
    }
  }
  return delay;
}

void Application::run() const {
  auto &display = *display_;
  while (!quit_requested_) {
    if (!display.is_alive()) break; // 显示服务断开后继续等待没有意义
    render_stats->begin_loop();

    // 更新时钟并处理 UI 任务
    frame_clock.update();
    ui::dispatcher.process_pending();

    // 释放已关闭的窗口；释放会改动窗口列表，所以先收集再处理
    std::vector<ui::Window *> closing;
    for (auto *const window : ui::windows()) {
      if (window->should_close()) {
        closing.push_back(window);
      }
    }

    for (auto *const window : closing) {
      window->release_window();
    }

    // 仓库为空则全部关闭
    if (ui::windows().empty()) {
      break;
    }

    // 动画每推进一帧就向它的宿主窗口请求重绘
    render_stats->set_animating(animation_manager->update());

    const bool events = display.poll();

    // 只绘制请求了新帧的窗口；零星重绘等合成器显示上一帧，动画期间紧接着提交下一帧
    bool frame_drawn = false;
    for (auto *const window : ui::windows()) {
      if (window->ready_to_render()) {
        window->render_frame();
        frame_drawn = true;
      }
    }
    render_stats->end_loop(frame_drawn);

    // 还有事件没处理完，或动画还在推进且有窗口紧接着要画下一帧（由交换链的队列限速）时继续轮询；
    // 否则等到下一个事件、唤醒或超时
    const bool animating_frame =
      render_stats->animating() && std::ranges::any_of(ui::windows(), [](const ui::Window *window) {
        return window->ready_to_render();
      });
    if (!events && !animating_frame) {
      display.wait(next_wakeup());
    }
  }

  // 收尾：执行剩余任务，包括延迟删除的控件
  while (ui::dispatcher.process_pending()) {}
}

} // namespace yuri
