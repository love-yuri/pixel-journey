//
// Created by love-yuri on 2026/11/30.
//

export module yuri.application;

import std;
import yuri.glfw.api;
import yuri.glfw;
import yuri.core;
import yuri.ui.animation;
import yuri.ui.runtime;

using namespace glfw;

constexpr double kSwapchainRetryDelay = 1.0 / 60.0; // 交换链暂不可用时的重试间隔，单位为秒

export class Application final: public AppHost {
public:
  /**
   * 初始化app
   */
  static void init();

  /**
   * 处理事件循环
   */
  static void exec();

  /**
   * 全局单例
   */
  static Application * instance();

  /**
   * 在 UI 线程注册窗口，窗口对象必须存活至注销或事件循环退出。
   * @param window 由调用方持有的窗口。
   */
  void add(Window *window);

  /**
   * 注册窗口
   */
  void register_window(void *window) override;

private:
  Application() = default;
  Application(const Application &) = delete;
  Application &operator=(const Application &) = delete;

  /**
   * 处理事件并逐帧绘制各窗口，直到所有窗口关闭。
   */
  void run();

  std::vector<Window *> windows_; // 已注册的窗口
};


Application *Application::instance() {
  static auto instance = new Application();
  return instance;
}

void Application::add(Window *window) {
  if (window && !std::ranges::contains(windows_, window)) {
    windows_.push_back(window);
    glfwPostEmptyEvent();
  }
}

void Application::register_window(void *window) {
  windows_.push_back(static_cast<Window *>(window));
}

void Application::init() {
  const auto instance = Application::instance();
  injector.add_singleton<AppHost>(instance);
}

void Application::exec() {
  instance()->run();
}

void Application::run() {
  while (!windows_.empty()) {
    profiling::render_stats->begin_loop();

    // 更新时钟并处理ui任务
    profiling::frame_clock.update();
    ui::dispatcher.processPending();
    ui::tick_timers();

    // 检查是否有需要关闭
    std::erase_if(windows_, [] (Window *window) {
      if (!window->should_close()) {
        return false;
      }
      window->release_window();
      return true;
    });

    if (windows_.empty()) {
      break;
    }

    // 更新动画
    const bool animating = animation_manager->update();
    profiling::render_stats->set_animating(animating);

    // 只绘制需要新帧的窗口，避免监控窗口唤醒时重绘全部窗口
    bool frame_drawn = false;
    for (auto* window : windows_) {
      if (window->visible() && (animating || window->needs_redraw())) {
        window->draw_frame();
        frame_drawn = true;
      }
    }
    profiling::render_stats->end_loop(frame_drawn);

    // 动画或剩余脏窗口需要连续绘制
    const bool pending_frame =
      animating || std::ranges::any_of(windows_, [] (const Window *window) {
        return window->visible() && window->needs_redraw();
      });
    if (pending_frame) {
      glfwPollEvents();
      continue;
    }

    // 按最近的 UI 定时器安排等待，没有定时器时保持事件驱动
    const double timer_delay = ui::next_timer_delay();
    if (timer_delay == 0.0) {
      glfwPollEvents();
    } else if (timer_delay > 0.0) {
      glfwWaitEventsTimeout(timer_delay);
    } else {
      glfwWaitEvents();
    }
  }
}
