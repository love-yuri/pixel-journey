//
// Created by love-yuri on 2026/4/28.
//

export module yuri.utils:thread_pool;

import std;
import yuri.compat;
import yuri.log;

namespace yuri {

class ThreadPool {
public:
  /**
   * 创建按需启动的线程池。
   * @param count 工作线程数量
   */
  explicit ThreadPool(const int count = 5) : threads_(count) {
  }

  /** 退出前等待工作线程停止访问队列。 */
  ~ThreadPool();

  /** 首次提交任务时启动工作线程。 */
  void init();

  /** 停止接收任务，等待已入队任务完成。由主线程在释放共享资源前调用。 */
  void shutdown();

  /**
   * 投递无返回值的任务，支持只能移动的闭包。异常由工作线程记录。
   * @param task 待执行的任务
   */
  void post(std::move_only_function<void()> task);

  /**
   * 投递需要等待结果的任务，保留原有调用接口。
   * @param fun 工作函数
   * @param args 按值保存的参数
   */
  template <typename Fun, typename... Args>
  auto addTask(Fun &&fun, Args &&...args);

private:
  /** 从队列取出任务并在锁外执行和释放。 */
  void run();

  std::once_flag init_flag_;                          // 线程只启动一次
  std::mutex mutex_;                                  // 保护任务队列和停止状态
  std::condition_variable cv_;                        // 唤醒空闲工作线程
  std::queue<std::move_only_function<void()>> tasks_; // 待执行任务
  std::vector<std::thread> threads_;                  // 工作线程
  bool stopped_ = false;                              // 是否停止接收任务
};

ThreadPool::~ThreadPool() {
  shutdown();
}

void ThreadPool::shutdown() {
  // 即使首次投递与退出并发，也不允许在回收线程后再次启动。
  std::call_once(init_flag_, [] {});
  {
    const std::lock_guard lock(mutex_);
    if (stopped_) {
      return;
    }
    stopped_ = true;
  }
  cv_.notify_all();
  for (auto &thread : threads_) {
    if (thread.joinable()) {
      thread.join();
    }
  }
}

void ThreadPool::init() {
  std::call_once(init_flag_, [this] {
    for (auto &thread : threads_) {
      if (!thread.joinable()) {
        thread = std::thread([this] {
          run();
        });
      }
    }
  });
}

void ThreadPool::run() {
  while (true) {
    std::move_only_function<void()> task;
    {
      std::unique_lock lock(mutex_);
      cv_.wait(lock, [this] {
        return stopped_ || !tasks_.empty();
      });
      if (tasks_.empty()) {
        return;
      }
      task = std::move(tasks_.front());
      tasks_.pop();
    }
    try {
      task();
    } catch (const std::exception &error) {
      yuri::error("线程池任务异常: {}", error.what());
    } catch (...) {
      error("线程池任务发生未知异常");
    }
  }
}

void ThreadPool::post(std::move_only_function<void()> task) {
  if (!task) {
    return;
  }
  init();
  {
    const std::lock_guard lock(mutex_);
    if (stopped_) {
      return;
    }
    tasks_.push(std::move(task));
  }
  cv_.notify_one();
}

template <typename Fun, typename... Args>
auto ThreadPool::addTask(Fun &&fun, Args &&...args) {
  using Result = std::invoke_result_t<Fun, Args...>;
  std::packaged_task<Result()> task([f = std::forward<Fun>(fun),
                                     ... a = std::forward<Args>(args)]() mutable {
    return std::invoke(f, a...);
  });
  auto future = task.get_future();
  post([task = std::move(task)]() mutable {
    task();
  });
  return future;
}

/** 获取共享工作线程池。 */
ThreadPool *instance() {
  static ThreadPool instance(5); // 默认工作线程池
  return &instance;
}

export auto thread_manager = instance(); // 应用和框架共用的线程池

} // namespace yuri
