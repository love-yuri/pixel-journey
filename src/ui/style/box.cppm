//
// StyleBox 宿主控件：状态切换、过渡与关键帧生命周期管理。
//

export module yuri.ui.style:box;

import std;
import yuri.graphics;
import yuri.ui.core;
import yuri.ui.layout.core;
import yuri.ui.animation;
import yuri.profiling;
import yuri.platform;
import :types;
import :runtime;
import :render;

export namespace yuri::ui::style {

using graphics::Rect;
using graphics::Size;

/**
 * 统一原生样式宿主控件：只挂载一个内容子控件，绘制阴影、背景、边框、伪元素，
 * 处理状态样式、过渡、关键帧动画、伪元素、裁剪和视觉变换。
 *
 * 布局失效与绘制失效分离：状态变化只触发重绘或过渡动画，不重新布局。
 */
class StyleBox final : public MouseWidget {
public:
  /**
   * 创建样式容器。
   * @param parent 父控件，可为空
   */
  explicit StyleBox(Widget *parent = nullptr);

  ~StyleBox() override;

  /**
   * 订阅未被子控件消费的左键点击。
   * @param callback 空回调恢复鼠标穿透
   */
  void set_on_click(std::function<void()> callback);

  /**
   * 应用样式。会替换原有动画与过渡，并重新测量布局。
   * @param style 样式描述
   */
  void set_style(const Style &style);

  /** 仅修改普通态的视觉属性，保留正在运行的关键帧，从当前显示值开始过渡。 */
  void set_normal_background(graphics::Color value);
  void set_normal_radius(float value);
  void set_normal_transform(const Transform &value);
  void set_normal_opacity(float value);
  void set_normal_brightness(float value);
  /** 内边距只影响测量，不重启动画。 */
  void set_content_padding(const layout::Insets &value);

  /** 获取当前样式。 */
  [[nodiscard]] const Style &style() const noexcept;

  /** 获取内容区域（扣除内边距后的本地坐标）。 */
  [[nodiscard]] Rect content_bounds() const noexcept;

  /** 子控件水平对齐方式，来自 justify-content / 默认拉伸。 */
  [[nodiscard]] layout::HorizontalAlignment child_horizontal_alignment() const noexcept;

  /** 子控件垂直对齐方式，来自 align-items / 默认拉伸。 */
  [[nodiscard]] layout::VerticalAlignment child_vertical_alignment() const noexcept;

  /** 绘制完整样式与子控件。 */
  void render(graphics::Canvas *canvas) override;

  /** 禁用时同步交互状态。 */
  void set_enabled(bool value) override;

  /** 测量内容尺寸，包含内边距。 */
  [[nodiscard]] Size measure_content() const override;

protected:
  void on_mouse_enter(float x, float y) override;
  void on_mouse_leave(float x, float y) override;
  bool on_mouse_press(platform::MouseButton button, float x, float y) override;
  bool on_mouse_release(platform::MouseButton button, float x, float y) override;
  void on_mouse_cancel(platform::MouseButton button) override;

private:
  friend void refresh_style_debug_state(Widget &root);

  struct Impl;
  std::unique_ptr<Impl> impl_;

  /** 调试状态修改后重新同步交互样式。 */
  void sync_debug_state();
};

/** 调试快照：对控件树内全部 StyleBox 重新应用当前调试状态。 */
void refresh_style_debug_state(Widget &root);

} // namespace yuri::ui::style

namespace yuri::ui::style {

using namespace detail;

namespace {

/** 全局样式调试状态存储。 */
std::optional<DebugState> &debug_state_storage() {
  static std::optional<DebugState> state;
  return state;
}

} // namespace

void set_style_debug_state(const std::optional<DebugState> state) {
  debug_state_storage() = state;
}

std::optional<DebugState> style_debug_state() {
  return debug_state_storage();
}

/** 统一原生样式宿主的内部状态。 */
struct StyleBox::Impl {
  std::function<void()> click;     // 可选的点击处理函数
  StyleBox *owner = nullptr;       // 所属控件
  std::unique_ptr<Style> style;    // 当前样式
  bool hovered = false;            // 指针悬停
  bool pressed = false;            // 左键按下
  bool reduced_motion = false;     // 系统减少动态效果
  VisualState host_displayed {};   // 当前显示的宿主视觉状态
  VisualState before_displayed {}; // 当前显示的 ::before 状态
  VisualState after_displayed {};  // 当前显示的 ::after 状态
  VisualState pending_host {};     // 状态变化前显示的宿主状态
  VisualState pending_before {};   // 状态变化前显示的 ::before
  VisualState pending_after {};    // 状态变化前显示的 ::after

  struct TransitionRun {
    bool active = false;        // 是否正在过渡
    std::uint64_t start_us = 0; // 过渡起始时间
    std::uint64_t now_us = 0;   // 当前采样时间
    float max_total_ms = 0.0f;  // 最长属性总时长
    VisualState host_from {};
    VisualState host_to {};
    VisualState before_from {};
    VisualState before_to {};
    VisualState after_from {};
    VisualState after_to {};
    TimingTable host_timing {};
    TimingTable before_timing {};
    TimingTable after_timing {};
  };

  struct AnimationRun {
    char tag = 0;                      // 动画目标标识
    Animation spec {};                 // 动画描述
    bool running = false;              // 驱动是否已注册
    bool paused = false;               // 是否暂停
    bool finished = false;             // 有限动画是否已结束
    std::uint64_t elapsed_base_us = 0; // 驱动启动前的累计时间
    std::uint64_t driver_start_us = 0; // 本次驱动启动时间
    std::uint64_t last_now_us = 0;     // 最近采样时间
  };

  TransitionRun transition {};
  char transition_tag = 0;                // 过渡驱动标识
  std::vector<AnimationRun> animations;   // 动画运行时状态
  std::vector<detail::KeySample> samples; // 每帧复用的采样结果

  /** 当前交互状态标记。 */
  [[nodiscard]] ActiveFlags flags() const noexcept {
    ActiveFlags result {
      .hovered = hovered,
      .pressed = pressed,
      .disabled = !owner->enabled(),
    };
    if (const auto debug = style_debug_state()) {
      switch (*debug) {
        case DebugState::Normal: result = {}; break;
        case DebugState::Hover:
          result = { .hovered = true, .pressed = false, .disabled = false };
          break;
        case DebugState::Active:
          result = { .hovered = true, .pressed = true, .disabled = false };
          break;
        case DebugState::Disabled:
          result = { .hovered = false, .pressed = false, .disabled = true };
          break;
      }
    }
    return result;
  }

  /** 释放全部动画驱动。 */
  void stop_all() noexcept {
    animation_manager->stop({ this, &transition_tag });
    transition.active = false;
    for (auto &run : animations) {
      animation_manager->stop({ this, &run.tag });
      run.running = false;
    }
  }

  /** 暂停或恢复关键帧驱动以匹配当前交互状态。 */
  void sync_animation_pause() {
    if (!style) {
      return;
    }
    ActiveFlags active = flags();
    bool should_pause = resolve_animation_paused(*style, active);
    if (reduced_motion && style->reduced_motion_disable_animation) {
      should_pause = true;
    }
    const std::uint64_t now = profiling::frame_clock.now;
    for (auto &run : animations) {
      if (!run.spec.active) {
        continue;
      }
      if (should_pause && !run.paused) {
        if (run.running) {
          run.elapsed_base_us += now >= run.driver_start_us ? now - run.driver_start_us : 0;
          animation_manager->stop({ this, &run.tag });
          run.running = false;
        }
        run.paused = true;
      } else if (!should_pause && run.paused && !run.finished) {
        run.paused = false;
        if (owner->attached_window() != nullptr) {
          start_animation_driver(run, now);
        }
      }
    }
  }

  /** 注册一个关键帧动画驱动。 */
  void start_animation_driver(AnimationRun &run, const std::uint64_t now) {
    run.running = true;
    run.driver_start_us = now;
    run.last_now_us = now;
    auto *self = this;
    animation_manager->start(
      std::make_unique<CallbackAnimation>(
        animation::AnimationTarget { self, &run.tag },
        [self, &run](const std::uint64_t tick_now) {
          run.last_now_us = tick_now;
          const std::uint64_t elapsed_us =
            run.elapsed_base_us
            + (tick_now >= run.driver_start_us ? tick_now - run.driver_start_us : 0);
          if (run.spec.duration_ms > 0.0f && run.spec.iterations >= 0) {
            const float total_ms = run.spec.duration_ms * static_cast<float>(run.spec.iterations);
            if (static_cast<float>(elapsed_us) / 1000.0f >= run.spec.delay_ms + total_ms) {
              run.finished = true;
              run.running = false;
              return true;
            }
          }
          self->evaluate(tick_now);
          return false;
        }
      ),
      frame_sink(*owner),
      owner
    );
  }

  /** 控件挂载或首次绘制时补启动尚未运行的循环动画。 */
  void ensure_animations_started() {
    if (owner->attached_window() == nullptr || !style) {
      return;
    }
    const std::uint64_t now = profiling::frame_clock.now;
    sync_animation_pause();
    for (auto &run : animations) {
      if (run.spec.active && !run.running && !run.paused && !run.finished) {
        start_animation_driver(run, now);
      }
    }
  }

  /** 重新计算并保存当前显示的视觉状态。 */
  void evaluate(const std::uint64_t now_us) {
    if (!style) {
      return;
    }
    ActiveFlags active = flags();
    VisualState host_target = resolve_host(*style, active);
    VisualState before_target;
    VisualState after_target;
    if (style->before_decoration.present) {
      before_target = resolve_decoration(style->before_decoration, active);
    }
    if (style->after_decoration.present) {
      after_target = resolve_decoration(style->after_decoration, active);
    }

    VisualState host = host_target;
    VisualState before = before_target;
    VisualState after = after_target;
    if (transition.active) {
      if (reduced_motion && style->reduced_motion_disable_transition) {
        transition.active = false;
      } else {
        const std::uint64_t elapsed_us =
          now_us >= transition.start_us ? now_us - transition.start_us : 0;
        host = blend_visual(
          transition.host_from, transition.host_to, transition.host_timing, elapsed_us
        );
        before = blend_visual(
          transition.before_from, transition.before_to, transition.before_timing, elapsed_us
        );
        after = blend_visual(
          transition.after_from, transition.after_to, transition.after_timing, elapsed_us
        );
      }
    }

    // 关键帧动画优先于状态样式；暂停时释放属性，由状态样式与过渡接管。
    for (auto &run : animations) {
      detail::KeySample &sample = samples[static_cast<std::size_t>(&run - animations.data())];
      const std::uint64_t elapsed_us =
        run.running ?
          run.elapsed_base_us + (now_us >= run.driver_start_us ? now_us - run.driver_start_us : 0) :
          run.elapsed_base_us;
      detail::sample_keyframes(run.spec, elapsed_us, run.paused, run.finished, sample);
      if (!sample.has_transform && !sample.has_opacity && !sample.has_brightness) {
        continue;
      }
      if (sample.has_transform) {
        host.transform = sample.transform;
      }
      if (sample.has_opacity) {
        host.opacity = sample.opacity;
      }
      if (sample.has_brightness) {
        host.brightness = sample.brightness;
      }
    }

    host_displayed = std::move(host);
    before_displayed = std::move(before);
    after_displayed = std::move(after);
  }

  /** 状态变化前记录当前显示状态。 */
  void before_flags_change() {
    evaluate(profiling::frame_clock.now);
    pending_host = host_displayed;
    pending_before = before_displayed;
    pending_after = after_displayed;
  }

  /** 状态变化后启动差异过渡并更新暂停状态。 */
  void after_flags_change() {
    if (!style) {
      return;
    }
    sync_animation_pause();
    animation_manager->stop({ this, &transition_tag });
    transition.active = false;
    if (!(reduced_motion && style->reduced_motion_disable_transition)) {
      ActiveFlags active = flags();
      VisualState host_target = resolve_host(*style, active);
      VisualState before_target;
      VisualState after_target;
      if (style->before_decoration.present) {
        before_target = resolve_decoration(style->before_decoration, active);
      }
      if (style->after_decoration.present) {
        after_target = resolve_decoration(style->after_decoration, active);
      }
      TimingTable host_timing {};
      TimingTable before_timing {};
      TimingTable after_timing {};
      fill_timings(style->transitions, host_timing);
      fill_timings(style->before_decoration.transitions, before_timing);
      fill_timings(style->after_decoration.transitions, after_timing);
      const auto apply_overrides = [this, active](TimingTable &table) {
        const auto apply = [&table](const StateStyle &state) {
          for (auto &entry : table) {
            if (!entry) {
              continue;
            }
            if (state.transition_duration) {
              entry->duration_ms = *state.transition_duration;
            }
            if (state.transition_delay) {
              entry->delay_ms = *state.transition_delay;
            }
          }
        };
        if (active.hovered) {
          apply(this->style->hover_state);
        }
        if (active.pressed) {
          apply(this->style->active_state);
        }
        if (active.disabled) {
          apply(this->style->disabled_state);
        }
      };
      apply_overrides(host_timing);
      apply_overrides(before_timing);
      apply_overrides(after_timing);
      const float max_ms = std::max(
        {
          max_timing_ms(host_timing),
          max_timing_ms(before_timing),
          max_timing_ms(after_timing),
        }
      );
      const bool differs =
        !near_visual(pending_host, host_target) || !near_visual(pending_before, before_target)
        || !near_visual(pending_after, after_target);
      if (max_ms > 0.0f && differs) {
        transition.active = true;
        transition.start_us = profiling::frame_clock.now;
        transition.now_us = transition.start_us;
        transition.max_total_ms = max_ms;
        transition.host_from = pending_host;
        transition.host_to = host_target;
        transition.before_from = pending_before;
        transition.before_to = before_target;
        transition.after_from = pending_after;
        transition.after_to = after_target;
        transition.host_timing = host_timing;
        transition.before_timing = before_timing;
        transition.after_timing = after_timing;
        auto *self = this;
        animation_manager->start(
          std::make_unique<CallbackAnimation>(
            animation::AnimationTarget { self, &transition_tag },
            [self](const std::uint64_t now) {
              self->transition.now_us = now;
              const float elapsed_ms =
                static_cast<float>(
                  now >= self->transition.start_us ? now - self->transition.start_us : 0
                )
                / 1000.0f;
              if (elapsed_ms >= self->transition.max_total_ms) {
                self->transition.active = false;
                self->evaluate(now);
                return true;
              }
              self->evaluate(now);
              return false;
            }
          ),
          frame_sink(*owner),
          owner
        );
      }
    }
    evaluate(profiling::frame_clock.now);
    owner->request_repaint();
  }

  /** 首次绑定发生在布局之前，直接写入初值，避免从错误的初始状态滑入。 */
  template <typename Update>
  void change_normal(Update update) {
    const bool live = owner->width() > 0 && owner->height() > 0 && owner->attached_window();
    if (live) {
      before_flags_change();
    }
    update(style->normal());
    if (live) {
      reduced_motion = prefers_reduced_motion();
      after_flags_change();
    } else {
      evaluate(profiling::frame_clock.now);
      owner->request_repaint();
    }
  }

  /** 重置所有显示状态并启动关键帧驱动。 */
  void reset_visual() {
    stop_all();
    reduced_motion = prefers_reduced_motion();
    samples.clear();
    animations.clear();
    transition.active = false;
    if (!style) {
      host_displayed = VisualState {};
      before_displayed = VisualState {};
      after_displayed = VisualState {};
      return;
    }
    animations.reserve(style->animations.size());
    samples.reserve(style->animations.size());
    for (const auto &spec : style->animations) {
      if (!spec.active) {
        continue;
      }
      animations.push_back(AnimationRun { .spec = spec });
      samples.emplace_back();
    }
    if (owner->attached_window() != nullptr) {
      const std::uint64_t now = profiling::frame_clock.now;
      for (auto &run : animations) {
        start_animation_driver(run, now);
      }
    }
    ActiveFlags active = flags();
    host_displayed = resolve_host(*style, active);
    before_displayed = style->before_decoration.present ?
                         resolve_decoration(style->before_decoration, active) :
                         VisualState {};
    after_displayed = style->after_decoration.present ?
                        resolve_decoration(style->after_decoration, active) :
                        VisualState {};
    sync_animation_pause();
    evaluate(profiling::frame_clock.now);
  }
};

/** 在内容区域中排列唯一（或全部）子控件。 */
class StyleBoxLayout final : public layout::Layout<Widget> {
public:
  void apply(Widget &parent) const override;
  [[nodiscard]] Size measure(const Widget &parent) const override;
};

void StyleBoxLayout::apply(Widget &parent) const {
  const auto &box = static_cast<const StyleBox &>(parent);
  const Rect area = box.content_bounds();
  const auto horizontal_mode = box.child_horizontal_alignment();
  const auto vertical_mode = box.child_vertical_alignment();
  for (auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto margin = child->margin();
    const auto desired = child->desired_size();
    const auto &constraints = child->size_constraints();
    const float available_width = std::max(0.0f, area.width() - margin.left - margin.right);
    const float available_height = std::max(0.0f, area.height() - margin.top - margin.bottom);
    const float width = horizontal_mode == layout::HorizontalAlignment::Stretch ?
                          available_width :
                          std::min(desired.width, available_width);
    const float height = vertical_mode == layout::VerticalAlignment::Stretch ?
                           available_height :
                           std::min(desired.height, available_height);
    const float child_width = constraints.clamp_width(width);
    const float child_height = constraints.clamp_height(height);
    const float offset_x =
      horizontal_mode == layout::HorizontalAlignment::Center ?
        (available_width - child_width) * 0.5f :
      horizontal_mode == layout::HorizontalAlignment::Right ?
        available_width - child_width :
        0.0f;
    const float offset_y =
      vertical_mode == layout::VerticalAlignment::Center ?
        (available_height - child_height) * 0.5f :
      vertical_mode == layout::VerticalAlignment::Bottom ?
        available_height - child_height :
        0.0f;
    child->apply_layout_geometry(
      Rect::make_xywh(
        area.left + margin.left + offset_x,
        area.top + margin.top + offset_y,
        child_width,
        child_height
      )
    );
  }
}

Size StyleBoxLayout::measure(const Widget &parent) const {
  auto size = Size::make_empty();
  for (const auto *const child : parent.children()) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    size.set(
      std::max(size.width, desired.width + margin.left + margin.right),
      std::max(size.height, desired.height + margin.top + margin.bottom)
    );
  }
  return size;
}

StyleBox::StyleBox(Widget *parent) : MouseWidget(parent), impl_(std::make_unique<Impl>()) {
  impl_->owner = this;
  impl_->style = std::make_unique<Style>();
  set_layout(new StyleBoxLayout());
}

StyleBox::~StyleBox() {
  if (impl_) {
    impl_->stop_all();
  }
}

void StyleBox::set_style(const Style &style) {
  impl_->stop_all();
  impl_->style = std::make_unique<Style>(style);
  if (impl_->style->cursor_value) {
    set_cursor(impl_->style->cursor_value);
  } else {
    set_cursor(std::nullopt);
  }
  impl_->reset_visual();
  mark_layout_dirty();
  request_repaint();
}

void StyleBox::set_normal_background(graphics::Color value) {
  if (impl_->style->base.bg == value && !impl_->style->base.bg_gradient) {
    return;
  }
  impl_->change_normal([value](StateStyle &state) {
    state.background(value);
  });
}

void StyleBox::set_normal_radius(float value) {
  if (impl_->style->base.radius_px == value) {
    return;
  }
  impl_->change_normal([value](StateStyle &state) {
    state.radius(value);
  });
}

void StyleBox::set_normal_transform(const Transform &value) {
  if (impl_->style->base.tf == value) {
    return;
  }
  impl_->change_normal([&](StateStyle &state) {
    state.transform(value);
  });
}

void StyleBox::set_normal_opacity(float value) {
  if (impl_->style->base.alpha == value) {
    return;
  }
  impl_->change_normal([value](StateStyle &state) {
    state.opacity(value);
  });
}

void StyleBox::set_normal_brightness(float value) {
  if (impl_->style->base.bright == value) {
    return;
  }
  impl_->change_normal([value](StateStyle &state) {
    state.brightness(value);
  });
}

void StyleBox::set_content_padding(const layout::Insets &value) {
  impl_->style->padding(value);
  mark_layout_dirty();
  request_repaint();
}

const Style &StyleBox::style() const noexcept {
  return *impl_->style;
}

Rect StyleBox::content_bounds() const noexcept {
  const auto &padding = impl_->style->padding_value;
  return Rect::make_xywh(
    padding.left,
    padding.top,
    std::max(0.0f, width_ - padding.left - padding.right),
    std::max(0.0f, height_ - padding.top - padding.bottom)
  );
}

layout::HorizontalAlignment StyleBox::child_horizontal_alignment() const noexcept {
  return impl_->style->justify_value;
}

layout::VerticalAlignment StyleBox::child_vertical_alignment() const noexcept {
  return impl_->style->align_value;
}

Size StyleBox::measure_content() const {
  auto content = Size::make_empty();
  for (const auto *const child : children_) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    content.set(
      std::max(content.width, desired.width + margin.left + margin.right),
      std::max(content.height, desired.height + margin.top + margin.bottom)
    );
  }
  const auto &padding = impl_->style->padding_value;
  return Size::make(
    content.width + padding.left + padding.right, content.height + padding.top + padding.bottom
  );
}

void StyleBox::sync_debug_state() {
  if (!impl_) {
    return;
  }
  impl_->before_flags_change();
  impl_->after_flags_change();
}

void refresh_style_debug_state(Widget &root) {
  if (auto *const box = dynamic_cast<StyleBox *>(&root)) {
    box->sync_debug_state();
  }
  for (auto *const child : root.children()) {
    if (child != nullptr) {
      refresh_style_debug_state(*child);
    }
  }
}

void StyleBox::set_enabled(const bool value) {
  if (enabled_ == value) {
    return;
  }
  if (impl_->style) {
    impl_->before_flags_change();
  }
  MouseWidget::set_enabled(value);
  if (impl_->style) {
    impl_->after_flags_change();
  }
}

void StyleBox::set_on_click(std::function<void()> callback) {
  impl_->click = std::move(callback);
  set_cursor(impl_->click ? std::optional { CursorShape::Hand } : std::nullopt);
}

void StyleBox::on_mouse_enter(const float, const float) {
  if (impl_->hovered) {
    return;
  }
  impl_->before_flags_change();
  impl_->hovered = true;
  impl_->after_flags_change();
}

void StyleBox::on_mouse_leave(const float, const float) {
  if (!impl_->hovered) {
    return;
  }
  impl_->before_flags_change();
  impl_->hovered = false;
  impl_->after_flags_change();
}

bool StyleBox::on_mouse_press(const platform::MouseButton button, const float, const float) {
  if (button != platform::MouseButton::Left || !enabled_) {
    return false;
  }
  if (!impl_->pressed) {
    impl_->before_flags_change();
    impl_->pressed = true;
    impl_->after_flags_change();
  }
  return static_cast<bool>(impl_->click);
}

bool StyleBox::on_mouse_release(const platform::MouseButton button, const float, const float) {
  if (button != platform::MouseButton::Left) {
    return false;
  }
  if (impl_->pressed) {
    impl_->before_flags_change();
    impl_->pressed = false;
    impl_->after_flags_change();
    if (enabled_ && is_hovered() && impl_->click) {
      // 点击可以切走当前页面并销毁自身，调用期间独立持有回调。
      const auto invoke = impl_->click;
      invoke();
      return true;
    }
  }
  return false;
}

void StyleBox::on_mouse_cancel(const platform::MouseButton button) {
  if (button != platform::MouseButton::Left || !impl_->pressed) {
    return;
  }
  impl_->before_flags_change();
  impl_->pressed = false;
  impl_->after_flags_change();
}

void StyleBox::render(graphics::Canvas *const canvas) {
  if (!visible()) {
    return;
  }
  impl_->ensure_animations_started();
  impl_->evaluate(profiling::frame_clock.now);

  const auto &style = *impl_->style;
  const VisualState &host = impl_->host_displayed;
  const Rect bounds = Rect::make_wh(width_, height_);
  const float dpr = std::max(0.25f, canvas->total_matrix().uniform_scale());

  // CSS opacity 作用于合成后的整棵子树，避免背景与子控件重叠处重复叠加透明度。
  // 无透明度变化时不创建离屏图层，简单叶节点直接折算颜色。
  const bool group =
    host.opacity < .9999f
    && (!children_.empty() || style.before_decoration.present || style.after_decoration.present);
  const float alpha = group ? 1.f : host.opacity;
  const auto count = canvas->save();
  canvas->translate(x_, y_);
  detail::apply_css_transform(*canvas, bounds, host.transform);
  if (group) {
    canvas->save_layer_alpha(host.opacity);
  }
  detail::draw_host_surface(*canvas, bounds, host, dpr, alpha);

  const bool clip_content = style.overflow_value;
  if (clip_content) {
    canvas->save();
    if (host.radius > 0.0f) {
      canvas->clip_rrect(graphics::RRect::make_rect_xy(bounds, host.radius, host.radius));
    } else {
      canvas->clip_rect(bounds);
    }
  }

  detail::draw_decoration(
    *canvas, style.before_decoration, impl_->before_displayed, width_, height_, host.radius, dpr
  );
  for (auto *const child : children_) {
    if (child->visible()) {
      child->render(canvas);
    }
  }
  if (clip_content) {
    canvas->restore();
  }
  detail::draw_decoration(
    *canvas, style.after_decoration, impl_->after_displayed, width_, height_, host.radius, dpr
  );
  detail::draw_host_border(*canvas, bounds, host, alpha);
  canvas->restore_to_count(count);
}

} // namespace yuri::ui::style
