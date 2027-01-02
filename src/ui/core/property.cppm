//
// Created by yuri on 2026/12/5.
//

export module yuri.ui.core:property;

import std;
import yuri.core;
import yuri.ui.runtime;

export namespace yuri::ui {

/** 单个输入及其订阅入口，按状态地址去重。 */
struct Dependency {
  const void *id;                                         // 属性状态标识
  std::function<Connection(std::function<void()>)> watch; // 安装变化通知
};

/** 按需计算的表达式，组合时不会提前订阅。 */
template <typename T>
class Expression {
public:
  using ValueType = std::remove_cvref_t<T>;

  /**
   * 保存读值函数和所有输入源。
   * @param read 读值函数
   * @param dependencies 依赖的变化通知
   */
  Expression(std::function<T()> read, std::vector<Dependency> dependencies) :
    read_(std::move(read)), dependencies_(std::move(dependencies)) {
  }

  /** 读取当前值。 */
  [[nodiscard]] T get() const {
    return read_();
  }

  /** 组合时仅传递求值函数，避免层层复制订阅列表。 */
  [[nodiscard]] auto reader() && {
    return std::move(read_);
  }

  /** 取得可复制的表达式。 */
  [[nodiscard]] Expression expression() const {
    return *this;
  }

  /** 获取订阅入口。 */
  [[nodiscard]] const auto &dependencies() const {
    return dependencies_;
  }

  /**
   * 先回放当前值，之后任一依赖变化都从最新状态重新计算。
   * @param slot 接收计算结果
   */
  template <typename Slot>
  [[nodiscard]] Scope bind(Slot slot) const {
    Scope scope;
    auto update = std::make_shared<std::move_only_function<void()>>(
      [read = read_, slot = std::move(slot)]() mutable {
        std::invoke(slot, read());
      }
    );
    for (const auto &dependency : dependencies_) {
      scope.store(dependency.watch([update] {
        (*update)();
      }));
    }
    (*update)();
    return scope;
  }

  /**
   * 映射当前值，保留原依赖。
   * @param fn 转换函数
   */
  template <typename F>
  auto map(F fn) const {
    using Result = std::decay_t<std::invoke_result_t<F &, T>>;
    return Expression<Result>(
      [read = read_, fn = std::move(fn)]() mutable {
        return std::invoke(fn, read());
      },
      dependencies_
    );
  }

private:
  std::function<T()> read_;              // 计算当前值
  std::vector<Dependency> dependencies_; // 属性变化订阅入口
};

/** 可直接作为声明式绑定源的属性或表达式。 */
template <typename T>
concept Observable = requires(const T &source) { source.expression(); };

/**
 * 可观察的属性，是状态与界面之间的单向数据源。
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

  /** 销毁后不再接收已投递的异步赋值。 */
  ~Property() {
    state_->alive = false;
  }

  /** 获取只读表达式，保持属性状态在组合表达式中有效。 */
  [[nodiscard]] Expression<const T &> expression() const {
    return { [state = state_]() -> const T & {
              return state->value;
            },
             { { state_.get(), [state = state_](std::function<void()> update) {
                  return state->changed.connect([update = std::move(update)](const T &) {
                    update();
                  });
                } } } };
  }

  /**
   * 将属性转换为只读表达式。
   * @param fn 转换函数
   */
  template <typename F>
  auto map(F fn) const {
    return expression().map(std::move(fn));
  }

  /** 创建写入函数，供浮层关闭等延迟回调安全回写。 */
  [[nodiscard]] auto setter() const {
    return [state = std::weak_ptr(state_)](T value) {
      if (const auto target = state.lock()) {
        target->set(std::move(value));
      }
    };
  }

  /** 当前值 */
  [[nodiscard]] const T &get() const noexcept {
    return state_->value;
  }

  /**
   * 设置值
   * @param value 新值
   */
  void set(T value);

  /**
   * 在 UI 线程原地修改数据并通知一次，分页追加时无需复制全部旧行。
   * @param fn 接收可写值的同步回调
   */
  template <std::invocable<T &> F>
  void update(F fn) {
    if (!dispatcher.on_ui_thread()) {
      throw std::logic_error("请在 UI 线程修改属性");
    }
    const auto state = state_;
    std::invoke(fn, state->value);
    state->changed.emit(state->value);
  }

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
  explicit operator ValueType() const {
    return state_->value;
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
  struct State {
    bool alive = true;         // 属性所有者是否仍然存活
    T value;                   // 当前值
    Signal<const T &> changed; // 值变化通知

    /**
     * 初始化共享状态。
     * @param initial 初始值
     */
    explicit State(T initial) : value(std::move(initial)) {
    }

    /**
     * 更新状态并通知订阅者。
     * @param next 新值
     */
    void set(T next);
  };

  std::shared_ptr<State> state_; // 允许表达式安全持有输入
};

template <typename T>
Property<T>::Property(T initial) : state_(std::make_shared<State>(std::move(initial))) {
}

template <typename T>
void Property<T>::set(T value) {
  if (!dispatcher.on_ui_thread()) {
    dispatcher.post([set = setter(), value = std::move(value)]() mutable {
      set(std::move(value));
    });
    return;
  }
  const auto state = state_;
  state->set(std::move(value));
}

template <typename T>
void Property<T>::State::set(T next) {
  if (!alive) {
    return;
  }
  // 容器的比较运算可能已声明，但元素本身不支持相等比较。
  if constexpr (std::equality_comparable<T> && (!std::ranges::range<T> || requires(const T &v) {
                  *std::ranges::begin(v) == *std::ranges::begin(v);
                })) {
    if (value == next) {
      return;
    }
  }
  value = std::move(next);
  changed.emit(value);
}

template <typename T>
template <typename Slot>
  requires std::invocable<Slot &, const T &>
Connection Property<T>::bind(Slot &&slot) {
  const auto state = state_;
  slot(state->value);
  return state->changed.connect(std::forward<Slot>(slot));
}

/**
 * 取反表达式。
 * @param source 布尔输入
 */
template <Observable S>
auto operator!(const S &source) {
  return source.map(std::logical_not<> {});
}

/**
 * 组合两个输入，常量按值保存。
 * @param left 左输入
 * @param right 右输入
 * @param fn 二元运算
 */
template <Observable L, typename R, typename F>
auto combine(const L &left, const R &right, F fn) {
  if constexpr (Observable<R>) {
    auto lhs = left.expression();
    auto rhs = right.expression();
    auto dependencies = lhs.dependencies();
    for (const auto &dependency : rhs.dependencies()) {
      if (!std::ranges::contains(dependencies, dependency.id, &Dependency::id)) {
        dependencies.push_back(dependency);
      }
    }
    auto read =
      [lhs = std::move(lhs).reader(), rhs = std::move(rhs).reader(), fn = std::move(fn)]() mutable {
        if constexpr (std::same_as<F, std::logical_and<>>) {
          return lhs() && rhs();
        } else if constexpr (std::same_as<F, std::logical_or<>>) {
          return lhs() || rhs();
        } else {
          return std::invoke(fn, lhs(), rhs());
        }
      };
    using Result = std::decay_t<std::invoke_result_t<decltype(read) &>>;
    return Expression<Result>(std::move(read), std::move(dependencies));
  } else {
    return left.map([right, fn](const auto &value) {
      return fn(value, right);
    });
  }
}

/**
 * 生成逻辑与表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator&&(const L &left, const R &right) {
  return combine(left, right, std::logical_and {});
}

/**
 * 生成逻辑或表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator||(const L &left, const R &right) {
  return combine(left, right, std::logical_or<> {});
}

/**
 * 生成大于表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator>(const L &left, const R &right) {
  return combine(left, right, std::greater<> {});
}

/**
 * 生成小于表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator<(const L &left, const R &right) {
  return combine(left, right, std::less<> {});
}

/**
 * 生成大于等于表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator>=(const L &left, const R &right) {
  return combine(left, right, std::greater_equal<> {});
}

/**
 * 生成小于等于表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator<=(const L &left, const R &right) {
  return combine(left, right, std::less_equal<> {});
}

/**
 * 生成相等表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator==(const L &left, const R &right) {
  return combine(left, right, std::equal_to<> {});
}

/**
 * 生成不等表达式。
 * @param left 左输入
 * @param right 右输入
 */
template <Observable L, typename R>
auto operator!=(const L &left, const R &right) {
  return combine(left, right, std::not_equal_to<> {});
}

} // namespace yuri::ui
