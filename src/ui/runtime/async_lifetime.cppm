export module yuri.ui.runtime:async_lifetime;

import std;
import :dispatcher;
import yuri.utils;

export namespace yuri::ui::runtime {

template <typename T>
struct Task;

/**
 * 为控件提供随实例销毁而失效的异步任务。
 * 在 UI 线程发起任务并销毁控件。已开始的后台工作不会被中断，只能使用独立数据，
 * 对控件的访问放在 UI 回调中。返回的 future 只等待后台工作，可用于获取异常。
 */
class AsyncLifetime {
public:
  /** 每个实例独占自己的存活标记。 */
  AsyncLifetime(const AsyncLifetime &) = delete;

  /** 禁止替换已有任务关联的存活标记。 */
  AsyncLifetime &operator=(const AsyncLifetime &) = delete;

  /**
   * 在线程池中执行一次任务，排队期间控件销毁则跳过。
   * @param fun 后台任务
   * @param args 按值保存并在调用时移交给任务的参数
   */
  template <typename Fun, typename... Args>
  std::future<void> run_async(Fun &&fun, Args &&...args) const;

  /**
   * 在下一轮 UI 事件循环执行任务，控件已销毁则丢弃。
   * @param fun 可以访问当前控件的回调
   */
  template <typename Fun>
  void post_ui(Fun &&fun) const;

protected:
  /** 仅供派生控件构造。 */
  AsyncLifetime() = default;

  /** 释放唯一的强引用，使排队中的任务失效。 */
  ~AsyncLifetime() = default;

private:
  template <typename T>
  friend struct Task;

  std::shared_ptr<bool> lifetime_ = std::make_shared<bool>(true); // 仅控件持有强引用
};

} // namespace yuri::ui::runtime

namespace yuri::ui::runtime {

template <typename Fun, typename... Args>
std::future<void> AsyncLifetime::run_async(Fun &&fun, Args &&...args) const {
  return thread_manager->addTask([lifetime = std::weak_ptr(lifetime_),
                                  fn = std::forward<Fun>(fun),
                                  ... values = std::forward<Args>(args)]() mutable {
    if (!lifetime.expired()) {
      std::invoke(fn, std::move(values)...);
    }
  });
}

template <typename Fun>
void AsyncLifetime::post_ui(Fun &&fun) const {
  dispatcher.post([lifetime = std::weak_ptr(lifetime_), fun = std::forward<Fun>(fun)]() mutable {
    if (!lifetime.expired()) {
      std::invoke(fun);
    }
  });
}

} // namespace yuri::ui::runtime
