export module yuri.ui.runtime:task;

import std;
import :async_lifetime;
import :dispatcher;
import yuri.utils;
import yuri.log;

namespace yuri::ui::runtime::detail {

/** 有返回值的协程通过 co_return 移交结果。 */
template <typename T>
struct TaskResult {
  std::promise<T> output; // 完成通知与结果

  /**
   * 保存协程结果。
   * @param value 返回值
   */
  void return_value(T value) {
    output.set_value(std::move(value));
  }
};

/** 无返回值的协程只通知完成。 */
template <>
struct TaskResult<void> {
  std::promise<void> output; // 完成通知

  /** 正常结束。 */
  void return_void() {
    output.set_value();
  }
};

} // namespace yuri::ui::runtime::detail

export namespace yuri::ui::runtime {

/** 控件成员协程的公共协议，帧只保存弱引用。 */
struct TaskPromise {
  std::weak_ptr<bool> lifetime; // 不延长控件生命周期

  /**
   * 创建协程时绑定隐式对象参数。
   * @param owner 发起协程的控件
   */
  template <typename... Args>
  explicit TaskPromise(const AsyncLifetime &owner, Args &&...) : lifetime(owner.lifetime_) {
  }

  /** 外部异步操作可在等待期间检查控件存活状态。 */
  bool stop_requested() const noexcept {
    return lifetime.expired();
  }

  /**
   * 接收外部异步操作交回的挂起帧，在工作线程继续执行。
   * @param handle 当前协程
   */
  template <typename Promise>
  void schedule_resume(std::coroutine_handle<Promise> handle) const noexcept;

  /** 在调用线程立即执行。 */
  std::suspend_never initial_suspend() const noexcept {
    return {};
  }

  /** 执行结束后由协程自动释放帧。 */
  std::suspend_never final_suspend() const noexcept {
    return {};
  }
};

/** 需要返回值或等待完成时使用，控件销毁导致的取消通过 broken_promise 报告。 */
template <typename T = void>
struct Task {
  std::future<T> result; // 独立于协程帧的执行结果

  struct promise_type : TaskPromise, detail::TaskResult<T> {
    using TaskPromise::TaskPromise;

    /** 返回结果句柄。 */
    Task get_return_object() {
      return { this->output.get_future() };
    }

    /** 将未捕获的异常传给结果接收方。 */
    void unhandled_exception() {
      this->output.set_exception(std::current_exception());
    }
  };
};

/** 无需等待结果的控件协程，不分配 promise/future 共享状态。 */
struct DetachedTask {
  struct promise_type : TaskPromise {
    using TaskPromise::TaskPromise;

    /** 返回空对象，调用方不持有帧。 */
    DetachedTask get_return_object() const noexcept {
      return {};
    }

    /** 正常结束，无需通知调用方。 */
    void return_void() const noexcept {
    }

    /** 记录无人接收的异常。 */
    void unhandled_exception() const noexcept;
  };
};

/** 挂起帧的唯一所有者，可以在工作队列、I/O 请求和 UI 队列之间移动。 */
class PendingTask {
public:
  /**
   * 接管挂起的协程，存活标记位于帧内，帧释放前始终有效。
   * @param handle 已挂起的协程
   */
  template <typename Promise>
  explicit PendingTask(const std::coroutine_handle<Promise> handle) noexcept :
    handle_(handle), lifetime_(&handle.promise().lifetime) {
  }

  /**
   * 转交唯一的恢复或销毁权。
   * @param other 移动后不再持有协程帧
   */
  PendingTask(PendingTask &&other) noexcept :
    handle_(std::exchange(other.handle_, {})), lifetime_(other.lifetime_) {
  }

  /** 释放取消或未能入队的协程帧。 */
  ~PendingTask();

  /** 控件是否已经销毁。 */
  [[nodiscard]] bool expired() const noexcept {
    return !handle_ || lifetime_->expired();
  }

  /** 队列调用时检查存活标记，并在恢复前放弃当前所有权。 */
  void operator()();

  /**
   * 将所有权移入目标队列，入队失败按取消处理，避免异常和析构重复释放帧。
   * @param to_ui 为真时回到 UI 线程，否则交给工作线程
   */
  void post(bool to_ui) && noexcept;

private:
  std::coroutine_handle<> handle_;      // 独占的挂起帧
  const std::weak_ptr<bool> *lifetime_; // 指向帧内的弱引用
};

} // namespace yuri::ui::runtime

namespace yuri::ui::runtime {

template <typename Promise>
void TaskPromise::schedule_resume(std::coroutine_handle<Promise> handle) const noexcept {
  PendingTask(handle).post(false);
}

void DetachedTask::promise_type::unhandled_exception() const noexcept {
  try {
    throw;
  } catch (const std::exception &error) {
    yuri::error("异步任务异常: {}", error.what());
  } catch (...) {
    error("异步任务发生未知异常");
  }
}

PendingTask::~PendingTask() {
  if (handle_) {
    handle_.destroy();
  }
}

void PendingTask::operator()() {
  if (!expired()) {
    std::exchange(handle_, {}).resume();
  }
}

void PendingTask::post(const bool to_ui) && noexcept {
  if (expired()) {
    return;
  }
  try {
    if (to_ui) {
      dispatcher.post(std::move(*this));
    } else {
      thread_manager->post(std::move(*this));
    }
  } catch (...) {
    error("协程入队失败，取消任务");
  }
}

} // namespace yuri::ui::runtime

namespace yuri::ui::runtime::detail {

/** 在后台线程池和 UI 队列之间切换。 */
struct SwitchThread {
  bool to_ui; // 目标是否为 UI 线程

  /** 始终入队，在队列处理任务时检查存活状态。 */
  bool await_ready() const noexcept {
    return false;
  }

  /**
   * 提交恢复操作。
   * @param handle 已挂起的协程
   */
  template <typename Promise>
  void await_suspend(const std::coroutine_handle<Promise> handle) const noexcept {
    PendingTask(handle).post(to_ui);
  }

  /** 在目标线程继续执行。 */
  void await_resume() const noexcept {
  }
};

} // namespace yuri::ui::runtime::detail

export namespace yuri::ui::runtime {

/** 切换到线程池。后台只使用独立数据，禁止访问控件及其成员。 */
inline auto background() noexcept {
  return detail::SwitchThread { false };
}

/** 切换到 UI 事件队列，确认控件存活后才能继续访问控件。 */
inline auto ui_thread() noexcept {
  return detail::SwitchThread { true };
}

} // namespace yuri::ui::runtime
