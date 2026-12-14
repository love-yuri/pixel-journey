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

  /**
   * 开启动画
   * @tparam T 参数类型
   * @param from 起始参数
   * @param to 目标参数
   * @param duration 持续时间-ms
   * @param value value指针
   * @param sink 动画的帧请求方，每帧向它请求重绘，可为空
   */
  template <typename T>
  void start(const T &from, const T &to, float duration, T *value, AnimationSink *sink = nullptr);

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
    AnimationSink *sink = nullptr
  );

  /**
   * 开启动画
   * @param from 起始参数
   * @param to 目标参数
   * @param duration 持续时间-ms
   * @param obj this 对象
   * @param sink 动画的帧请求方，每帧向它请求重绘，可为空
   */
  template <auto ptr, typename TObject, typename T>
  void
  start(const T &from, const T &to, float duration, TObject *obj, AnimationSink *sink = nullptr);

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
    AnimationSink *sink = nullptr
  );

private:
  std::vector<std::unique_ptr<IAnimation>> animations_; // 动画合集
};

template <typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  T *const value,
  AnimationSink *const sink
) {
  animations_.emplace_back(
    std::make_unique<LinearAnimation<T>>(
      from, to, duration, typename LinearAnimation<T>::Setter { value, &setter_fn<T> }
    )
  );
  animations_.back()->sink = sink;
  // 去重：移除同 target 的旧动画
  const auto target = animations_.back()->target();
  std::erase_if(animations_, [&](const auto &a) {
    return a->target() == target && a.get() != animations_.back().get();
  });
}

template <auto ptr, typename TObject, typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  TObject *const obj,
  AnimationSink *const sink
) {
  animations_.emplace_back(
    std::make_unique<LinearAnimation<T>>(
      from, to, duration, LinearAnimation<T>::Setter::template from<ptr>(obj)
    )
  );
  animations_.back()->sink = sink;
  // 去重：移除同 target 的旧动画
  const auto target = animations_.back()->target();
  std::erase_if(animations_, [&](const auto &a) {
    return a->target() == target && a.get() != animations_.back().get();
  });
}

template <typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  T *const value,
  const CubicBezier curve,
  AnimationSink *const sink
) {
  animations_.emplace_back(
    std::make_unique<BezierAnimation<T>>(
      from, to, duration, curve, typename BezierAnimation<T>::Setter { value, &setter_fn<T> }
    )
  );
  animations_.back()->sink = sink;
  // 去重：移除同 target 的旧动画
  const auto target = animations_.back()->target();
  std::erase_if(animations_, [&](const auto &a) {
    return a->target() == target && a.get() != animations_.back().get();
  });
}

template <auto ptr, typename TObject, typename T>
void AnimationManager::start(
  const T &from,
  const T &to,
  const float duration,
  const CubicBezier curve,
  TObject *const obj,
  AnimationSink *const sink
) {
  animations_.emplace_back(
    std::make_unique<BezierAnimation<T>>(
      from, to, duration, curve, BezierAnimation<T>::Setter::template from<ptr>(obj)
    )
  );
  animations_.back()->sink = sink;
  // 去重：移除同 target 的旧动画
  const auto target = animations_.back()->target();
  std::erase_if(animations_, [&](const auto &a) {
    return a->target() == target && a.get() != animations_.back().get();
  });
}

bool AnimationManager::update() {
  std::size_t i = 0;
  while (i < this->animations_.size()) {
    const auto &animation = animations_[i];
    const bool finished = animation->update(frame_clock.now);

    // 结束的动画刚写入终值，同样需要一帧把它显示出来
    if (animation->sink != nullptr) {
      animation->sink->request_redraw();
    }

    if (finished) {
      animations_[i] = std::move(animations_.back());
      animations_.pop_back();
    } else {
      i++;
    }
  }

  return !this->animations_.empty();
}

void AnimationManager::cancel(void *target) noexcept {
  std::erase_if(animations_, [target](const auto &animation) {
    return animation->target().first == target;
  });
}

void AnimationManager::cancel_owner(const AnimationSink *sink) noexcept {
  std::erase_if(animations_, [sink](const auto &animation) {
    return animation->sink == sink;
  });
}

} // namespace yuri::ui::animation

// 不要使用static 和 匿名空间，模块保证唯一 移植头文件需特殊处理 odr直接报错就行
// ReSharper disable once CppUseInternalLinkage
auto animation_manager_instance = std::make_shared<AnimationManager>();        // 动画管理器实例
export AnimationManager *animation_manager = animation_manager_instance.get(); // 全局动画管理器
