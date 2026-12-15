//
// Created by love-yuri on 2026/12/8.
//

export module yuri.ui.components:notification;

import std;
import yuri.core;
import yuri.graphics;
import yuri.ui.animation;
import yuri.ui.layout;
import yuri.ui.render;
import yuri.ui.runtime;
import yuri.ui.theme;
import yuri.ui.core;
import :border;
import :text;
import :button;
import :box;
import :progress_bar;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::animation;
using namespace yuri::ui::theme;
using namespace yuri::ui::components;

export namespace yuri::ui::components {

/**
 * 通知类型
 */
enum class NotificationType : std::uint8_t { Normal, Success, Info, Warning, Error };

/** 通知布局配置。 */
struct NotificationOptions {
  float spacing = 10.0f;                     // 卡片之间的间距
  float opacity = 1.0f;                      // 卡片背景不透明度
  float min_width = 260.0f;                  // 最小宽度
  float max_width = 380.0f;                  // 最大宽度
  Alignment alignment = Alignment::TopRight; // 对齐方式
};

/**
 * 通知消息
 */
struct NotificationMessage {
  std::string message;      // 通知内容
  NotificationType type {}; // 通知类型
  int duration_ms = 0;      // 停留时长（毫秒），零表示使用类型默认值
};

/** 单条通知卡片，左侧用类型图形标记反馈类型，底部细线显示剩余停留时间。 */
class NotificationCard final : public Border {
public:
  /**
   * 创建通知卡片并开始停留计时。
   * @param notification 通知消息
   * @param options 布局配置
   * @param colors 卡片使用的主题颜色
   * @param parent 父控件
   */
  NotificationCard(
    const NotificationMessage &notification,
    const NotificationOptions &options,
    const ColorTokens &colors,
    Widget *parent
  );

  /** 取消剩余时间动画。 */
  ~NotificationCard() override;

private:
  std::shared_ptr<bool> lifetime_ = std::make_shared<bool>(); // 延迟任务使用的卡片存活标记
  ProgressBar *progress_ = nullptr;                           // 剩余时间指示
};

/** 通知容器，作为窗口的覆盖层把通知从右上角向下堆叠。 */
class NotificationContainer final : public Widget {
public:
  /**
   * 创建通知容器并注册到通知服务，随后用 WindowBase::add_overlay 挂到窗口上。
   * 外边距表示容器与窗口边缘的距离。
   * @param colors 卡片使用的主题颜色
   */
  explicit NotificationContainer(const ColorTokens &colors = theme::theme().colors);

  /** 从通知服务注销。 */
  ~NotificationContainer() override;

  /**
   * 追加一条通知，到达停留时间后自动移除。
   * @param notification 通知消息
   */
  void show_notification(const NotificationMessage &notification);

  /** 按内容测量尺寸，贴到宿主窗口扣除外边距后的右上角，再排列通知卡片。 */
  void layout_children() override;

private:
  /** 当前是否没有通知。 */
  [[nodiscard]] bool empty() const noexcept {
    return children_.empty();
  }

  ColorTokens colors_;          // 卡片使用的主题颜色
  NotificationOptions options_; // 默认配置
};

/**
 * 通知服务
 */
class NotificationService {
public:
  /**
   * 全局单例
   * @return 通知服务实例
   */
  static NotificationService &service() {
    static NotificationService service;
    return service;
  }

  /**
   * 向当前活跃窗口发送一条通知，没有活跃窗口时发给最先注册通知的窗口。
   * 可以在任意线程调用，非 UI 线程的调用会投递到 UI 线程。
   * @param message 通知内容
   * @param type 通知类型
   * @param duration_ms 自定义停留时长，单位毫秒，零表示使用类型默认值
   */
  void notify(
    std::string_view message,
    NotificationType type = NotificationType::Normal,
    int duration_ms = 0
  ) const;

  /**
   * 注册通知容器。
   * @param container 挂到窗口上的通知容器
   */
  void register_container(NotificationContainer *container);

  /**
   * 注销通知容器。
   * @param container 即将销毁的通知容器
   */
  void unregister_container(NotificationContainer *container) noexcept;

private:
  NotificationService() = default;
  NotificationService(const NotificationService &) = delete;
  NotificationService(NotificationService &&) = delete;
  NotificationService &operator=(const NotificationService &) = delete;
  NotificationService &operator=(NotificationService &&) = delete;

  /**
   * 在 UI 线程把通知交给目标容器，没有任何容器时不做任何事。
   * @param notification 通知消息
   */
  void deliver(const NotificationMessage &notification) const;

  /** 查找接收通知的容器，优先拥有输入焦点的窗口，其次是最先注册的容器。 */
  [[nodiscard]] NotificationContainer *target_container() const noexcept;

  std::vector<NotificationContainer *> containers_; // 已注册的通知容器，按注册顺序排列
};

} // namespace yuri::ui::components

/** 绘制通知类型图形标记，形状和颜色共同区分不同类型。 */
class NotificationBadge final : public yuri::ui::Widget {
public:
  /**
   * 创建类型标记。
   * @param type 通知类型
   * @param accent 标记底色
   * @param glyph 图形颜色
   * @param parent 父控件
   */
  NotificationBadge(NotificationType type, Color accent, Color glyph, yuri::ui::Widget *parent);

  /**
   * 绘制圆形或三角形底色及对应的类型图形。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

private:
  NotificationType type_; // 通知类型
  Color accent_;          // 标记底色
  Color glyph_;           // 图形颜色
};

/**
 * 返回通知类型的默认停留时长。
 * 反馈越重要停留越久：成功确认可以很快消失，错误需要足够时间阅读。
 * @param type 通知类型
 * @return 默认停留时长，单位毫秒
 */
constexpr int notification_duration_ms(const NotificationType type) {
  switch (type) {
    case NotificationType::Success: return 2500; // 成功确认
    case NotificationType::Info: return 3500;    // 一般信息
    case NotificationType::Warning: return 4500; // 需要留意的警告
    case NotificationType::Error: return 5500;   // 需要阅读的错误
    case NotificationType::Normal: break;
  }
  return 3000; // 普通消息
}

/**
 * 返回通知类型对应的强调色。
 * @param type 通知类型
 * @param colors 主题颜色
 * @return 强调色
 */
Color notification_color(const NotificationType type, const ColorTokens &colors) {
  switch (type) {
    case NotificationType::Success: return colors.success;
    case NotificationType::Info: return colors.accent;
    case NotificationType::Warning: return colors.warning;
    case NotificationType::Error: return colors.danger;
    case NotificationType::Normal: break;
  }
  return colors.text_muted;
}

/**
 * 取出颜色中的一个 8 位通道。
 * @param color 源颜色
 * @param shift 通道位移，24 为透明度、16 为红、8 为绿、0 为蓝
 * @return 通道值
 */
constexpr Channel color_channel(const Color color, const int shift) noexcept {
  return static_cast<Channel>((color >> shift) & 0xFFu);
}

/**
 * 按比例混合单个颜色通道。
 * @param from 起始通道值
 * @param to 目标通道值
 * @param amount 目标值占比，范围 [0, 1]
 * @return 混合后的通道值
 */
constexpr Channel mix_channel(const Channel from, const Channel to, const float amount) noexcept {
  const auto value =
    static_cast<float>(from) + (static_cast<float>(to) - static_cast<float>(from)) * amount;
  return static_cast<Channel>(std::clamp(value, 0.0f, 255.0f));
}

/**
 * 按比例混合前景色到底色，保留底色的透明度。
 * @param base 底色
 * @param formard 前景色
 * @param amount 前景色占比，范围 [0, 1]
 * @return 混合后的颜色
 */
Color blend_color(const Color base, const Color formard, const float amount) {
  return from_argb(
    color_channel(base, 24),
    mix_channel(color_channel(base, 16), color_channel(formard, 16), amount),
    mix_channel(color_channel(base, 8), color_channel(formard, 8), amount),
    mix_channel(color_channel(base, 0), color_channel(formard, 0), amount)
  );
}

/**
 * 修改颜色的不透明度，保留色相。
 * @param color 原颜色
 * @param opacity 不透明度，范围 [0, 1]
 * @return 调整透明度后的颜色
 */
Color with_opacity(const Color color, const float opacity) {
  const auto alpha = static_cast<Channel>(std::lround(std::clamp(opacity, 0.0f, 1.0f) * 255.0f));
  return from_argb(
    alpha, color_channel(color, 16), color_channel(color, 8), color_channel(color, 0)
  );
}

/**
 * 计算颜色的相对亮度，用于比较图形与背景的对比度。
 * @param color 待计算颜色
 * @return 相对亮度，范围 [0, 1]
 */
float relative_luminance(const Color color) {
  const auto linear = [](const Channel channel) {
    const auto value = static_cast<float>(channel) / 255.0f;
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
  };
  return 0.2126f * linear(color_channel(color, 16)) + 0.7152f * linear(color_channel(color, 8))
         + 0.0722f * linear(color_channel(color, 0));
}

/**
 * 计算两个颜色的 WCAG 对比度。
 * @param first 第一个颜色
 * @param second 第二个颜色
 * @return 对比度，范围 [1, 21]
 */
float contrast_ratio(const Color first, const Color second) {
  const auto high = std::max(relative_luminance(first), relative_luminance(second));
  const auto low = std::min(relative_luminance(first), relative_luminance(second));
  return (high + 0.05f) / (low + 0.05f);
}

constexpr Color kDarkGlyph = from_argb(0xFF, 0x1D, 0x1D, 0x1F); // 浅色强调色上的深色图形
constexpr float kMinGraphicContrast = 3.0f;                     // 非文本图形的最低对比度

/**
 * 为强调色选择足够对比的图形颜色。
 * @param accent 标记底色
 * @param colors 主题颜色
 * @return 图形颜色
 */
Color badge_glyph_color(const Color accent, const ColorTokens &colors) {
  const auto surface_contrast = contrast_ratio(accent, colors.surface_solid);
  return surface_contrast >= kMinGraphicContrast ? colors.surface_solid : kDarkGlyph;
}

/** 通知卡片配色。 */
struct NotificationPalette {
  Color accent;  // 强调色
  Color surface; // 卡片底色
  Color border;  // 边框颜色
  Color track;   // 倒计时轨道颜色
  Color glyph;   // 类型图形颜色
};

/**
 * 按通知类型生成强调色、背景和边框等颜色。
 * @param type 通知类型
 * @param colors 主题颜色
 * @return 通知卡片配色
 */
NotificationPalette notification_palette(const NotificationType type, const ColorTokens &colors) {
  const auto accent = notification_color(type, colors);
  const auto tint = type == NotificationType::Normal ? 0.04f : 0.07f;
  return {
    .accent = accent,
    .surface = blend_color(colors.surface_solid, accent, tint),
    .border = blend_color(colors.border, accent, 0.32f),
    .track = blend_color(colors.surface_solid, accent, 0.16f),
    .glyph = badge_glyph_color(accent, colors),
  };
}

NotificationBadge::NotificationBadge(
  const NotificationType type,
  const Color accent,
  const Color glyph,
  Widget *const parent
) : Widget(parent), type_(type), accent_(accent), glyph_(glyph) {
}

void NotificationBadge::paint(Canvas *const canvas) {
  const auto radius = std::min(width(), height()) * 0.5f;
  const auto center_x = width() * 0.5f;
  const auto center_y = height() * 0.5f;

  Paint shape;
  shape.set_anti_alias(true);
  shape.set_color(accent_);
  shape.set_style(PaintStyle::Fill);

  if (type_ == NotificationType::Warning) {
    PathBuilder triangle;
    triangle.move_to(center_x, center_y - radius);
    triangle.line_to(center_x + radius * 0.95f, center_y + radius * 0.78f);
    triangle.line_to(center_x - radius * 0.95f, center_y + radius * 0.78f);
    triangle.close();
    canvas->draw_path(triangle.detach(), shape);
  } else {
    canvas->draw_circle(center_x, center_y, radius, shape);
  }

  Paint stroke;
  stroke.set_anti_alias(true);
  stroke.set_color(glyph_);
  stroke.set_style(PaintStyle::Stroke);
  stroke.set_stroke_width(1.6f);
  stroke.set_stroke_cap(StrokeCap::Round);
  stroke.set_stroke_join(StrokeJoin::Round);

  auto dot = stroke;
  dot.set_style(PaintStyle::Fill);

  switch (type_) {
    case NotificationType::Success: {
      PathBuilder check;
      check.move_to(center_x - 3.4f, center_y + 0.2f);
      check.line_to(center_x - 1.1f, center_y + 2.4f);
      check.line_to(center_x + 3.6f, center_y - 2.6f);
      canvas->draw_path(check.detach(), stroke);
      break;
    }
    case NotificationType::Info:
      canvas->draw_line(center_x, center_y - 0.8f, center_x, center_y + 3.4f, stroke);
      canvas->draw_circle(center_x, center_y - 3.4f, 1.1f, dot);
      break;
    case NotificationType::Warning:
      canvas->draw_line(center_x, center_y - 3.6f, center_x, center_y + 0.4f, stroke);
      canvas->draw_circle(center_x, center_y + 3.0f, 1.1f, dot);
      break;
    case NotificationType::Error:
      canvas->draw_line(center_x - 3.0f, center_y - 3.0f, center_x + 3.0f, center_y + 3.0f, stroke);
      canvas->draw_line(center_x + 3.0f, center_y - 3.0f, center_x - 3.0f, center_y + 3.0f, stroke);
      break;
    case NotificationType::Normal: canvas->draw_circle(center_x, center_y, 1.6f, dot); break;
  }
}

namespace yuri::ui::components {

NotificationCard::NotificationCard(
  const NotificationMessage &notification,
  const NotificationOptions &options,
  const ColorTokens &colors,
  Widget *const parent
) : Border(parent) {
  const auto palette = notification_palette(notification.type, colors);

  set_background(with_opacity(palette.surface, options.opacity));
  set_border(palette.border, 1.0f);
  set_radius(theme::theme().metrics.radius);
  set_padding(Insets(14.0f, 9.0f));

  // 图标与文字横向排列，卡片高度由内容决定
  const auto content = new Widget(this);
  const auto stack = new VBoxLayout();
  stack->set_spacing(6.0f);
  content->set_layout(stack);

  const auto info = new Widget(content);
  const auto row = new HBoxLayout();
  row->set_spacing(10.0f);
  info->set_layout(row);

  const auto badge = new NotificationBadge(notification.type, palette.accent, palette.glyph, info);
  badge->set_fixed_size(18.0f, 18.0f);
  badge->set_vertical_alignment(VerticalAlignment::Center);

  const auto label = new Label(notification.message, info);
  label->set_font_size(theme::theme().metrics.font_body);
  label->set_color(colors.text_title);
  label->set_context_alignment(Alignment::CenterLeft);
  label->set_vertical_alignment(VerticalAlignment::Center);

  // 细线展示剩余停留时间，和文字一起构成轻量的倒计时反馈
  progress_ = new ProgressBar(content);
  progress_->set_preferred_height(2.0f);
  progress_->set_colors(palette.track, palette.accent);

  const auto duration_ms =
    notification.duration_ms > 0 ?
      notification.duration_ms :
      notification_duration_ms(notification.type);
  const auto timeout_ms = std::max(duration_ms, 1);
  progress_->start_animation<&ProgressBar::set_progress>(
    1.0f, 0.0f, static_cast<float>(timeout_ms)
  );

  // 定时任务在后台线程触发，回到 UI 线程后才能移除卡片
  yuri::timer::timeout(
    static_cast<std::uint64_t>(timeout_ms), [this, lifetime = std::weak_ptr(lifetime_)] {
      dispatcher.post([this, lifetime] {
        if (!lifetime.expired()) {
          remove_this();
        }
      });
    }
  );
}

NotificationCard::~NotificationCard() {
  animation_manager->cancel(this);
  if (progress_ != nullptr) {
    animation_manager->cancel(progress_);
  }
}

NotificationContainer::NotificationContainer(const ColorTokens &colors) : colors_(colors) {
  set_hit_test_mode(HitTestMode::Ignore);
  const auto stack = new VBoxLayout(VerticalAlignment::Top);
  stack->set_spacing(options_.spacing);
  set_layout(stack);

  // 宽度随最宽的一条通知收缩，过长或过短的文字都保持在合理范围内
  set_min_width(options_.min_width);
  set_max_width(options_.max_width);
  set_margin(Insets(16.0f));

  set_visible(false);
  NotificationService::service().register_container(this);
}

NotificationContainer::~NotificationContainer() {
  // 先注销再销毁卡片，服务不会在析构期间再向本容器投递通知
  NotificationService::service().unregister_container(this);
}

void NotificationContainer::show_notification(const NotificationMessage &notification) {
  new NotificationCard(notification, options_, colors_, this);
  set_visible(true);
}

void NotificationContainer::layout_children() {
  // 尺寸取通知堆叠的期望尺寸，位置贴到宿主窗口扣除外边距后的右上角
  const auto size = desired_size();
  const auto *const host = attached_window();
  const auto area = Rect::make_ltrb(
    margin_.left,
    margin_.top,
    static_cast<float>(host != nullptr ? host->content_width() : 0u) - margin_.right,
    static_cast<float>(host != nullptr ? host->content_height() : 0u) - margin_.bottom
  );

  const auto position = options_.alignment.calc_aligned_position(area, Rect::make_size(size));
  apply_layout_geometry(Rect::make_xywh(position.x, position.y, size.width, size.height));

  Widget::layout_children();
}

void NotificationService::notify(
  const std::string_view message,
  const NotificationType type,
  const int duration_ms
) const {
  NotificationMessage notification { std::string(message), type, duration_ms };
  if (!dispatcher.on_ui_thread()) {
    // 后台线程只负责投递，控件只在 UI 线程访问
    dispatcher.post([notification = std::move(notification)] {
      service().deliver(notification);
    });
    return;
  }
  deliver(notification);
}

void NotificationService::deliver(const NotificationMessage &notification) const {
  if (auto *const target = target_container()) {
    target->show_notification(notification);
  }
}

NotificationContainer *NotificationService::target_container() const noexcept {
  // 用户正在查看哪个窗口，通知就出现在哪个窗口
  for (auto *const container : containers_) {
    if (
      const auto *const window = container->attached_window();
      window != nullptr && window->is_focused()
    ) {
      return container;
    }
  }
  // 应用不在前台时退回最先注册通知的窗口，通常是主窗口
  return containers_.empty() ? nullptr : containers_.front();
}

void NotificationService::register_container(NotificationContainer *container) {
  if (!std::ranges::contains(containers_, container)) {
    containers_.push_back(container);
  }
}

void NotificationService::unregister_container(NotificationContainer *container) noexcept {
  std::erase(containers_, container);
}

} // namespace yuri::ui::components

/** 按通知类型发送通知的便捷入口，停留时长统一使用毫秒。 */
export namespace notification {

/**
 * 显示普通通知。
 * @param message 通知内容
 * @param duration_ms 停留时长，单位毫秒，零表示使用类型默认值
 */
void normal(const std::string_view message, const int duration_ms = 0) {
  NotificationService::service().notify(message, NotificationType::Normal, duration_ms);
}

/**
 * 显示成功通知。
 * @param message 通知内容
 * @param duration_ms 停留时长，单位毫秒，零表示使用类型默认值
 */
void success(const std::string_view message, const int duration_ms = 0) {
  NotificationService::service().notify(message, NotificationType::Success, duration_ms);
}

/**
 * 显示信息通知。
 * @param message 通知内容
 * @param duration_ms 停留时长，单位毫秒，零表示使用类型默认值
 */
void info(const std::string_view message, const int duration_ms = 0) {
  NotificationService::service().notify(message, NotificationType::Info, duration_ms);
}

/**
 * 显示警告通知。
 * @param message 通知内容
 * @param duration_ms 停留时长，单位毫秒，零表示使用类型默认值
 */
void warning(const std::string_view message, const int duration_ms = 0) {
  NotificationService::service().notify(message, NotificationType::Warning, duration_ms);
}

/**
 * 显示错误通知。
 * @param message 通知内容
 * @param duration_ms 停留时长，单位毫秒，零表示使用类型默认值
 */
void error(const std::string_view message, const int duration_ms = 0) {
  NotificationService::service().notify(message, NotificationType::Error, duration_ms);
}

} // namespace notification
