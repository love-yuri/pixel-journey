//
// Created by yuri on 2026/4/29.
//

export module yuri.ui.components:scroll_area;

import yuri.ui.core;
import yuri.core;
import yuri.skia.api;
import yuri.ui.animation;
import yuri.ui.layout.core;
import std;

using namespace skia;
using namespace ui::animation;
using namespace profiling;
using namespace ui::layout;

export namespace ui::components {

/**
 * 滚动区域控件
 * 将子控件垂直堆叠，超出可见区域时支持鼠标滚轮滚动并显示滚动条
 * 子控件按期望高度排列，水平拉伸时使用扣除内边距和滚动条槽后的宽度。
 * 该控件由 ai 进行维护
 */
class ScrollArea : public Widget {
public:
  /**
   * 创建垂直滚动区域。
   * @param parent 父控件，可为空
   */
  explicit ScrollArea(Widget *parent = nullptr);

  /** 取消尚未结束的滚动和滚动条动画，避免动画管理器继续访问已销毁的控件。 */
  ~ScrollArea() override;

  /**
   * 将条目挂到可滚动的内容层。
   * @param widget 由内容层接管的子控件
   */
  void add_widget(Widget *widget) override;

  /**
   * 绘制滚动条轨道和滑块。
   * @param canvas 已切换到控件本地坐标的画布
   */
  void paint(SkCanvas *canvas) override;

  /**
   * 裁剪并绘制滚动内容，在视口外单独绘制滚动条。
   * @param canvas 目标画布
   */
  void render(SkCanvas *canvas) override;

  /** 测量内容溢出、布局子控件并更新滚动范围。 */
  void layout_children() override;

  /** 获取内容的四边内边距。 */
  [[nodiscard]] Insets padding() const noexcept {
    return padding_;
  }

  /**
   * 设置四边相同的内边距。
   * @param padding 非负且有限的内边距
   */
  void set_padding(float padding) noexcept;

  /**
   * 设置内容内边距，上下内边距计入可滚动高度。
   * @param padding 各边均非负且有限的内边距
   */
  void set_padding(const Insets &padding) noexcept;

  /** 获取相邻可见子控件之间的间距。 */
  [[nodiscard]] float spacing() const noexcept;

  /**
   * 设置相邻可见子控件之间的间距。
   * @param spacing 非负且有限的间距
   */
  void set_spacing(float spacing) noexcept;

  // 滚动位置变化信号（参数为当前滚动偏移量）
  Signal<float> scroll_changed;

  // 获取当前滚动偏移量
  [[nodiscard]] float scroll_offset() const noexcept { return scroll_offset_; }

  // 获取最大滚动偏移量
  [[nodiscard]] float max_scroll() const noexcept {
    return std::max(0.f, content_height_ - height());
  }

protected:
  /** 测量包含内边距的内容尺寸，不含仅在溢出时出现的滚动条。 */
  [[nodiscard]] SkSize measure_content() const override;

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

  void on_mouse_move(float x, float y) override;
  void on_mouse_left_released(float x, float y) override;
  void on_mouse_wheel(float delta_x, float delta_y) override;

private:
  class ScrollLayout;

  /** 获取扣除水平内边距和滚动条槽后的子控件视口。 */
  [[nodiscard]] SkRect viewport_bounds() const noexcept;

  /** 获取本地滚动条轨道，内容未溢出或空间不足时为空。 */
  [[nodiscard]] SkRect scrollbar_track() const noexcept;

  /**
   * 获取本地滚动条滑块，绘制和拖动使用同一几何。
   * @param track 非空的滚动条轨道
   */
  [[nodiscard]] SkRect scrollbar_thumb(const SkRect &track) const noexcept;

  void set_scroll_offset(float value);
  void set_scrollbar_feedback(float value) noexcept { scrollbar_t_ = value; }

  /** 平滑激活滚动条（变大变亮），并重置淡出计时 */
  void activate_scrollbar() noexcept;

  /** 每帧检查并调度延迟淡出 */
  void schedule_scrollbar_fade_out() noexcept;

  Widget *viewport_;                               // 固定视口，阻止命中滚动条槽内的内容
  Widget *content_ = nullptr;                      // 随滚动偏移移动的内容层
  Insets padding_;                                 // 滚动内容的内边距
  float content_height_ = 0;                       // 包含上下内边距的内容总高度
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

/** 按约束后的期望尺寸垂直堆叠滚动内容。 */
class ScrollArea::ScrollLayout final : public Layout<Widget> {
public:
  /**
   * 在内容视口内依次排列可见子控件。
   * @param parent 此布局所属的内容层
   */
  void apply(Widget &parent) const override;

  /**
   * 汇总可见子控件的期望尺寸、外边距和间距。
   * @param parent 此布局所属的内容层
   * @return 不含滚动容器内边距的自然尺寸
   */
  [[nodiscard]] SkSize measure(const Widget &parent) const override;
};

void ScrollArea::ScrollLayout::apply(Widget &parent) const {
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
    const auto preferred_width = std::min(desired.width(), available_width);
    const auto width = constraints.clamp_width(
      alignment == HorizontalAlignment::Stretch ? available_width : preferred_width
    );
    const auto x = margin.left + calc_aligned_offset(alignment, available_width, width);
    child->apply_layout_geometry(SkRect::MakeXYWH(x, y + margin.top, width, height));
    y += std::max(0.f, height + margin.top + margin.bottom);
  }
}

SkSize ScrollArea::ScrollLayout::measure(const Widget &parent) const {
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
    height +=
      std::max(0.f, constraints.clamp_height(desired.height()) + margin.top + margin.bottom);
  }
  return SkSize::Make(width, height);
}

ScrollArea::ScrollArea(Widget *parent) : Widget(parent) {
  viewport_ = new Widget(this);
  content_ = new Widget(viewport_);
  content_->set_layout(new ScrollLayout());
}

ScrollArea::~ScrollArea() {
  animation_manager->cancel(this);
}

void ScrollArea::add_widget(Widget *widget) {
  if (content_) {
    content_->add_widget(widget);
  } else {
    Widget::add_widget(widget);
  }
}

void ScrollArea::set_padding(const float padding) noexcept {
  set_padding(Insets(padding));
}

void ScrollArea::set_padding(const Insets &padding) noexcept {
  if (padding_ == padding) return;
  padding_ = padding;
  mark_layout_dirty();
}

float ScrollArea::spacing() const noexcept {
  return content_->layout<ScrollLayout>()->spacing();
}

void ScrollArea::set_spacing(const float spacing) noexcept {
  content_->layout<ScrollLayout>()->set_spacing(spacing);
}

SkSize ScrollArea::measure_content() const {
  const auto content = content_->desired_size();
  return SkSize::Make(
    content.width() + padding_.left + padding_.right,
    content.height() + padding_.top + padding_.bottom
  );
}

SkRect ScrollArea::viewport_bounds() const noexcept {
  const auto track = scrollbar_track();
  const auto content_right = track.isEmpty() ? width() : track.left() - kBarPadding;
  const auto content_width = std::max(0.f, content_right - padding_.left - padding_.right);
  return SkRect::MakeXYWH(padding_.left, 0.f, content_width, height());
}

SkRect ScrollArea::scrollbar_track() const noexcept {
  const auto bar_width = std::min(kBarWidth, width() - kBarPadding);
  if (max_scroll() <= 0.f || bar_width <= 0.f || height() <= 0.f) return SkRect::MakeEmpty();
  return SkRect::MakeXYWH(width() - kBarPadding - bar_width, 0.f, bar_width, height());
}

SkRect ScrollArea::scrollbar_thumb(const SkRect &track) const noexcept {
  const auto track_height = track.height();
  const auto natural_height = track_height * (track_height / content_height_);
  const auto thumb_height = std::min(track_height, std::max(kMinThumbH, natural_height));
  const auto thumb_y = (track_height - thumb_height) * (scroll_offset_ / max_scroll());
  return SkRect::MakeXYWH(track.left(), track.top() + thumb_y, track.width(), thumb_height);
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

  const auto track = scrollbar_track();
  if (!track.isEmpty() && scrollbar_thumb(track).contains(x, y)) {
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
  Widget::mouse_left_pressed(x, y);
}

void ScrollArea::on_mouse_wheel(const float delta_x, const float delta_y) {
  const float next = std::clamp(target_scroll_offset_ - delta_y * kScrollSpeed, 0.f, max_scroll());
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

void ScrollArea::on_mouse_move(const float x, const float y) {
  if (!thumb_dragging_) return;
  const auto track = scrollbar_track();
  if (track.isEmpty()) return;
  const auto travel = track.height() - scrollbar_thumb(track).height();
  if (travel <= 0.f) return;
  const float dy = y - thumb_drag_start_y_;
  set_scroll_offset(drag_start_scroll_ + dy * max_scroll() / travel);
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
  if (thumb_dragging_ || scrollbar_track().isEmpty() || scrollbar_t_ <= 0.001f) {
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
  const auto track = scrollbar_track();
  if (track.isEmpty()) return;
  const auto radius = track.width() / 2.f;
  // 拖拽时强制满强度，其余时刻跟随激活动画值
  const float active_t = std::max(scrollbar_t_, thumb_dragging_ ? 1.0f : 0.0f);

  SkPaint track_paint;
  track_paint.setColor(ColorFromARGB(static_cast<U8CPU>(30.0f + active_t * 28.0f), 128, 128, 128));
  track_paint.setAntiAlias(true);
  canvas->drawRoundRect(track, radius, radius, track_paint);

  SkPaint thumb_paint;
  thumb_paint.setColor(ColorFromARGB(static_cast<U8CPU>(112.0f + active_t * 76.0f), 128, 128, 128));
  thumb_paint.setAntiAlias(true);
  canvas->drawRoundRect(scrollbar_thumb(track), radius, radius, thumb_paint);
}

void ScrollArea::render(SkCanvas *canvas) {
  const auto viewport = viewport_->hit_test_bounds();
  const auto content_top = -content_->y();
  const auto content_bottom = content_top + viewport.height();

  canvas->save();
  canvas->translate(x_, y_);

  // 内容只在视口内绘制；即使子控件的最小宽度更大，也不会画进滚动条槽。
  canvas->save();
  canvas->clipRect(viewport);
  canvas->translate(viewport.left(), viewport.top() + content_->y());

  // 仅绘制可见子控件（y 区间与视口有交集）
  for (const auto child : content_->children()) {
    if (!child->visible()) {
      continue;
    }
    const float cy = child->y();
    const float ch = child->height();
    if (cy + ch <= content_top || cy >= content_bottom) {
      continue;
    } // 完全不可见
    child->render(canvas);
  }

  canvas->restore();

  // 每帧检查是否需要启动延迟淡出
  schedule_scrollbar_fade_out();

  // 滚动条绘制在裁剪区域之外（不受 scroll offset 影响）
  paint(canvas);
  canvas->restore();
}

void ScrollArea::layout_children() {
  // 先确认是否溢出，子控件才能按预留滚动条槽后的宽度布局。
  const auto rows_height = content_->desired_size().height();
  content_height_ = padding_.top + rows_height + padding_.bottom;
  const float limit = max_scroll();
  scroll_offset_ = std::clamp(scroll_offset_, 0.f, limit);
  target_scroll_offset_ = std::clamp(target_scroll_offset_, 0.f, limit);

  viewport_->set_geometry(viewport_bounds());
  content_->resize(viewport_->width(), rows_height);
  content_->set_y(padding_.top - scroll_offset_);
  viewport_->update_layout();

  scroll_changed.emit(scroll_offset_);
}

void ScrollArea::set_scroll_offset(const float value) {
  const float next = std::clamp(value, 0.f, max_scroll());
  if (std::abs(scroll_offset_ - next) <= 0.01f) {
    return;
  }
  scroll_offset_ = next;
  content_->set_y(padding_.top - scroll_offset_);
  scroll_changed.emit(scroll_offset_);
}

} // namespace ui::components
