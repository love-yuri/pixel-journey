//
// Created by yuri on 2026/1/23.
//

export module yuri.core:signal;

import std;
import yuri.compat;

namespace yuri {

export template <typename>
class function_ref;

export template <typename... Args>
class Signal;

template <typename R, typename... Args>
class function_ref<R(Args...)> {
public:
  // 函数类型
  using InvokeFunType = R (*)(void *, Args...);
  function_ref() = delete;

  /**
   * 默认构造函数
   * 自行处理指针
   */
  function_ref(void *obj, const InvokeFunType func) noexcept : object_ptr(obj), invoke_fun(func) {
  }

  /**
   * 通过成员函数造
   * @tparam T 类类型
   * @tparam ptr 成员函数
   * @param obj 成员实例指针
   * @return
   */
  template <auto ptr, typename T>
  static function_ref from(T *obj) noexcept {
    static_assert(ptr != nullptr, "ptr cannot be null");
    const auto func = [](void *this_, Args... args) -> R {
      return std::invoke(ptr, static_cast<T *>(this_), std::forward<Args>(args)...);
    };
    return { obj, func };
  }

  /**
   * 通过可调用对象构造：lambda或者普通函数
   * @tparam F 可调用对象类型
   * @param f 可调用对象/函数
   * @return
   */
  template <typename F>
    requires std::invocable<F &, Args...>
  static function_ref from(F &f) noexcept {
    return function_ref(std::addressof(f), [](void *p, Args... args) -> R {
      return std::invoke(*static_cast<F *>(p), std::forward<Args>(args)...);
    });
  }

  R operator()(Args... args) const {
    return invoke_fun(object_ptr, std::forward<Args>(args)...);
  }

  /** 获取目标对象指针 */
  [[nodiscard]] void *target_object() const noexcept {
    return object_ptr;
  }

  /** 获取目标函数指针 */
  [[nodiscard]] InvokeFunType target_function() const noexcept {
    return invoke_fun;
  }

  /** 三元运算符 */
  auto operator<=>(const function_ref &ref) const {
    if (auto cmp = object_ptr <=> ref.object_ptr; cmp != 0) {
      return cmp;
    }
    return invoke_fun <=> ref.invoke_fun;
  }

private:
  void *object_ptr = nullptr;         // 指向对象或闭包
  InvokeFunType invoke_fun = nullptr; // 对象/成员函数调用
};

/** 连接句柄，析构时自动断开对应信号槽；仅可移动。 */
export class Connection {
public:
  /** 创建空连接，断开为空操作。 */
  Connection() = default;

  /** 断开连接。 */
  ~Connection() {
    disconnect();
  }

  /**
   * 移动构造，接管连接。
   * @param other 被接管的连接
   */
  Connection(Connection &&other) noexcept = default;

  /**
   * 移动赋值，先断开自身连接再接管。
   * @param other 被接管的连接
   * @return 自身引用
   */
  Connection &operator=(Connection &&other) noexcept {
    if (this != &other) {
      disconnect();
      slot_ = std::move(other.slot_);
    }
    return *this;
  }

  /** 连接不可复制。 */
  Connection(const Connection &) = delete;

  /** 连接不可复制。 */
  Connection &operator=(const Connection &) = delete;

  /** 手动断开连接，之后析构为空操作。 */
  void disconnect() noexcept;

private:
  template <typename...>
  friend class Signal;

  struct Slot {
    bool connected = true; // 重入发射前立即标记断开
  };

  /**
   * 连接持有槽，断开时立即释放回调捕获的资源。
   * @param slot 信号槽
   */
  explicit Connection(std::shared_ptr<Slot> slot) noexcept : slot_(std::move(slot)) {
  }

  std::shared_ptr<Slot> slot_; // 已连接的槽
};

/** 连接容器，析构时断开所有持有的连接。 */
export class Scope {
public:
  /** 创建空容器。 */
  Scope() = default;

  /** 容器不可复制。 */
  Scope(const Scope &) = delete;

  /** 容器不可复制。 */
  Scope &operator=(const Scope &) = delete;

  /**
   * 移动构造，接管全部连接。
   * @param other 被接管的容器
   */
  Scope(Scope &&other) noexcept = default;

  /**
   * 移动赋值，先断开自身连接再接管。
   * @param other 被接管的容器
   * @return 自身引用
   */
  Scope &operator=(Scope &&other) noexcept = default;

  /**
   * 保存连接句柄。
   * @param connection 连接句柄
   */
  void store(Connection connection);

  /**
   * 追加单个连接，保留现有连接。
   * @param connection 待接管的连接
   */
  void append(Connection connection);

  /**
   * 接管另一个作用域中的连接，保留现有连接。
   * @param other 移交连接的作用域
   */
  void append(Scope &&other);

  /** 断开并清空全部连接。 */
  void clear() noexcept;

private:
  std::vector<Connection> connections_; // 持有的连接
};

template <typename... Args>
class Signal {
public:
  /** 槽函数类型，拥有式调用对象。 */
  using SlotType = std::move_only_function<void(Args...)>;

  /**
   * 创建信号连接，槽为拥有式调用对象。
   * @param slot 槽函数
   * @return 连接句柄，析构时自动断开
   */
  [[nodiscard]] Connection connect(SlotType slot);

  /**
   * 发送信号；发送期间新增的槽下一轮才执行，断开的槽立即失效。
   * @param args 参数
   */
  void emit(const Args &...args) {
    // 回调可能同步销毁发送方所在的整个分支，循环只访问独立的槽列表。
    const auto slots = slots_;
    if (!slots) {
      return;
    }
    const auto count = slots->entries.size();
    for (std::size_t i = 0; i < count && slots->active; ++i) {
      if (auto slot = slots->entries[i].lock(); slot && slot->connected) {
        slot->callback(args...);
      }
    }
    if (slots.use_count() == 2) {
      slots->compact();
    }
  }

  /** 销毁发送方后停止尚未完成的分发。 */
  ~Signal() {
    if (slots_) {
      slots_->active = false;
    }
  }

  /** 创建空信号。 */
  Signal() = default;
  Signal(const Signal &) = delete;
  Signal &operator=(const Signal &) = delete;

private:
  struct Entry : Connection::Slot {
    SlotType callback; // 槽回调

    /**
     * 接管回调。
     * @param fn 订阅者提供的函数
     */
    explicit Entry(SlotType fn) : callback(std::move(fn)) {
    }
  };

  struct Slots {
    bool active = true;                        // 发送方仍存活
    std::vector<std::weak_ptr<Entry>> entries; // 连接断开后槽失效

    /** 清理已断开的订阅。 */
    void compact() {
      std::erase_if(entries, [](const auto &slot) {
        return slot.expired();
      });
    }
  };

  std::shared_ptr<Slots> slots_; // 首次连接时分配
};

void Connection::disconnect() noexcept {
  if (slot_) {
    slot_->connected = false;
  }
  slot_.reset();
}

void Scope::store(Connection connection) {
  connections_.push_back(std::move(connection));
}

void Scope::append(Connection connection) {
  store(std::move(connection));
}

void Scope::append(Scope &&other) {
  if (this == &other || other.connections_.empty()) {
    return;
  }
  if (connections_.empty()) {
    connections_ = std::move(other.connections_);
    return;
  }
  connections_.insert(
    connections_.end(),
    std::make_move_iterator(other.connections_.begin()),
    std::make_move_iterator(other.connections_.end())
  );
  other.connections_.clear();
}

void Scope::clear() noexcept {
  connections_.clear(); // 连接析构逐个断开
}

template <typename... Args>
Connection Signal<Args...>::connect(SlotType slot) {
  if (!slots_) {
    slots_ = std::make_shared<Slots>();
  }
  auto &entries = slots_->entries;
  if (slots_.use_count() == 1 && entries.size() == entries.capacity()) {
    slots_->compact();
  }
  auto callback = std::make_shared<Entry>(std::move(slot));
  entries.push_back(callback);
  return Connection(std::move(callback));
}

} // namespace yuri
