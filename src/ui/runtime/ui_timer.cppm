//
// UI 线程定时器
//

export module yuri.ui.runtime:ui_timer;

import std;

export namespace ui {

/**
 * 在 UI 线程按固定间隔重复执行任务的定时器。
 * 定时器由 Application 的事件循环驱动，不会创建后台线程。
 */
class UiTimer final {
public:
  /**
   * 创建并启动定时器。
   * @param interval 触发间隔，必须大于零
   * @param callback UI 线程回调，不能为空
   */
  UiTimer(std::chrono::milliseconds interval, std::move_only_function<void()> callback);

  /** 停止定时器。 */
  ~UiTimer();

  /** 禁止复制定时器。 */
  UiTimer(const UiTimer &) = delete;

  /** 禁止复制定时器。 */
  UiTimer &operator=(const UiTimer &) = delete;

  /** 启动或重新开始计时。 */
  void start();

  /** 停止后续触发。 */
  void stop();

  /** 定时器是否正在运行。 */
  [[nodiscard]] bool running() const noexcept {
    return active_;
  }

private:
  friend class UiTimerRegistry;

  std::chrono::milliseconds interval_;         // 触发间隔
  std::chrono::steady_clock::time_point next_; // 下次触发时间
  std::move_only_function<void()> callback_;   // UI 线程回调
  bool active_ = false;                        // 是否正在运行
};

/**
 * 触发所有到期定时器，并返回距离下一个定时器到期的秒数。
 * @return 距离下一个定时器的秒数；没有定时器时返回 -1
 */
double tick_timers();

/**
 * 获取距离下一个定时器到期的秒数，不触发定时器。
 * @return 距离下一个定时器的秒数；没有定时器时返回 -1
 */
double next_timer_delay();

} // namespace ui

namespace ui {

/** UI 定时器注册表，只在 UI 线程访问。 */
class UiTimerRegistry {
public:
  /**
   * 注册定时器。
   * @param timer 定时器
   */
  void add(UiTimer *timer) {
    if (!std::ranges::contains(timers_, timer)) {
      timers_.push_back(timer);
    }
  }

  /**
   * 注销定时器。
   * @param timer 定时器
   */
  void remove(UiTimer *timer) {
    std::erase(timers_, timer);
  }

  /**
   * 判断定时器是否仍然注册。
   * @param timer 定时器
   * @return 是否仍注册
   */
  [[nodiscard]] bool contains(const UiTimer *timer) const {
    return std::ranges::contains(timers_, timer);
  }

  /** 触发所有到期定时器。 */
  void tick() const {
    const auto now = std::chrono::steady_clock::now();
    std::vector<UiTimer *> due;
    due.reserve(timers_.size());
    for (auto *const timer : timers_) {
      if (timer->active_ && timer->next_ <= now) {
        due.push_back(timer);
      }
    }

    for (auto *const timer : due) {
      // 回调可能停止或销毁其他定时器，调用前重新确认注册状态。
      if (!contains(timer)) {
        continue;
      }
      timer->next_ = now + timer->interval_;
      if (timer->callback_) {
        timer->callback_();
      }
    }
  }

  /** 获取距离下一个定时器到期的秒数。 */
  [[nodiscard]] double delay() const {
    if (timers_.empty()) {
      return -1.0;
    }

    const auto now = std::chrono::steady_clock::now();
    auto next = std::chrono::steady_clock::time_point::max();
    for (const auto *const timer : timers_) {
      if (timer->active_ && timer->next_ < next) {
        next = timer->next_;
      }
    }
    if (next == std::chrono::steady_clock::time_point::max()) {
      return -1.0;
    }
    return std::max(0.0, std::chrono::duration<double>(next - now).count());
  }

private:
  std::vector<UiTimer *> timers_; // 已注册的定时器
};

/** 获取全局 UI 定时器注册表。 */
UiTimerRegistry &timer_registry() {
  static UiTimerRegistry registry; // 全局注册表
  return registry;
}

UiTimer::UiTimer(
  const std::chrono::milliseconds interval,
  std::move_only_function<void()> callback
) : interval_(std::max(interval, std::chrono::milliseconds(1))), callback_(std::move(callback)) {
  start();
}

UiTimer::~UiTimer() {
  stop();
}

void UiTimer::start() {
  const auto now = std::chrono::steady_clock::now();
  next_ = now + interval_;
  active_ = true;
  timer_registry().add(this);
}

void UiTimer::stop() {
  active_ = false;
  timer_registry().remove(this);
}

double tick_timers() {
  timer_registry().tick();
  return timer_registry().delay();
}

double next_timer_delay() {
  return timer_registry().delay();
}

} // namespace ui
