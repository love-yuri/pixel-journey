//
// Created by love-yuri on 2026/8/31.
//

export module yuri.core:service_collection;

import std;

namespace yuri {

class ServiceCollection {
public:
  ServiceCollection(const ServiceCollection &) = delete;
  ServiceCollection &operator=(const ServiceCollection &) = delete;
  ServiceCollection(ServiceCollection &&) = delete;
  ServiceCollection &operator=(ServiceCollection &&) = delete;

  ServiceCollection() = default;
  virtual ~ServiceCollection() = default;

  /**
   * 从容器库中获取指定服务 如果没有则抛出异常
   * @tparam T 服务类型
   * @return 返回获取到的服务
   */
  template <typename T>
  T *get_required_service() {
    if (auto *service = get_service<T>()) {
      return service;
    }

    auto &type = typeid(T);
    throw std::runtime_error(std::format("No injector: {} found", type.name()));
  }

  /**
   * 从容器库中获取指定服务 获取失败返回nullptr
   * @tparam T 服务类型
   * @return 返回获取到的服务
   */
  template <typename T>
  T *get_service() {
    const auto type = std::type_index(typeid(T));
    std::lock_guard lock(mutex_);

    if (const auto iter = injector_.find(type); iter != injector_.end()) {
      if constexpr (std::is_default_constructible_v<T>) {
        if (iter->second.pointer == nullptr) {
          iter->second.pointer = new T();
        }
      }
      return static_cast<T *>(iter->second.pointer);
    }

    return nullptr;
  }

  /**
   * 向容器中注入单例服务
   */
  template <typename T>
  void add_singleton() {
    const auto type = std::type_index(typeid(T));
    std::lock_guard lock(mutex_);
    if (injector_.contains(type)) {
      return;
    }

    // clang-format off
    injector_.try_emplace(type,
      nullptr, [](void* p) {
        delete static_cast<T*>(p);
      }
    );
    // clang-format on
  }

  /**
   * 向容器中注入单例服务，并接管所有权；容器析构时删除。
   * 同类型已经登记时，传入的新对象会立即释放。
   * @param pointer 新创建的服务对象，空指针时忽略
   */
  template <typename T = void, typename RealType>
    requires(std::is_void_v<T> || std::derived_from<RealType, T>)
  void add_singleton(RealType *pointer) {
    if (pointer == nullptr) {
      return;
    }

    using Key = std::conditional_t<std::is_void_v<T>, RealType, T>;
    const auto type = std::type_index(typeid(Key));
    std::lock_guard lock(mutex_);
    if (injector_.contains(type)) {
      delete pointer;
      return;
    }

    injector_.try_emplace(type, pointer, [](void *value) {
      delete static_cast<RealType *>(value);
    });
  }

  /**
   * 移除注册服务
   */
  template <typename T>
  void remove_service() {
    std::lock_guard lock(mutex_);
    injector_.erase(std::type_index(typeid(T)));
  }

private:
  struct IocEntity {
    void *pointer;           // 实例指针
    void (*destroy)(void *); // 销毁函数

    ~IocEntity() {
      if (destroy && pointer) {
        destroy(pointer);
        destroy = nullptr;
        pointer = nullptr;
      }
    }
  };

  std::unordered_map<std::type_index, IocEntity> injector_; // 注入容器
  std::mutex mutex_;                                        // 服务锁
};

// 导出全局注射器
static ServiceCollection* instance() {
  static ServiceCollection instance;
  return &instance;
};

// 导出全局注射器
export ServiceCollection* injector = instance();

} // namespace yuri
