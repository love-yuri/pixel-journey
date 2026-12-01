//
// Created by love-yuri on 2026/11/30.
//

export module yuri.glfw:application;

import :window;
import std;
import yuri.glfw.api;
import yuri.core;
import yuri.ui;

constexpr double kSwapchainRetryDelay = 1.0 / 60.0; // 交换链暂不可用时的重试间隔，单位为秒

export namespace glfw {

class Application final {
public:
  /** 创建应用事件循环。 */
  Application() = default;

  /** 禁止复制事件循环。 */
  Application(const Application &) = delete;

  /** 禁止复制窗口注册关系。 */
  Application &operator=(const Application &) = delete;

  /**
   * 在 UI 线程注册窗口，窗口对象必须存活至注销或事件循环退出。
   * @param window 由调用方持有的窗口。
   */
  void add(Window *window);

  /** 处理事件并逐帧绘制各窗口，直到所有窗口关闭。 */
  void run();

private:
  std::vector<Window *> windows_; // 已注册的窗口
};

void Application::add(Window *window) {
  if (window && !std::ranges::contains(windows_, window)) {
    windows_.push_back(window);
    glfwPostEmptyEvent();
  }
}

void Application::run() {
  while (!windows_.empty()) {
    // 更新时钟并处理ui任务
    profiling::frame_clock.update();
    ui::dispatcher.processPending();

    // 检查是否有需要关闭
    std::erase_if(windows_, [] (Window *window) {
      if (!window->should_close()) {
        return false;
      }
      window->release_window();
      return true;
    });

    // 更新动画
    const bool animating = animation_manager->update();

    // 绘制窗口帧
    for (auto* window : windows_) {
      if (window->visible()) {
        window->draw_frame();
      }
    }

    // 等待事件除非加载动画
    if (animating) {
      glfwPollEvents();
    } else {
      glfwWaitEvents();
    }
  }
}

} // namespace glfw
