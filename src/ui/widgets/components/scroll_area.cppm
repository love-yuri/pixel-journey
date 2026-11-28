//
// Created by yuri on 2026/4/29.
//

export module yuri.ui.widgets:scroll_area;

import :base;
import yuri.core;
import yuri.skia.api;
import yuri.ui.animation;
import yuri.ui.layout.core;
import std;

using namespace skia;
using namespace ui::animation;
using namespace profiling;
using namespace ui::layout;

namespace {

/** 按约束后的期望尺寸垂直堆叠滚动内容。 */
class ScrollLayout final : public Layout<ui::widgets::Widget> {
public:
  /**
   * 按期望尺寸、外边距和间距依次排列可见子控件。
   * @param parent 滚动容器
   */
  void apply(ui::widgets::Widget &parent) const override;

  /**
   * 汇总可见内容的期望尺寸和外边距。
   * @param parent 滚动容器
   * @return 内容的自然尺寸
   */
  [[nodiscard]] SkSize measure(const ui::widgets::Widget &parent) const override;
};

void ScrollLayout::apply(ui::widgets::Widget &parent) const {
  float y = 0.f;
  bool first = true;
  for (auto *const child : parent.children()) {
    if (!child->visible()) continue;
    if (!first) y += spacing_;
    first = false;

    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto &constraints = child->size_constraints();
    const auto height = constraints.clamp_height(desired.height());
    const auto available_width = std::max(0.f, parent.width() - margin.left - margin.right);
    const auto alignment = child->horizontal_alignment();
    const auto width = constraints.clamp_width(
      alignment == HorizontalAlignment::Stretch ? available_width : desired.width()
    );
    const auto x = margin.left + calc_aligned_offset(alignment, available_width, width);
    child->apply_layout_geometry(SkRect::MakeXYWH(x, y + margin.top, width, height));
    y += std::max(0.f, height + margin.top + margin.bottom);
  }
}

SkSize ScrollLayout::measure(const ui::widgets::Widget &parent) const {
  float width = 0.f;
  float height = 0.f;
  bool first = true;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) continue;
    if (!first) height += spacing_;
    first = false;

    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto &constraints = child->size_constraints();
    width = std::max(width, constraints.clamp_width(desired.width()) + margin.left + margin.right);
    height += std::max(0.f, constraints.clamp_height(desired.height()) + margin.top + margin.bottom);
  }
  return SkSize::Make(width, height);
}

} // namespace

export namespace ui::widgets {

/**
 * 滚动区域控件
 * 将子控件垂直堆叠，超出可见区域时支持鼠标滚轮滚动并显示滚动条
 * 子控件按期望高度排列，水平拉伸的子控件使用视口宽度。
 */
class ScrollArea : public Widget {


public:
  explicit ScrollArea(Widget *parent = nullptr);

  /** 取消尚未结束的滚动和滚动条动画，避免动画管理器继续访问已销毁的控件。 */
  ~ScrollArea() override;

  void paint(SkCanvas *canvas) override;
  void render(SkCanvas *canvas) override;
  void layout_children() override;

  // 滚动位置变化信号（参数为当前滚动偏移量）
  Signal<float> scroll_changed;

  // 获取当前滚动偏移量
  [[nodiscard]] float scroll_offset() const noexcept { return scroll_offset_; }

  // 获取最大滚动偏移量
  [[nodiscard]] float max_scroll() const noexcept {
    return std::max(0.f, content_height_ - height());
  }

protected:
  /**
   * 分发视口内的移动事件，拖动滑块时只更新滚动位置。
   * @param x 视口内的横坐标
   * @param y 视口内的纵坐标
   */
  void mouse_move(float x, float y) override;

  /**
   * 优先处理滚动滑块的按下，其余情况交给控件树分发。
   * @param x 视口内的横坐标
   * @param y 视口内的纵坐标
   */
  void mouse_left_pressed(float x, float y) override;

  /**
   * 将视口坐标转换为滚动内容坐标，自身事件仍使用视口坐标。
   * @param x 视口内的横坐标
   * @param y 视口内的纵坐标
   * @return 应用滚动偏移后的内容坐标
   */
  [[nodiscard]] SkPoint mouse_content_position(float x, float y) const override;
  void on_mouse_move(float x, float y) override;
  void on_mouse_left_released(float x, float y) override;
  void on_mouse_wheel(float delta_x, float delta_y) override;

private:
  void set_scroll_offset(float value);
  void set_scrollbar_feedback(float value) noexcept { scrollbar_t_ = value; }

  /** 平滑激活滚动条（变大变亮），并重置淡出计时 */
  void activate_scrollbar() noexcept;

  /** 每帧检查并调度延迟淡出 */
  void schedule_scrollbar_fade_out() noexcept;

  float content_height_ = 0;                       // 内容总高度
  float scroll_offset_ = 0;                        // 当前滚动偏移量
  float target_scroll_offset_ = 0;                 // 滚轮动画目标偏移量
  float scrollbar_t_ = 0;                          // 滚动条高亮强度
  bool thumb_dragging_ = false;                    // 是否正在拖动滑块
  bool fading_out_ = false;                        // 滚动条是否正在淡出
  std::uint64_t last_interaction_time_ = 0;        // 最后一次交互时间（微秒）
  float thumb_drag_start_y_ = 0;                   // 拖动起始鼠标 y（视口坐标）
  float drag_start_scroll_ = 0;                    // 拖动起始 scroll_offset_
  static constexpr float kBarWidth = 4;            // 滚动条宽度（激活前后一致）
  static constexpr float kBarPadding = 4;          // 滚动条边距
  static constexpr float kMinThumbH = 24;          // 滑块最小高度
  static constexpr float kScrollSpeed = 40;        // 滚轮速度（像素/档）
  static constexpr float kSmoothScrollMs = 200.0f; // 滚轮动画时长
  static constexpr float kActivateMs = 160.0f;     // 滚动条激活动画时长
  static constexpr float kFadeDelayMs = 360.0f;    // 停止交互后淡出延迟
  static constexpr float kFadeMs = 420.0f;         // 滚动条淡出时长
};

ScrollArea::ScrollArea(Widget *parent) : Widget(parent) {
  set_layout(new ScrollLayout());
}

ScrollArea::~ScrollArea() {
  animation_manager->cancel(this);
}

void ScrollArea::mouse_move(const float x, const float y) {
  if (thumb_dragging_) {
    on_mouse_move(x, y);
    return;
  }
  Widget::mouse_move(x, y);
}

void ScrollArea::mouse_left_pressed(const float x, const float y) {
  if (!hovered_ || pressed_) return;

  // 视口坐标下检测是否命中滑块
  const float view_h = height();
  const float max_scroll = std::max(0.f, content_height_ - view_h);
  if (max_scroll > 0) {
    const float thumb_h = std::max(kMinThumbH, view_h * view_h / content_height_);
    const float scroll_pct = scroll_offset_ / max_scroll;
    const float thumb_y = scroll_pct * (view_h - thumb_h);
    const float bar_x = width() - kBarPadding - kBarWidth;
    if (y >= thumb_y && y <= thumb_y + thumb_h && x >= bar_x) {
      pressed_ = true;
      thumb_dragging_ = true;
      thumb_drag_start_y_ = y;
      // 终止进行中的滚轮动画和滚动条动画，拖动期间滚动位置只由滑块决定
      animation_manager->cancel(this);
      drag_start_scroll_ = scroll_offset_;
      target_scroll_offset_ = scroll_offset_;
      // 拖拽即时显示滚动条，并重置淡出计时
      fading_out_ = false;
      last_interaction_time_ = frame_clock.now;
      scrollbar_t_ = 1.0f;
      return; // 不转发给子控件
    }
  }
  Widget::mouse_left_pressed(x, y);
}

SkPoint ScrollArea::mouse_content_position(const float x, const float y) const {
  return SkPoint::Make(x, y + scroll_offset_);
}

void ScrollArea::on_mouse_wheel(const float delta_x, const float delta_y) {
  const float view_h = height();
  const float max_scroll = std::max(0.f, content_height_ - view_h);
  const float next = std::clamp(target_scroll_offset_ - delta_y * kScrollSpeed, 0.f, max_scroll);
  if (std::abs(next - target_scroll_offset_) <= 0.01f) {
    return;
  }

  // 目标在上一档的目标上累积；动画中途再次滚动时从当前位置重新过渡，不会跳变
  target_scroll_offset_ = next;
  start_animation<&ScrollArea::set_scroll_offset>(
    scroll_offset_, target_scroll_offset_, kSmoothScrollMs, CubicBezier::EaseOut()
  );

  activate_scrollbar();
}

void ScrollArea::on_mouse_move(const float x, float y) {
  if (!thumb_dragging_) return;
  const float view_h = height();
  const float thumb_h = std::max(kMinThumbH, view_h * view_h / content_height_);
  const float max_scroll = std::max(0.f, content_height_ - view_h);
  const float dy = y - thumb_drag_start_y_;
  set_scroll_offset(drag_start_scroll_ + dy * max_scroll / (view_h - thumb_h));
  target_scroll_offset_ = scroll_offset_;
  // 拖拽进行中，保持滚动条高亮并重置淡出计时
  fading_out_ = false;
  last_interaction_time_ = frame_clock.now;
}

void ScrollArea::on_mouse_left_released(float x, float y) {
  if (thumb_dragging_) {
    thumb_dragging_ = false;
    // 拖拽结束，进入延迟淡出阶段
    fading_out_ = false;
    last_interaction_time_ = frame_clock.now;
  }
}

void ScrollArea::activate_scrollbar() noexcept {
  // 取消正在进行的淡出
  fading_out_ = false;
  // 记录最后一次交互时刻，用于延迟淡出计时
  last_interaction_time_ = frame_clock.now;

  // 平滑过渡高亮强度到 1；无条件启动可借助去重机制取消进行中的淡出动画
  start_animation<&ScrollArea::set_scrollbar_feedback>(
    scrollbar_t_, 1.0f, kActivateMs, CubicBezier::EaseOut());
}

void ScrollArea::schedule_scrollbar_fade_out() noexcept {
  // 拖拽中、已不可滚动或滚动条本就隐藏时不参与淡出调度
  if (thumb_dragging_ || content_height_ <= height() || scrollbar_t_ <= 0.001f) {
    return;
  }

  // 已在淡出，等待动画自行结束
  if (fading_out_) {
    return;
  }

  // 距离最后一次交互超过延迟阈值，启动淡出
  const auto elapsed_us = frame_clock.now - last_interaction_time_;
  if (elapsed_us >= static_cast<std::uint64_t>(kFadeDelayMs * 1000.0f)) {
    fading_out_ = true;
    start_animation<&ScrollArea::set_scrollbar_feedback>(
      scrollbar_t_, 0.0f, kFadeMs, CubicBezier::EaseInOut());
  }
}

void ScrollArea::paint(SkCanvas *canvas) {
  const float view_h = height();
  if (content_height_ <= view_h) return; // 内容未超出，不绘制滚动条

  const float thumb_h = std::max(kMinThumbH, view_h * view_h / content_height_);
  const float max_scroll = content_height_ - view_h;
  const float scroll_pct = max_scroll > 0 ? scroll_offset_ / max_scroll : 0;
  const float thumb_y = scroll_pct * (view_h - thumb_h);
  // 拖拽时强制满强度，其余时刻跟随激活动画值
  const float active_t = std::max(scrollbar_t_, thumb_dragging_ ? 1.0f : 0.0f);
  // 激活前后宽度保持一致，避免变形突兀
  const float bar_w = kBarWidth;
  const float active_bar_x = width() - kBarPadding - bar_w;

  SkPaint track_paint;
  track_paint.setColor(ColorFromARGB(static_cast<U8CPU>(30.0f + active_t * 28.0f), 128, 128, 128));
  track_paint.setAntiAlias(true);
  canvas->drawRoundRect(SkRect::MakeXYWH(active_bar_x, 0, bar_w, view_h), bar_w / 2, bar_w / 2,
                        track_paint);

  SkPaint thumb_paint;
  thumb_paint.setColor(ColorFromARGB(static_cast<U8CPU>(112.0f + active_t * 76.0f), 128, 128, 128));
  thumb_paint.setAntiAlias(true);
  canvas->drawRoundRect(SkRect::MakeXYWH(active_bar_x, thumb_y, bar_w, thumb_h), bar_w / 2,
                        bar_w / 2, thumb_paint);
}

void ScrollArea::render(SkCanvas *canvas) {
  const float view_w = width();
  const float view_h = height();

  canvas->save();
  canvas->translate(x_, y_);

  // 裁剪可见区域
  canvas->clipRect(SkRect::MakeWH(view_w, view_h));

  // 应用滚动偏移
  canvas->translate(0, -scroll_offset_);

  // 仅绘制可见子控件（y 区间与视口有交集）
  for (const auto child : children_) {
    if (!child->visible()) {
      continue;
    }
    const float cy = child->y();
    const float ch = child->height();
    if (cy + ch <= scroll_offset_ || cy >= scroll_offset_ + view_h) {
      continue;
    } // 完全不可见
    child->render(canvas);
  }

  canvas->restore();

  // 每帧检查是否需要启动延迟淡出
  schedule_scrollbar_fade_out();

  // 滚动条绘制在裁剪区域之外（不受 scroll offset 影响）
  canvas->save();
  canvas->translate(x_, y_);
  paint(canvas);
  canvas->restore();
}

void ScrollArea::layout_children() {
  Widget::layout_children();

  // 记录内容总高度并重新钳制滚动偏移（可能因窗口 resize 而变化）
  content_height_ = layout_ ? layout_->measure(*this).height() : 0.f;
  const float max_scroll = std::max(0.f, content_height_ - height());
  scroll_offset_ = std::clamp(scroll_offset_, 0.f, max_scroll);
  target_scroll_offset_ = std::clamp(target_scroll_offset_, 0.f, max_scroll);

  scroll_changed.emit(scroll_offset_);

}

void ScrollArea::set_scroll_offset(const float value) {
  const float max_scroll = std::max(0.f, content_height_ - height());
  const float next = std::clamp(value, 0.f, max_scroll);
  if (std::abs(scroll_offset_ - next) <= 0.01f) {
    return;
  }
  scroll_offset_ = next;
  scroll_changed.emit(scroll_offset_);
}

} // namespace ui::widgets
