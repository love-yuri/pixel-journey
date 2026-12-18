//
// UI 线程任务队列。
// 后台线程只负责投递任务，窗口事件循环负责在 UI 线程执行任务。
// 投递会唤醒事件循环；本模块不依赖任何平台，事件循环通过 set_wake() 登记唤醒方式。
//
export module yuri.ui.runtime:dispatcher;

import std;
export import yuri.compat;
import yuri.platform;

export namespace yuri::ui {

using platform::WakeTarget; // 被唤醒的事件循环，由平台连接实现

/**
 * UI 线程任务调度器。
 * post() 投递的任务在下一轮事件循环执行，可以在任意线程调用，投递后唤醒事件循环。
 */
class Dispatcher {
public:
  /**
   * 投递一个需要在 UI 线程执行的任务，并唤醒事件循环。
   * @tparam F 可调用对象类型
   * @param task 待执行任务
   */
  template <typename F>
    requires std::invocable<F &>
  void post(F &&task) {
    {
      const std::lock_guard lock(mutex_);
      tasks_.emplace(std::forward<F>(task));
    }
    notify();
  }

  /**
   * 登记投递任务时要唤醒的事件循环。
   * @param target 被唤醒的事件循环，空指针表示投递任务不再唤醒任何人
   */
  void set_wake(WakeTarget *target) noexcept {
#ifdef __ANDROID__
    const std::lock_guard lock(mutex_);
    if (target != nullptr) {
      ui_thread_.store(std::this_thread::get_id());
    }
#endif
    target_.store(target, std::memory_order_release);
  }

  /** 当前线程是否为 UI 线程，即登记后执行 process_pending() 的线程。 */
  [[nodiscard]] bool on_ui_thread() const noexcept {
    return std::this_thread::get_id() == ui_thread_;
  }

  /**
   * 执行已投递的全部任务。
   * 任务在执行期间新投递的任务留到下一次调用。
   * @return 是否执行了任务
   */
  bool process_pending();

private:
  /** 唤醒事件循环。 */
  void notify() const noexcept {
#ifdef __ANDROID__
    // 与取消登记共用锁，避免 Activity 销毁时后台线程唤醒已释放的平台连接。
    const std::lock_guard lock(mutex_);
#endif
    if (auto *const target = target_.load(std::memory_order_acquire)) {
      target->wake();
    }
  }

  mutable std::mutex mutex_;                          // 保护任务队列
  std::queue<std::move_only_function<void()>> tasks_; // 待执行的 UI 任务
  std::atomic<WakeTarget *> target_ { nullptr };      // 投递任务时唤醒的事件循环，空指针表示不唤醒
#ifdef __ANDROID__
  std::atomic<std::thread::id> ui_thread_ { std::this_thread::get_id() }; // UI 线程标识
#else
  const std::thread::id ui_thread_ = std::this_thread::get_id(); // UI 线程标识
#endif
};

bool Dispatcher::process_pending() {
  std::queue<std::move_only_function<void()>> immediate;
  {
    const std::lock_guard lock(mutex_);
    immediate.swap(tasks_);
  }

  auto handled = false;
  while (!immediate.empty()) {
    handled = true;
    auto task = std::move(immediate.front());
    immediate.pop();
    task();
  }

  return handled;
}

/** 全局任务调度器，任务在事件循环线程执行。 */
Dispatcher dispatcher;

} // namespace yuri::ui
