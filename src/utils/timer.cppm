//
// Created by love-yuri on 2026/7/24.
//

export module yuri.utils:timer;

import std;
import yuri.compat;
import :thread_pool;
import yuri.log;

using namespace std::chrono;

namespace yuri::timer {

// 周期任务会被多次触发，函数对象由任务队列和线程池共享
using TimerFunction = std::shared_ptr<std::move_only_function<void()>>;

struct TimerNode {
  std::uint32_t id;         // 节点 ID
  std::uint64_t ready_time; // 基于系统启动时间的就绪时间
  std::uint64_t interval;   // 重复执行间隔，为 0 时只执行一次
  TimerFunction function;   // 待执行函数

  /**
   * 创建定时任务节点。
   *
   * @param node_id 节点 ID。
   * @param node_ready_time 节点就绪时间。
   * @param node_interval 重复执行间隔，为 0 时只执行一次。
   * @param node_function 待执行函数。
   */
  TimerNode(
    std::uint32_t node_id,
    std::uint64_t node_ready_time,
    std::uint64_t node_interval,
    TimerFunction node_function
  );

  /**
   * 按就绪时间和节点 ID 比较任务节点。
   *
   * @param node 待比较的任务节点。
   * @return 当前节点与目标节点的顺序关系。
   */
  [[nodiscard]] std::strong_ordering operator<=>(const TimerNode &node) const noexcept;
};

class Timer {
public:
  /** 创建定时器并启动任务线程。 */
  Timer();

  /** 停止任务线程并等待线程退出。 */
  virtual ~Timer();

  /**
   * 添加延迟执行任务。
   *
   * @tparam Fun 可调用对象类型。
   * @tparam Args 调用参数类型。
   * @param timeout_ms 延迟时间，单位为毫秒。
   * @param function 待执行的可调用对象。
   * @param args 传递给可调用对象的参数。
   * @return 任务 ID，可用于 cancel() 取消尚未执行的任务。
   */
  template <typename Fun, typename... Args>
    requires std::invocable<Fun, Args...>
  std::uint32_t timeout(std::uint64_t timeout_ms, Fun &&function, Args &&...args);

  /**
   * 添加周期执行任务。
   *
   * 首次在 interval_ms 毫秒后触发，之后按固定间隔重复执行，直到被取消。
   *
   * 任务丢给线程池执行，上一次执行未结束时新的触发仍会提交。
   *
   * @tparam Fun 可调用对象类型。
   * @tparam Args 调用参数类型。
   * @param interval_ms 重复执行间隔，单位为毫秒，必须大于零。
   * @param function 待执行的可调用对象。
   * @param args 传递给可调用对象的参数。
   * @return 任务 ID，可用于 cancel() 取消任务。
   */
  template <typename Fun, typename... Args>
    requires std::invocable<Fun, Args...>
  std::uint32_t interval(std::uint64_t interval_ms, Fun &&function, Args &&...args);

  /**
   * 取消尚未执行的任务。
   *
   * 周期任务取消后不再触发，已提交到线程池的触发仍会执行。
   *
   * @param id 任务 ID。
   * @return 是否取消成功，任务不存在或已提交到线程池时返回 false。
   */
  bool cancel(std::uint32_t id);

private:
  std::set<TimerNode> tasks_;         // 任务列表
  std::mutex mutex_;                  // 任务锁
  std::condition_variable cv_;        // 任务状态通知
  std::atomic_bool is_running = true; // 是否正在运行
  std::atomic_uint32_t id_ = 0;       // 下一个任务 ID
  std::thread thread_;                // 核心执行线程

  /**
   * 添加定时任务。
   *
   * @tparam Fun 可调用对象类型。
   * @tparam Args 调用参数类型。
   * @param delay_ms 首次执行前的延迟时间，单位为毫秒。
   * @param interval_ms 重复执行间隔，单位为毫秒，为 0 时只执行一次。
   * @param function 待执行的可调用对象。
   * @param args 传递给可调用对象的参数。
   * @return 任务 ID。
   */
  template <typename Fun, typename... Args>
    requires std::invocable<Fun, Args...>
  std::uint32_t
  add_task(std::uint64_t delay_ms, std::uint64_t interval_ms, Fun &&function, Args &&...args);

  /** 持续提取并执行到期任务。 */
  void core_task();
};

TimerNode::TimerNode(
  const std::uint32_t node_id,
  const std::uint64_t node_ready_time,
  const std::uint64_t node_interval,
  TimerFunction node_function
) :
  id(node_id), ready_time(node_ready_time), interval(node_interval),
  function(std::move(node_function)) {
}

std::strong_ordering TimerNode::operator<=>(const TimerNode &node) const noexcept {
  if (const auto result = ready_time <=> node.ready_time; result != 0) {
    return result;
  }
  return id <=> node.id;
}

Timer::Timer() : thread_(&Timer::core_task, this) {
}

Timer::~Timer() {
  is_running = false;
  cv_.notify_one();
  if (thread_.joinable()) {
    thread_.join();
  }
}

template <typename Fun, typename... Args>
  requires std::invocable<Fun, Args...>
std::uint32_t Timer::timeout(const std::uint64_t timeout_ms, Fun &&function, Args &&...args) {
  return add_task(timeout_ms, 0, std::forward<Fun>(function), std::forward<Args>(args)...);
}

template <typename Fun, typename... Args>
  requires std::invocable<Fun, Args...>
std::uint32_t Timer::interval(const std::uint64_t interval_ms, Fun &&function, Args &&...args) {
  // 间隔为 0 会被当成一次性任务，至少按 1 毫秒重复
  const auto period = std::max(interval_ms, std::uint64_t { 1 });
  return add_task(period, period, std::forward<Fun>(function), std::forward<Args>(args)...);
}

bool Timer::cancel(const std::uint32_t id) {
  std::lock_guard lock(mutex_);
  const auto removed = std::erase_if(tasks_, [id](const TimerNode &node) {
    return node.id == id;
  });
  return removed > 0;
}

template <typename Fun, typename... Args>
  requires std::invocable<Fun, Args...>
std::uint32_t Timer::add_task(
  const std::uint64_t delay_ms,
  const std::uint64_t interval_ms,
  Fun &&function,
  Args &&...args
) {
  const auto id = id_++;
  {
    const auto current_time =
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    auto node_function = std::make_shared<std::move_only_function<void()>>(
      [callable = std::forward<Fun>(function), ... arguments = std::forward<Args>(args)] mutable {
        std::invoke(callable, arguments...);
      }
    );
    TimerNode node { id, current_time + delay_ms, interval_ms, std::move(node_function) };
    std::lock_guard lock(mutex_);
    tasks_.insert(std::move(node));
  }
  cv_.notify_one();
  return id;
}

void Timer::core_task() {
  while (true) {
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [this] {
      return !is_running || !tasks_.empty();
    });

    if (!is_running) {
      return;
    }

    const auto begin = tasks_.begin();
    const auto current_time =
      duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    if (begin->ready_time <= current_time) {
      auto node_handle = tasks_.extract(begin);
      auto &node = node_handle.value();
      TimerFunction function;
      if (node.interval > 0) {
        // 周期任务按固定间隔重新入队，函数对象仍由任务队列持有
        node.ready_time += node.interval;
        // 落后超过一个间隔时以当前时间对齐，避免集中补发错过的触发
        if (node.ready_time <= current_time) {
          node.ready_time = current_time + node.interval;
        }
        function = node.function;
        tasks_.insert(std::move(node_handle));
      } else {
        function = std::move(node.function);
      }
      lock.unlock();
      // 直接丢给线程池 本代码不处理堆积情况
      thread_manager->post([function = std::move(function)] {
        (*function)();
      });
    } else {
      cv_.wait_for(lock, milliseconds(begin->ready_time - current_time));
    }
  }
}

// 全局默认对象
Timer *instance() {
  static auto timer = Timer();
  return &timer;
};

Timer *default_timer = instance();

} // namespace yuri::timer

export namespace yuri::timer {

/**
 * 添加延迟执行任务。
 *
 * @tparam Fun 可调用对象类型。
 * @tparam Args 调用参数类型。
 * @param timeout_ms 延迟时间，单位为毫秒。
 * @param function 待执行的可调用对象。
 * @param args 传递给可调用对象的参数。
 * @return 任务 ID，可用于 cancel() 取消尚未执行的任务。
 */
template <typename Fun, typename... Args>
  requires std::invocable<Fun, Args...>
std::uint32_t timeout(const std::uint64_t timeout_ms, Fun &&function, Args &&...args) {
  return default_timer->timeout(
    timeout_ms, std::forward<Fun>(function), std::forward<Args>(args)...
  );
}

/**
 * 添加周期执行任务。
 *
 * 首次在 interval_ms 毫秒后触发，之后按固定间隔重复执行，直到被取消。
 *
 * 任务丢给线程池执行，上一次执行未结束时新的触发仍会提交。
 *
 * @tparam Fun 可调用对象类型。
 * @tparam Args 调用参数类型。
 * @param interval_ms 重复执行间隔，单位为毫秒，必须大于零。
 * @param function 待执行的可调用对象。
 * @param args 传递给可调用对象的参数。
 * @return 任务 ID，可用于 cancel() 取消任务。
 */
template <typename Fun, typename... Args>
  requires std::invocable<Fun, Args...>
std::uint32_t interval(const std::uint64_t interval_ms, Fun &&function, Args &&...args) {
  return default_timer->interval(
    interval_ms, std::forward<Fun>(function), std::forward<Args>(args)...
  );
}

/**
 * 取消尚未执行的任务。
 *
 * 周期任务取消后不再触发，已提交到线程池的触发仍会执行。
 *
 * @param id 任务 ID。
 * @return 是否取消成功，任务不存在或已提交到线程池时返回 false。
 */
inline bool cancel(const std::uint32_t id) {
  return default_timer->cancel(id);
}

} // namespace yuri::timer
