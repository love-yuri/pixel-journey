//
// Created by yuri on 2026/12/5.
//

export module yuri.ui.widgets:property;

import std;
import :base;
import yuri.core;
import yuri.ui.runtime;

export namespace ui::widgets {

/**
 * 可观察的属性，是状态与界面之间的单向数据源。
 *
 * 值归属于 UI 线程：在 UI 线程上赋值立即生效并同步通知，在其他线程上赋值则投递到 UI 线程后再生效。
 *
 * 订阅时先以当前值调用一次，之后仅在值实际变化时通知。
 *
 * 通知始终在 UI 线程执行，订阅方可以直接操作控件。
 *
 * 属性不可复制或移动，应作为类成员或静态对象长期存在。
 * @tparam T 值类型
 */
template <typename T>
class Property {
public:
  using ValueType = T; // 值类型

  /**
   * 创建带初始值的属性。
   * @param initial 初始值
   */
  explicit Property(T initial = T());

  /** 属性不可复制。 */
  Property(const Property &) = delete;

  /** 赋值运算符用于设置值，属性不可复制。 */
  Property &operator=(const Property &) = delete;

  /** 销毁属性，尚未到达的后台赋值随之作废。 */
  ~Property() {
  }

  /** 当前值 */
  [[nodiscard]] const T &get() const noexcept {
    return value_;
  }

  /**
   * 设置值
   * @param value 新值
   */
  void set(T value);

  /**
   * 设置值
   * @param value 新值
   */
  void operator=(T value) {
    set(std::move(value));
  }

  /**
   * 获取value
   */
  explicit operator ValueType() const noexcept {
    return value_;
  }

  /**
   * 订阅变化：立即以当前值调用一次，之后值变化时再次调用
   * @tparam Slot 槽函数类型
   * @param slot 槽函数，接收新值
   * @return 连接句柄，析构时自动断开
   */
  template <typename Slot>
    requires std::invocable<Slot &, const T &>
  [[nodiscard]] Connection bind(Slot &&slot);

private:
  T value_;                  // 当前值
  Signal<const T &> changed; // 值变化通知
};

template <typename T>
Property<T>::Property(T initial) : value_(initial) {
}

template <typename T>
void Property<T>::set(T value) {
  if constexpr (std::equality_comparable<T>) {
    if (value_ == value) {
      return;
    }
  }
  value_ = std::move(value);
  changed.emit(value_);
}

template <typename T>
template <typename Slot>
  requires std::invocable<Slot &, const T &>
Connection Property<T>::bind(Slot &&slot) {
  slot(value_); // 先回放当前值，订阅方从一开始就与属性一致
  return changed.connect(std::forward<Slot>(slot));
}

} // namespace ui::widgets
