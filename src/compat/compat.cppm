//
// 仅补齐 Android NDK libc++ 尚未实现的标准库接口。
//
module;
#ifdef __ANDROID__
#include <version>
#endif

export module yuri.compat;

import std;

#if defined(__ANDROID__) && !defined(__cpp_lib_atomic_shared_ptr)
namespace std {

/** 使用 libc++ 的 shared_ptr 原子操作实现加载和存储。 */
template <typename T>
struct atomic<shared_ptr<T>> {
  atomic() noexcept = default;
  atomic(const atomic &) = delete;
  atomic &operator=(const atomic &) = delete;

  /** 原子读取当前指针。 */
  [[nodiscard]] shared_ptr<T> load() const noexcept {
    return std::atomic_load(&value_);
  }

  /**
   * 原子替换当前指针。
   * @param value 新指针
   */
  void store(shared_ptr<T> value) noexcept {
    std::atomic_store(&value_, std::move(value));
  }

private:
  shared_ptr<T> value_; // 当前指针
};

} // namespace std
#endif

#if defined(__ANDROID__) && !defined(__cpp_lib_move_only_function)
export namespace std {

/**
 * 拥有式调用对象包装：可移动、不可复制。
 * @tparam Signature 函数签名
 */
template <typename Signature>
class move_only_function;

/**
 * 拥有式调用对象包装：可移动、不可复制。
 * @tparam R 返回值类型
 * @tparam Args 参数类型
 */
template <typename R, typename... Args>
class move_only_function<R(Args...)> {
public:
  /** 创建空包装。 */
  move_only_function() noexcept = default;

  /** 创建空包装。 */
  move_only_function(std::nullptr_t) noexcept {
  }

  /**
   * 接管一个可调用对象。
   * @tparam F 可调用对象类型
   * @param fn 可调用对象
   */
  template <typename F>
    requires(
      !std::same_as<std::remove_cvref_t<F>, move_only_function>
      && std::invocable<std::decay_t<F> &, Args...>
    )
  move_only_function(F &&fn) :
    target_(std::make_unique<Model<std::decay_t<F>>>(std::forward<F>(fn))) {
  }

  move_only_function(move_only_function &&) noexcept = default;
  move_only_function &operator=(move_only_function &&) noexcept = default;
  move_only_function(const move_only_function &) = delete;
  move_only_function &operator=(const move_only_function &) = delete;
  ~move_only_function() = default;

  /**
   * 调用包装的目标。
   * @param args 参数
   * @return 调用结果
   * @throws std::bad_function_call 包装为空
   */
  R operator()(Args... args) const {
    if (!target_) {
      throw std::bad_function_call {};
    }
    return target_->call(std::forward<Args>(args)...);
  }

  /** 是否持有可调用对象。 */
  [[nodiscard]] explicit operator bool() const noexcept {
    return target_ != nullptr;
  }

  /**
   * 判断包装是否为空。
   * @param function 待检查的包装
   * @param pointer 空指针
   * @return 包装是否为空
   */
  friend bool operator==(const move_only_function &function, std::nullptr_t pointer) noexcept {
    return !function && pointer == nullptr;
  }

  /**
   * 判断包装是否为空。
   * @param pointer 空指针
   * @param function 待检查的包装
   * @return 包装是否为空
   */
  friend bool operator==(std::nullptr_t pointer, const move_only_function &function) noexcept {
    return function == pointer;
  }

private:
  /** 类型擦除接口。 */
  struct Concept {
    virtual ~Concept() = default;

    /**
     * 调用存储的目标。
     * @param args 参数
     * @return 调用结果
     */
    virtual R call(Args... args) const = 0;
  };

  /** 持有具体可调用对象的模型。 */
  template <typename F>
  struct Model final : Concept {
    mutable F fn; // 被包装的可调用对象，mutable 允许 const 调用修改内部状态

    /**
     * 接管可调用对象。
     * @param function 可调用对象
     */
    explicit Model(F function) : fn(std::move(function)) {
    }

    R call(Args... args) const override {
      return std::invoke(fn, std::forward<Args>(args)...);
    }
  };

  std::unique_ptr<Concept> target_; // 类型擦除后的目标
};

} // namespace std
#endif
