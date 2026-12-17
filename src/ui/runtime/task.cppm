export module yuri.ui.runtime:task;

import std;
import :async_lifetime;
import :dispatcher;
import yuri.utils;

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

/**
 * 由公开继承 AsyncLifetime 的控件在 UI 线程启动的成员协程，调用后立即执行。
 * 丢弃返回对象不会取消任务。结果可在完成后通过 result.get() 取得，异常原样传播，
 * 销毁控件导致的取消报告 broken_promise。不要在 UI 线程阻塞等待尚未完成的任务。
 */
template <typename T = void>
struct Task {
  std::future<T> result; // 独立于协程帧的执行结果

  /** 协程协议，创建时从隐式对象参数取得弱引用，后续调度无需访问控件。 */
  struct promise_type : detail::TaskResult<T> {
    std::weak_ptr<bool> lifetime; // 不延长控件生命周期

    /**
     * 绑定发起协程的控件。
     * @param owner 协程所属控件
     */
    template <typename... Args>
    explicit promise_type(const AsyncLifetime &owner, Args &&...) : lifetime(owner.lifetime_) {
    }

    /** 返回结果句柄。 */
    Task get_return_object() {
      return { this->output.get_future() };
    }

    /** 在调用线程执行到第一个挂起点。 */
    std::suspend_never initial_suspend() const noexcept {
      return {};
    }

    /** 正常结束或异常退出时由协程自行释放帧。 */
    std::suspend_never final_suspend() const noexcept {
      return {};
    }

    /** 将未捕获的异常传给结果接收方。 */
    void unhandled_exception() {
      this->output.set_exception(std::current_exception());
    }
  };
};

} // namespace yuri::ui::runtime

namespace yuri::ui::runtime::detail {

/** 队列持有挂起帧。取消或队列被清空时销毁帧，恢复之前先移交所有权。 */
template <typename Promise>
struct PendingTask {
  std::coroutine_handle<Promise> handle; // 尚未恢复的协程

  /**
   * 接管挂起的协程，队列只共享此对象，不能复制帧的所有权。
   * @param frame 已挂起的协程
   */
  explicit PendingTask(const std::coroutine_handle<Promise> frame) : handle(frame) {
  }

  /** 禁止复制帧的所有权。 */
  PendingTask(const PendingTask &) = delete;

  /** 禁止替换仍待恢复的帧。 */
  PendingTask &operator=(const PendingTask &) = delete;

  /** 销毁未恢复的帧及其局部变量。 */
  ~PendingTask() {
    if (handle) handle.destroy();
  }

  /** 只读取帧中的弱引用，后台线程不会访问控件。 */
  [[nodiscard]] bool expired() const noexcept {
    return handle.promise().lifetime.expired();
  }

  /** 每次恢复前检查控件是否仍然存活。 */
  void resume() {
    if (!expired()) {
      std::exchange(handle, {}).resume();
    }
  }
};

/**
 * 在挂起点把协程交给调度器。提交失败时由协程自身处理 await_suspend 抛出的异常。
 * @param handle 已挂起的协程
 * @param submit 负责入队的操作
 */
template <typename Promise, typename Submit>
void schedule(const std::coroutine_handle<Promise> handle, Submit submit) {
  auto pending = std::make_shared<PendingTask<Promise>>(handle);
  // 工作期间控件可能已经销毁，及时释放帧内的图片等资源。
  if (pending->expired()) return;
  try {
    submit(pending);
  } catch (...) {
    pending->handle = {};
    throw;
  }
}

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
  void await_suspend(const std::coroutine_handle<Promise> handle) const {
    schedule(handle, [ui = to_ui](auto pending) {
      auto resume = [pending = std::move(pending)] {
        pending->resume();
      };
      if (ui) {
        dispatcher.post(std::move(resume));
      } else {
        thread_manager->addTask(std::move(resume));
      }
    });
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
