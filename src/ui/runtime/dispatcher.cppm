//
// UI 线程任务队列。
// 后台线程只负责投递任务，窗口事件循环负责在 UI 线程执行任务。
// 投递会唤醒事件循环；本模块不依赖任何平台，事件循环通过 set_wake() 登记唤醒方式。
//
export module yuri.ui.runtime:dispatcher;

import std;
import yuri.platform;

export namespace yuri::ui {

using platform::WakeTarget; // 被唤醒的事件循环，由平台连接实现

/**
 * UI 线程任务调度器。
 * post() 投递的任务在下一轮事件循环执行，post_delayed() 投递的任务到期后才执行。
 * 两个方法都可以在任意线程调用；事件循环需要用 next_deadline() 安排唤醒。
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
   * 投递一个延迟执行的任务，到期后与普通任务一样在 UI 线程执行。
   * @tparam F 可调用对象类型
   * @param delay 延迟时间
   * @param task 待执行任务
   */
  template <typename F>
    requires std::invocable<F &>
  void post_delayed(const std::chrono::milliseconds delay, F &&task) {
    {
      const std::lock_guard lock(mutex_);
      delayed_.emplace_back(Delayed { now() + delay, std::forward<F>(task) });
      std::push_heap(delayed_.begin(), delayed_.end(), kLater);
    }
    // 事件循环按 next_deadline() 安排唤醒，延迟任务不需要立即唤醒它
  }

  /**
   * 登记投递任务时要唤醒的事件循环。
   * @param target 被唤醒的事件循环，空指针表示投递任务不再唤醒任何人
   */
  void set_wake(WakeTarget *target) noexcept {
    target_.store(target, std::memory_order_release);
  }

  /** 当前线程是否为 UI 线程，即创建本调度器并执行 process_pending() 的线程。 */
  [[nodiscard]] bool on_ui_thread() const noexcept {
    return std::this_thread::get_id() == ui_thread_;
  }

  /**
   * 执行已投递的全部任务和已到期的延迟任务。
   * 任务在执行期间新投递的任务留到下一次调用。
   * @return 是否执行了任务
   */
  bool process_pending();

  /**
   * 最早的延迟任务的到期时刻，事件循环据此安排最长等待时间。
   * @return 到期时刻，没有延迟任务时为空
   */
  [[nodiscard]] std::optional<std::chrono::steady_clock::time_point> next_deadline() const;

private:
  /** 延迟任务。 */
  struct Delayed {
    std::chrono::steady_clock::time_point due; // 到期时刻
    std::move_only_function<void()> task;      // 到期后执行的任务
  };

  /** 最小堆的比较：到期早的排在堆顶。 */
  static constexpr auto kLater = [](const Delayed &left, const Delayed &right) noexcept {
    return left.due > right.due;
  };

  /** 取当前时刻。 */
  [[nodiscard]] static std::chrono::steady_clock::time_point now() noexcept {
    return std::chrono::steady_clock::now();
  }

  /** 唤醒事件循环。 */
  void notify() noexcept {
    if (auto *const target = target_.load(std::memory_order_acquire)) target->wake();
  }

  mutable std::mutex mutex_;                          // 保护任务队列
  std::queue<std::move_only_function<void()>> tasks_; // 待执行的 UI 任务
  std::vector<Delayed> delayed_;                      // 延迟任务，堆顶在 front()，是到期最早的一个
  std::atomic<WakeTarget *> target_ { nullptr };      // 投递任务时唤醒的事件循环，空指针表示不唤醒
  const std::thread::id ui_thread_ = std::this_thread::get_id(); // UI 线程标识
};

bool Dispatcher::process_pending() {
  std::queue<std::move_only_function<void()>> immediate;
  std::vector<std::move_only_function<void()>> due;
  {
    const std::lock_guard lock(mutex_);
    immediate.swap(tasks_);
    // 到期判断放在锁内：任务里可能再次投递延迟任务
    const auto current = now();
    while (!delayed_.empty() && delayed_.front().due <= current) {
      std::pop_heap(delayed_.begin(), delayed_.end(), kLater);
      due.push_back(std::move(delayed_.back().task));
      delayed_.pop_back();
    }
  }

  const bool handled = !immediate.empty() || !due.empty();
  while (!immediate.empty()) {
    auto task = std::move(immediate.front());
    immediate.pop();
    task();
  }
  for (auto &task : due) {
    task();
  }
  return handled;
}

std::optional<std::chrono::steady_clock::time_point> Dispatcher::next_deadline() const {
  const std::lock_guard lock(mutex_);
  if (delayed_.empty()) return std::nullopt;
  return delayed_.front().due;
}

/** 全局任务调度器，任务在事件循环线程执行。 */
Dispatcher dispatcher;

} // namespace yuri::ui
