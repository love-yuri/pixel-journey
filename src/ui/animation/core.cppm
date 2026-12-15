//
// Created by yuri on 2026/1/19.
//
export module yuri.ui.animation:core;

import std;
import yuri.core;

using namespace std::chrono;
using namespace std::chrono_literals;
using duration = steady_clock::duration;

export namespace yuri::ui::animation {

/** 动画去重标识：(对象指针, setter函数指针) */
using AnimationTarget = std::pair<void *, void *>;

/** 动画的帧请求方：动画每推进一帧就请求它重绘，窗口宿主实现它。 */
class AnimationSink {
public:
  virtual ~AnimationSink() = default;

  /** 请求重绘动画影响的界面。 */
  virtual void request_redraw() noexcept = 0;
};

class IAnimation {
public:
  virtual ~IAnimation() = default;

  /**
   * 更新操作
   * @return 是否完成完整动画
   */
  virtual bool update(std::uint64_t now) = 0;

  /** 获取动画目标标识，用于去重 */
  [[nodiscard]] virtual AnimationTarget target() const noexcept = 0;

  const void *source = nullptr;  // 发起动画的控件，可能不同于被写入的成员地址
  bool cancelled = false;        // 回调内取消时延迟到本轮采样结束回收
  AnimationSink *sink = nullptr; // 发起动画的宿主，每帧向它请求重绘；为空时由调用方自行请求
};

} // namespace yuri::ui::animation
