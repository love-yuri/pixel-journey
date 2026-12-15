//
// Created by yuri on 2026/4/29.
//

export module yuri.ui.components:scroll_area;

import yuri.ui.core;
import yuri.ui.runtime;
import yuri.core;
import yuri.graphics;
import yuri.ui.animation;
import yuri.ui.layout.core;
import std;

using namespace yuri::graphics;
using namespace yuri::ui::animation;
using namespace yuri::profiling;
using namespace yuri::ui::layout;

export namespace yuri::ui::components {

/**
 * 滚动区域控件
 * 将子控件垂直堆叠，超出可见区域时支持鼠标滚轮滚动并显示滚动条
 * 子控件按期望高度排列，水平拉伸时使用扣除内边距和滚动条槽后的宽度。
 * 指针停在滚动条上时由滚动区域接管，拖动滑块不会传给内容。
 * 该控件由 ai 进行维护
 */
class ScrollArea : public MouseWidget {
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
  void paint(Canvas *canvas) override;

  /**
   * 裁剪并绘制滚动内容，在视口外单独绘制滚动条。
   * @param canvas 目标画布
   */
  void render(Canvas *canvas) override;

  /** 测量内容溢出、布局子控件并更新滚动范围。 */
  void layout_children() override;

  /** 当前是否正在拖动滚动条滑块。 */
  [[nodiscard]] bool is_thumb_dragging() const noexcept {
    return thumb_dragging_;
  }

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
  [[nodiscard]] float scroll_offset() const noexcept {
    return scroll_offset_;
  }

  // 获取最大滚动偏移量
  [[nodiscard]] float max_scroll() const noexcept {
    return std::max(0.f, content_height_ - height());
  }

protected:
  /** 测量包含内边距的内容尺寸，不含仅在溢出时出现的滚动条。 */
  [[nodiscard]] Size measure_content() const override;

  /**
   * 指针停在滚动条轨道及其间隔上时由滚动区域接管，不再下发给内容。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 指针在滚动条槽内时为真
   */
  bool intercept_children(float x, float y) override;

  /**
   * 在滑块上按下左键开始拖动，并终止进行中的滚动动画。
   * @param button 按下的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 开始拖动滑块时为真
   */
  bool on_mouse_press(MouseButton button, float x, float y) override;

  /**
   * 松开左键结束滑块拖动，滚动条进入延迟淡出。
   * @param button 松开的按键
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 结束拖动时为真
   */
  bool on_mouse_release(MouseButton button, float x, float y) override;

  /** 捕获丢失时终止拖动。 */
  void on_mouse_cancel(const MouseButton button) override {
    if (button == MouseButton::Left && thumb_dragging_) {
      thumb_dragging_ = false;
      schedule_scrollbar_fade_out();
    }
  }

  /**
   * 拖动滑块时让滚动位置跟随指针。
   * @param x 本控件坐标系下的横坐标
   * @param y 本控件坐标系下的纵坐标
   * @return 正在拖动滑块时为真
   */
  bool on_mouse_move(float x, float y) override;

  /**
   * 滚轮滚动内容。由内向外传播：内容先收到滚轮，本区域滚动到边界后把滚动交给外层。
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量
   * @return 滚动位置发生变化时为真，外层不再收到这次滚动
   */
  bool on_mouse_wheel(float delta_x, float delta_y) override;

private:
  class ScrollLayout;

  /** 获取扣除水平内边距和滚动条槽后的子控件视口。 */
  [[nodiscard]] Rect viewport_bounds() const noexcept;

  /** 获取本地滚动条轨道，内容未溢出或空间不足时为空。 */
  [[nodiscard]] Rect scrollbar_track() const noexcept;

  /**
   * 获取本地滚动条滑块，绘制和拖动使用同一几何。
   * @param track 非空的滚动条轨道
   */
  [[nodiscard]] Rect scrollbar_thumb(const Rect &track) const noexcept;

  void set_scroll_offset(float value);

  void set_scrollbar_feedback(float value) noexcept {
    scrollbar_t_ = value;
  }

  /** 平滑激活滚动条（变大变亮），并重置淡出计时 */
  void activate_scrollbar() noexcept;

  /** 取消等待中的淡出，包括已排入 UI 队列的回调。 */
  void cancel_scrollbar_fade_out() noexcept;

  /** 延迟结束后唤醒宿主，不为等待淡出而持续绘制。 */
  void schedule_scrollbar_fade_out() noexcept;

  Widget *viewport_;                                 // 固定视口，阻止命中滚动条槽内的内容
  Widget *content_ = nullptr;                        // 随滚动偏移移动的内容层
  Insets padding_;                                   // 滚动内容的内边距
  float content_height_ = 0;                         // 包含上下内边距的内容总高度
  float scroll_offset_ = 0;                          // 当前滚动偏移量
  float target_scroll_offset_ = 0;                   // 滚轮动画目标偏移量
  float scrollbar_t_ = 0;                            // 滚动条高亮强度
  bool thumb_dragging_ = false;                      // 是否正在拖动滑块
  std::optional<std::uint32_t> fade_timer_;          // 一次性淡出定时器
  std::shared_ptr<bool> fade_token_;                 // 仅当前交互对应的回调有效
  float thumb_drag_start_y_ = 0;                     // 拖动起始鼠标 y（视口坐标）
  float drag_start_scroll_ = 0;                      // 拖动起始 scroll_offset_
  static constexpr float kBarWidth = 4;              // 滚动条宽度（激活前后一致）
  static constexpr float kBarPadding = 4;            // 滚动条边距
  static constexpr float kMinThumbH = 24;            // 滑块最小高度
  static constexpr float kScrollSpeed = 40;          // 滚轮速度（像素/档）
  static constexpr float kSmoothScrollMs = 200.0f;   // 滚轮动画时长
  static constexpr float kActivateMs = 160.0f;       // 滚动条激活动画时长
  static constexpr std::uint64_t kFadeDelayMs = 360; // 停止交互后淡出延迟
  static constexpr float kFadeMs = 420.0f;           // 滚动条淡出时长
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
  [[nodiscard]] Size measure(const Widget &parent) const override;

  /** 行的上下边界均单调时可二分定位第一条可见行。 */
  [[nodiscard]] bool ordered() const noexcept {
    return ordered_;
  }

private:
  mutable bool ordered_ = false; // 由最近一次布局确定
};

void ScrollArea::ScrollLayout::apply(Widget &parent) const {
  ordered_ = true;
  float y = 0.f;
  bool first = true;
  for (auto *const child : parent.children()) {
    if (!child->visible()) {
      ordered_ = false;
      continue;
    }
    if (!first) y += spacing_;
    first = false;

    const auto desired = child->desired_size();
    const auto margin = child->margin();
    if (margin.top < 0 || margin.bottom < 0) ordered_ = false;
    const auto &constraints = child->size_constraints();
    const auto height = constraints.clamp_height(desired.height);
    const auto available_width = std::max(0.f, parent.width() - margin.left - margin.right);
    const auto alignment = child->horizontal_alignment();
    const auto preferred_width = std::min(desired.width, available_width);
    const auto width = constraints.clamp_width(
      alignment == HorizontalAlignment::Stretch ? available_width : preferred_width
    );
    const auto x = margin.left + calc_aligned_offset(alignment, available_width, width);
    child->apply_layout_geometry(Rect::make_xywh(x, y + margin.top, width, height));
    y += std::max(0.f, height + margin.top + margin.bottom);
  }
}

Size ScrollArea::ScrollLayout::measure(const Widget &parent) const {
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
    width = std::max(width, constraints.clamp_width(desired.width) + margin.left + margin.right);
    height += std::max(0.f, constraints.clamp_height(desired.height) + margin.top + margin.bottom);
  }
  return Size::make(width, height);
}

ScrollArea::ScrollArea(Widget *parent) : MouseWidget(parent) {
  viewport_ = new Widget(this);
  content_ = new Widget(viewport_);
  content_->set_layout(new ScrollLayout());
}

ScrollArea::~ScrollArea() {
  cancel_scrollbar_fade_out();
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

Size ScrollArea::measure_content() const {
  const auto content = content_->desired_size();
  return Size::make(
    content.width + padding_.left + padding_.right, content.height + padding_.top + padding_.bottom
  );
}

Rect ScrollArea::viewport_bounds() const noexcept {
  const auto track = scrollbar_track();
  const auto content_right = track.is_empty() ? width() : track.left - kBarPadding;
  const auto content_width = std::max(0.f, content_right - padding_.left - padding_.right);
  return Rect::make_xywh(padding_.left, 0.f, content_width, height());
}

Rect ScrollArea::scrollbar_track() const noexcept {
  const auto bar_width = std::min(kBarWidth, width() - kBarPadding);
  if (max_scroll() <= 0.f || bar_width <= 0.f || height() <= 0.f) return Rect::make_empty();
  return Rect::make_xywh(width() - kBarPadding - bar_width, 0.f, bar_width, height());
}

Rect ScrollArea::scrollbar_thumb(const Rect &track) const noexcept {
  const auto track_height = track.height();
  const auto natural_height = track_height * (track_height / content_height_);
  const auto thumb_height = std::min(track_height, std::max(kMinThumbH, natural_height));
  const auto thumb_y = (track_height - thumb_height) * (scroll_offset_ / max_scroll());
  return Rect::make_xywh(track.left, track.top + thumb_y, track.width(), thumb_height);
}

bool ScrollArea::intercept_children(const float x, const float y) {
  // 轨道与内容之间留出的间隔也由滚动区域接管，指针停在那里时不响应内容的点击
  const auto track = scrollbar_track();
  return !track.is_empty() && track.make_outset(kBarPadding, 0.f).contains(x, y);
}

bool ScrollArea::on_mouse_press(const MouseButton button, const float x, const float y) {
  const auto track = scrollbar_track();
  if (button != MouseButton::Left || thumb_dragging_ || track.is_empty()) return false;
  if (!scrollbar_thumb(track).contains(x, y)) return false;
  thumb_dragging_ = true;
  thumb_drag_start_y_ = y;
  // 终止进行中的滚轮动画和滚动条动画，拖动期间滚动位置只由滑块决定
  animation_manager->cancel(this);
  drag_start_scroll_ = scroll_offset_;
  target_scroll_offset_ = scroll_offset_;
  // 拖拽即时显示滚动条，并重置淡出计时
  cancel_scrollbar_fade_out();
  scrollbar_t_ = 1.0f;
  return true;
}

bool ScrollArea::on_mouse_release(const MouseButton button, float x, float y) {
  static_cast<void>(x);
  static_cast<void>(y);
  if (button != MouseButton::Left || !thumb_dragging_) return false;
  thumb_dragging_ = false;
  // 拖拽结束，进入延迟淡出阶段
  schedule_scrollbar_fade_out();
  return true;
}

bool ScrollArea::on_mouse_move(const float x, const float y) {
  if (!thumb_dragging_) return false;
  const auto track = scrollbar_track();
  if (track.is_empty()) return true;
  const auto travel = track.height() - scrollbar_thumb(track).height();
  if (travel <= 0.f) return true;
  const float dy = y - thumb_drag_start_y_;
  set_scroll_offset(drag_start_scroll_ + dy * max_scroll() / travel);
  target_scroll_offset_ = scroll_offset_;
  return true;
}

bool ScrollArea::on_mouse_wheel(const float delta_x, const float delta_y) {
  const float next = std::clamp(target_scroll_offset_ - delta_y * kScrollSpeed, 0.f, max_scroll());
  if (std::abs(next - target_scroll_offset_) <= 0.01f) {
    // 已经在滚动范围的边界上，把这次滚动交给外层的滚动区域
    return false;
  }

  // 目标在上一档的目标上累积；动画中途再次滚动时从当前位置重新过渡，不会跳变
  target_scroll_offset_ = next;
  start_animation<&ScrollArea::set_scroll_offset>(
    scroll_offset_, target_scroll_offset_, kSmoothScrollMs, CubicBezier::EaseOut()
  );

  activate_scrollbar();
  return true;
}

void ScrollArea::activate_scrollbar() noexcept {
  schedule_scrollbar_fade_out();
  // 平滑过渡高亮强度到 1；无条件启动可借助去重机制取消进行中的淡出动画
  start_animation<&ScrollArea::set_scrollbar_feedback>(
    scrollbar_t_, 1.0f, kActivateMs, CubicBezier::EaseOut()
  );
}

void ScrollArea::cancel_scrollbar_fade_out() noexcept {
  fade_token_.reset();
  if (fade_timer_) timer::cancel(*fade_timer_);
  fade_timer_.reset();
}

void ScrollArea::schedule_scrollbar_fade_out() noexcept {
  cancel_scrollbar_fade_out();
  fade_token_ = std::make_shared<bool>(true);
  fade_timer_ = timer::timeout(kFadeDelayMs, [this, token = std::weak_ptr(fade_token_)] {
    dispatcher.post([this, token] {
      if (token.expired()) return;
      fade_timer_.reset();
      if (thumb_dragging_ || !attached_window() || scrollbar_t_ <= 0.f) return;
      start_animation<&ScrollArea::set_scrollbar_feedback>(
        scrollbar_t_, 0.f, kFadeMs, CubicBezier::EaseInOut()
      );
    });
  });
}

void ScrollArea::paint(Canvas *canvas) {
  const auto track = scrollbar_track();
  if (track.is_empty()) return;
  const auto radius = track.width() / 2.f;
  // 拖拽时强制满强度，其余时刻跟随激活动画值
  const float active_t = std::max(scrollbar_t_, thumb_dragging_ ? 1.0f : 0.0f);

  Paint track_paint;
  track_paint.set_color(from_argb(static_cast<Channel>(30.0f + active_t * 28.0f), 128, 128, 128));
  track_paint.set_anti_alias(true);
  canvas->draw_round_rect(track, radius, radius, track_paint);

  Paint thumb_paint;
  thumb_paint.set_color(from_argb(static_cast<Channel>(112.0f + active_t * 76.0f), 128, 128, 128));
  thumb_paint.set_anti_alias(true);
  canvas->draw_round_rect(scrollbar_thumb(track), radius, radius, thumb_paint);
}

void ScrollArea::render(Canvas *canvas) {
  const auto viewport = viewport_->hit_test_bounds();
  const auto content_top = -content_->y();
  const auto content_bottom = content_top + viewport.height();

  canvas->save();
  canvas->translate(x_, y_);

  // 内容只在视口内绘制；即使子控件的最小宽度更大，也不会画进滚动条槽。
  canvas->save();
  canvas->clip_rect(viewport);
  canvas->translate(viewport.left, viewport.top + content_->y());

  // 仅绘制可见子控件（y 区间与视口有交集）
  const auto &rows = content_->children();
  const bool ordered = !content_->is_layout_dirty() && content_->layout<ScrollLayout>()->ordered();
  auto first = rows.begin();
  if (ordered) {
    first = std::partition_point(first, rows.end(), [content_top](const Widget *row) {
      return row->y() + row->height() <= content_top;
    });
  }
  for (auto it = first; it != rows.end(); ++it) {
    auto *child = *it;
    if (ordered && child->y() >= content_bottom) break;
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

  // 滚动条绘制在裁剪区域之外（不受 scroll offset 影响）
  paint(canvas);
  canvas->restore();
}

void ScrollArea::layout_children() {
  // 先确认是否溢出，子控件才能按预留滚动条槽后的宽度布局。
  const auto rows_height = content_->desired_size().height;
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
  // set_y 已同时请求重绘和重新命中。
  scroll_changed.emit(scroll_offset_);
}

} // namespace yuri::ui::components
