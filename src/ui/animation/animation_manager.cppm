//
// Created by yuri on 2026/1/19.
//

export module yuri.ui.animation:animation_manager;

import :core;
import :linear_animation;
import :bezier_animation;
import std;

using namespace yuri::ui::animation;

// setter 函数
template <typename T>
void setter_fn(void *p, const T &v) noexcept {
  *static_cast<T *>(p) = v;
}

export namespace yuri::ui::animation {

/**
 * 动画管理
 * 使用方法：animation_manager->start(0.f, 30.f, 100.f, &value);
 */
class AnimationManager {
public:
  /**
   * 推进全部动画；每个仍在更新的动画都会向它的宿主请求一帧重绘。
   * @return 是否还有动画没有结束
   */
  bool update();

  /**
   * 仅采样当前窗口的动画，空指针表示没有窗口的动画。
   * @param sink 当前已取得帧缓冲的宿主
   */
  void update_for(const AnimationSink *sink);

  /**
   * 查询宿主是否还有动画，避免一个窗口的动画唤醒全部窗口。
   * @param sink 目标宿主
   */
  [[nodiscard]] bool has_animations(const AnimationSink *sink) const noexcept;

  /**
   * 移除指定地址上的动画，停止向该属性或对象写入。
   * @param target 动画使用的属性地址或 setter 对象地址
   */
  void cancel(void *target) noexcept;

  /**
   * 是否还有没有结束的动画。
   * @return 存在未结束的动画时为真
   */
  [[nodiscard]] bool has_animations() const noexcept {
    return !animations_.empty();
  }

  /**
   * 移除某个宿主发起的全部动画；宿主销毁前调用，动画不再访问它的控件。
   * @param sink 动画的帧请求方
   */
  void cancel_owner(const AnimationSink *sink) noexcept;

  /** 控件挂载时接管构造期启动的动画，摘除或销毁时立即停止向成员写入。 */
  void set_source_sink(const void *source, AnimationSink *sink) noexcept;

  /**
   * 开启动画
   * @tparam T 参数类型
   * @param from 起始参数
   * @param to 目标参数
   * @param duration 持续时间-ms
   * @param value value指针
   * @param sink 动画的帧请求方，每帧向它请求重绘，可为空
   * @param source 动画所属控件，可为空
   */
  template <typename T>
  void start(
    const T &from,
    const T &to,
    float duration,
    T *value,
    AnimationSink *sink = nullptr,
    const void *source = nullptr
  );

  /**
   * 开启动画 (贝塞尔曲线)
   */
  template <typename T>
  void start(
    const T &from,
    const T &to,
    float duration,
    T *value,
    CubicBezier curve,
    AnimationSink *sink = nullptr,
    const void *source = nullptr
  );

  /**
   * 开启动画
   * @param from 起始参数
   * @param to 目标参数
   * @param duration 持续时间-ms
   * @param obj this 对象
   * @param sink 动画的帧请求方，每帧向它请求重绘，可为空
   * @param source 动画所属控件，可为空
   */
  template <auto ptr, typename TObject, typename T>
  void start(
    const T &from,
    const T &to,
    float duration,
    TObject *obj,
    AnimationSink *sink = nullptr,
    const void *source = nullptr
  );

  /**
   * 开启动画 (贝塞尔曲线)
   */
  template <auto ptr, typename TObject, typename T>
  void start(
    const T &from,
    const T &to,
    float duration,
    CubicBezier curve,
    TObject *obj,
    AnimationSink *sink = nullptr,
    const void *source = nullptr
  );

  /**
   * 直接加入一个自定义动画实现；与已有动画目标相同时替换旧动画。
   * @param animation 自定义动画
   * @param sink 动画的帧请求方，每帧向它请求重绘，可为空
   * @param source 动画所属控件，控件销毁时自动取消
   */
  void start(
    std::unique_ptr<IAnimation> animation,
    AnimationSink *sink = nullptr,
    const void *source = nullptr
  ) {
    enqueue(std::move(animation), sink, source);
  }

  /**
   * 按完整目标标识移除动画，不影响同对象上的其他动画。
   * @param target 目标标识
   */
  void stop(const AnimationTarget &target) noexcept {
    discard([target](const IAnimation &animation) {
      return animation.target() == target;
    });
  }

private:
  /** 按宿主筛选并推进动画，最后一帧也请求重绘。 */
  void advance(const AnimationSink *sink, bool all);

  /** 以目标和 setter 为键替换旧动画，回调中新建的动画从下一次采样开始。 */
  void enqueue(std::unique_ptr<IAnimation> animation, AnimationSink *sink, const void *source);

  /** setter 可能取消自身或销毁其他控件，采样期间保持所有动画对象的地址有效。 */
  template <typename Predicate>
  void discard(Predicate matches) noexcept {
    if (advancing_) {
      for (auto &a : animations_) {
        if (matches(*a)) {
          a->cancelled = true;
        }
      }
    } else {
      std::erase_if(animations_, [&](const auto &a) {
        return matches(*a);
      });
    }
  }

  bool advancing_ = false;                              // 正在执行动画回调
  std::vector<std::unique_ptr<IAnimation>> animations_; // 动画合集
};

template <typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  T *const value,
  AnimationSink *const sink,
  const void *source
) {
  enqueue(
    std::make_unique<LinearAnimation<T>>(
      from, to, duration, typename LinearAnimation<T>::Setter { value, &setter_fn<T> }
    ),
    sink,
    source
  );
}

template <auto ptr, typename TObject, typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  TObject *const obj,
  AnimationSink *const sink,
  const void *source
) {
  enqueue(
    std::make_unique<LinearAnimation<T>>(
      from, to, duration, LinearAnimation<T>::Setter::template from<ptr>(obj)
    ),
    sink,
    source
  );
}

template <typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  T *const value,
  const CubicBezier curve,
  AnimationSink *const sink,
  const void *source
) {
  enqueue(
    std::make_unique<BezierAnimation<T>>(
      from, to, duration, curve, typename BezierAnimation<T>::Setter { value, &setter_fn<T> }
    ),
    sink,
    source
  );
}

template <auto ptr, typename TObject, typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  const CubicBezier curve,
  TObject *const obj,
  AnimationSink *const sink,
  const void *source
) {
  enqueue(
    std::make_unique<BezierAnimation<T>>(
      from, to, duration, curve, BezierAnimation<T>::Setter::template from<ptr>(obj)
    ),
    sink,
    source
  );
}

void AnimationManager::enqueue(
  std::unique_ptr<IAnimation> animation,
  AnimationSink *sink,
  const void *source
) {
  const auto target = animation->target();
  discard([target](const IAnimation &old) {
    return old.target() == target;
  });
  animation->sink = sink;
  animation->source = source;
  animations_.push_back(std::move(animation));
}

bool AnimationManager::update() {
  advance(nullptr, true);
  return has_animations();
}

void AnimationManager::update_for(const AnimationSink *const sink) {
  advance(sink, false);
}

bool AnimationManager::has_animations(const AnimationSink *const sink) const noexcept {
  return std::ranges::any_of(animations_, [sink](const auto &animation) {
    return !animation->cancelled && animation->sink == sink;
  });
}

void AnimationManager::advance(const AnimationSink *const sink, const bool all) {
  if (advancing_ || animations_.empty()) {
    return;
  }
  advancing_ = true;
  const auto now = frame_clock.now;
  try {
    const auto count = animations_.size();
    for (std::size_t i = 0; i < count; ++i) {
      auto *animation = animations_[i].get();
      if (animation->cancelled || (!all && animation->sink != sink)) {
        continue;
      }
      if (animation->sink) {
        animation->sink->request_redraw();
      }
      if (animation->update(now)) {
        animation->cancelled = true;
      }
    }
  } catch (...) {
    advancing_ = false;
    throw;
  }
  advancing_ = false;
  std::erase_if(animations_, [](const auto &a) {
    return a->cancelled;
  });
}

void AnimationManager::cancel(void *target) noexcept {
  discard([target](const IAnimation &a) {
    return a.target().first == target;
  });
}

void AnimationManager::cancel_owner(const AnimationSink *sink) noexcept {
  discard([sink](const IAnimation &a) {
    return a.sink == sink;
  });
}

void AnimationManager::set_source_sink(const void *source, AnimationSink *sink) noexcept {
  if (!sink) {
    discard([source](const IAnimation &a) {
      return a.source == source;
    });
    return;
  }
  for (auto &a : animations_) {
    if (a->source == source) {
      a->sink = sink;
    }
  }
}

} // namespace yuri::ui::animation

// 不要使用static 和 匿名空间，模块保证唯一 移植头文件需特殊处理 odr直接报错就行
// ReSharper disable once CppUseInternalLinkage
auto animation_manager_instance = std::make_shared<AnimationManager>();        // 动画管理器实例
export AnimationManager *animation_manager = animation_manager_instance.get(); // 全局动画管理器
