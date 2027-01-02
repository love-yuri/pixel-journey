//
// 调试截图：把控件树的当前画面离屏渲染并读回，不经过交换链，也不依赖系统截图。
// 必须在 UI 线程调用，因为布局、绘制和图形上下文都属于事件循环线程。
//

export module yuri.ui.capture;

import std;
import yuri.graphics.types;
import yuri.graphics.canvas;
import yuri.graphics.rhi;
import yuri.profiling;
import yuri.ui.core;
import yuri.ui.animation;

using namespace yuri::graphics;

export namespace yuri::ui {

/**
 * 不经过交换链推进宿主的一帧：更新帧时钟，把宿主的动画采样到当前时刻，
 * 等价于一次真实帧在布局和绘制之前做的事。
 * 隐藏的窗口不会被事件循环渲染，它的动画因此停在启动时刻；无窗口截图时在等待期间反复调用本函数，
 * 动画才会随时间推进，之后 capture() 才能得到动画结束后的画面。
 * @param host 控件树宿主
 */
void advance(WindowBase &host);

/**
 * 调试快照：把帧时钟向前推进指定毫秒并把宿主的动画采样到该时刻，
 * 不等待真实时间流逝；之后 capture() 渲染的就是该时刻的画面。
 * 仅用于离屏调试与测试，不要在正常运行的事件循环里调用。
 * @param host 控件树宿主
 * @param milliseconds 向前推进的毫秒数，非正数时不做任何事
 */
void seek_animations(WindowBase &host, double milliseconds);

/**
 * 把宿主的控件树和覆盖层按当前布局离屏渲染成一帧并读回。绘制顺序与真实帧一致：
 * 先完成布局、让浮层跟上几何，再按内容缩放绘制控件树和可见覆盖层。
 * 不经过交换链，宿主不需要可见；本函数不推进动画，隐藏的宿主先按需调用 advance()。
 * @param host 控件树宿主
 * @param background 清屏颜色，透明窗口传 colors::transparent
 * @param scale 每个逻辑像素占用的输出像素数，不大于 0 时取宿主当前的内容缩放
 * @return 捕获的画面，内容区为空或图形设备无法完成读回时为空指针
 */
[[nodiscard]] ImagePtr capture(WindowBase &host, Color background, float scale = 0.f);

/** 用于过渡动画的只读快照。显卡可直接共享时不在 CPU 端保留全屏像素。 */
class Snapshot {
public:
  Snapshot() = default;

  explicit Snapshot(ImagePtr texture) : texture_(std::move(texture)) {
  }

  explicit operator bool() const noexcept {
    return bool(texture_);
  }

  void reset() noexcept {
    texture_.reset();
  }

  void draw(Canvas *canvas, const Rect &dst, float opacity = 1.f) const {
    canvas->draw_image_rect(texture_, dst, opacity);
  }

  void draw_radial(
    Canvas *canvas,
    const Rect &dst,
    Point origin,
    float radius,
    bool outside = false
  ) const {
    canvas->draw_radial_image(texture_, dst, origin, radius, outside);
  }

private:
  ImagePtr texture_;
};

/** 与 capture 采用相同布局和覆盖层，返回仅供绘制的快照。需要保存或检查像素时使用 capture。 */
[[nodiscard]] Snapshot snapshot(WindowBase &host, Color background, float scale = 0.f);

/**
 * 捕获宿主的当前画面并保存为 PNG，覆盖已存在的文件。
 * @param host 控件树宿主
 * @param path 目标文件的 UTF-8 路径，父目录须已存在
 * @param background 清屏颜色
 * @param scale 每个逻辑像素占用的输出像素数，不大于 0 时取宿主当前的内容缩放
 * @return 是否写入成功
 */
[[nodiscard]] bool
save_capture(WindowBase &host, std::string_view path, Color background, float scale = 0.f);

} // namespace yuri::ui

namespace yuri::ui {

void advance(WindowBase &host) {
  profiling::frame_clock.update();
  if (host.animating()) {
    animation_manager->update_for(&host);
  }
}

void seek_animations(WindowBase &host, const double milliseconds) {
  if (!(milliseconds > 0.0)) {
    return;
  }
  profiling::frame_clock.now += static_cast<std::uint64_t>(std::llround(milliseconds * 1000.0));
  if (host.animating()) {
    animation_manager->update_for(&host);
  }
}

std::unique_ptr<rhi::OffscreenTarget>
render_snapshot(WindowBase &host, const Color background, const float scale) {
  const float density = scale > 0.f ? scale : host.scale();
  const auto width = static_cast<std::uint32_t>(std::lround(host.content_width() * density));
  const auto height = static_cast<std::uint32_t>(std::lround(host.content_height() * density));
  if (width == 0u || height == 0u) {
    return nullptr;
  }
  std::unique_ptr<rhi::OffscreenTarget> target;
  try {
    target = rhi::default_device().create_offscreen_target(width, height, 1);
  } catch (...) {
    return nullptr;
  }
  if (!target) {
    return nullptr;
  }

  host.content().update_layout();
  host.arrange_overlays();
  auto *const canvas = target->begin_frame();
  canvas->clear(background);
  canvas->save();
  canvas->scale(density, density);
  host.content().render(canvas);
  for (auto *const overlay : host.overlays()) {
    if (overlay->visible()) {
      overlay->render(canvas);
    }
  }
  canvas->restore();
  target->submit(false);
  return target;
}

Snapshot snapshot(WindowBase &host, const Color background, const float scale) {
  return Snapshot(rhi::OffscreenTarget::into_texture(render_snapshot(host, background, scale)));
}

ImagePtr capture(WindowBase &host, const Color background, const float scale) {
  auto target = render_snapshot(host, background, scale);
  return target ? target->read_image() : nullptr;
}

bool save_capture(
  WindowBase &host,
  const std::string_view path,
  const Color background,
  const float scale
) {
  const auto image = capture(host, background, scale);
  return image && image->save_png(path);
}

} // namespace yuri::ui
