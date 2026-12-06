//
// Created by Codex on 2026/8/24.
//

export module yuri.ui.runtime:dispatcher;

import std;
import yuri.glfw.api;

/**
 * UI 线程任务队列。
 *
 * 后台线程只负责投递任务，窗口事件循环负责在 UI 线程执行任务。
 */
class Dispatcher {
public:
  /**
   * 投递一个需要在 UI 线程执行的任务。
   * @tparam F 可调用对象类型
   * @param task 待执行任务
   */
  template <typename F>
    requires std::invocable<F &>
  void post(F &&task) {
    std::lock_guard lock(mutex_);
    tasks_.emplace(std::forward<F>(task));
    glfw::glfwPostEmptyEvent();
  }

  /** 执行当前已经投递的全部 UI 任务。 */
  void processPending();

  /** 当前线程是否为 UI 线程，即创建本调度器并执行 processPending 的线程。 */
  [[nodiscard]] bool on_ui_thread() const noexcept {
    return std::this_thread::get_id() == ui_thread_;
  }

private:
  std::mutex mutex_;                                             // 保护任务队列
  std::queue<std::move_only_function<void()>> tasks_;            // 待执行的 UI 任务
  const std::thread::id ui_thread_ = std::this_thread::get_id(); // UI 线程标识
};

void Dispatcher::processPending() {
  std::queue<std::move_only_function<void()>> pending;
  {
    std::lock_guard lock(mutex_);
    pending.swap(tasks_);
  }

  while (!pending.empty()) {
    auto task = std::move(pending.front());
    pending.pop();
    task();
  }
}

export namespace ui {

Dispatcher dispatcher;

}
