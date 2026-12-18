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
#ifdef __ANDROID__
import yuri.platform.android;
#elifdef __linux__
import yuri.platform.wayland;
#elifdef _WIN32
import yuri.platform.win32;
#endif

using namespace yuri::profiling;

namespace yuri {

/** 应用启动选项，平台不支持的选项会被忽略。 */
export struct ApplicationOptions {
  bool hide_status_bar = false; // 是否隐藏系统状态栏
};

/**
 * 创建当前平台的事件循环后端。
 * @param options 应用启动选项
 * @return 平台连接
 * @throws std::runtime_error 当前平台没有后端，或无法连接显示服务
 */
std::unique_ptr<platform::Display>
create_display_backend([[maybe_unused]] const ApplicationOptions &options) {
#ifdef __ANDROID__
  return platform::android::connect(options.hide_status_bar);
#elifdef __linux__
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
   * @param options 应用启动选项
   * @throws std::runtime_error 无法连接显示服务
   */
  static void init(const ApplicationOptions &options = {});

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

  /**
   * 窗口销毁后，桌面端等待后台任务退出，Android 释放平台连接供 Activity 重建。
   */
  static void shutdown();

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

void Application::init(const ApplicationOptions &options) {
  auto *const app = instance();
  if (app->display_ != nullptr) {
    return;
  }
  frame_clock.update();
  app->display_ = create_display_backend(options);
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

void Application::shutdown() {
#ifdef __ANDROID__
  auto *const app = instance();
  ui::dispatcher.set_wake(nullptr);
  platform::set_default_display(nullptr);
  app->display_.reset();
  app->quit_requested_ = false;
#else
  thread_manager->shutdown();
#endif
}

std::optional<std::chrono::milliseconds> Application::next_wakeup() noexcept {
  std::optional<std::chrono::milliseconds> delay;
  // 无宿主的数值动画没有可限速的交换链，保留定时唤醒，避免事件循环空转。
  if (animation_manager->has_animations(nullptr)) {
    delay = std::chrono::milliseconds(8);
  }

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

    const bool events = display.poll();
    animation_manager->update_for(nullptr);

    // 每个窗口拿到帧缓冲后才采样自己的动画。优先让有动画的窗口负责本轮垂直同步。
    ui::Window *pacer = nullptr;
    for (auto *const window : ui::windows()) {
      if (!window->ready_to_render()) continue;
      if (pacer == nullptr) pacer = window;
      if (window->animating()) {
        pacer = window;
        break;
      }
    }

    render_stats->set_animating(pacer && pacer->animating());
    if (pacer != nullptr) {
      // 先让动画窗口取得本轮的帧额度，再提交同一轮就绪的其他窗口。
      pacer->render_frame();
      for (auto *const window : ui::windows()) {
        if (window != pacer && window->ready_to_render()) {
          window->render_frame(false);
        }
      }
    }
    render_stats->end_loop(pacer != nullptr);

    // 分发输入、布局或绘制中新启动的动画也能立即进入下一轮。
    if (!events && !quit_requested_ && !std::ranges::any_of(ui::windows(), [](const auto *window) {
          return window->should_close() || window->ready_to_render();
        })) {
      display.wait(next_wakeup());
    }
  }

  // 收尾：执行剩余任务，包括延迟删除的控件
  while (ui::dispatcher.process_pending()) {}
}

} // namespace yuri
