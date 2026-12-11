//
// Created by love-yuri on 2026/12/8.
//

export module yuri.ui.widgets:notification;

import std;
import yuri.core;
import yuri.skia.api;
import yuri.ui.animation;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.ui.runtime;
import yuri.ui.theme;
import :base;
import :border;
import :text;

using namespace skia;
using namespace ui::layout;
using namespace ui::animation;

constexpr SkColor kCardShadow = ColorFromARGB(42, 20, 26, 36);       // 卡片阴影颜色
constexpr float kShadowSigma = 8.0f;                                 // 阴影模糊半径
constexpr float kShadowOffset = 3.0f;                                // 阴影相对卡片的下移距离
constexpr float kCardRadius = 12.0f;                                 // 卡片圆角
constexpr float kCardInset = 6.0f;                                   // 面板四周留给阴影的空白
constexpr float kCardPaddingX = 14.0f;                               // 面板左右内边距
constexpr float kCardPaddingY = 10.0f;                               // 面板上下内边距
constexpr float kMarkLeft = 14.0f;                                   // 类型标记与面板左边缘的距离
constexpr float kMarkWidth = 4.0f;                                   // 类型标记宽度
constexpr float kMarkHeight = 18.0f;                                 // 类型标记高度
constexpr float kMarkRadius = 2.0f;                                  // 类型标记圆角
constexpr float kMarkSpacing = 10.0f;                                // 类型标记与文字的间距
constexpr std::size_t kMaxVisible = 5;                               // 同时显示的通知上限
constexpr float kMinWidth = 220.0f;                                  // 通知容器最小宽度
constexpr float kMaxWidth = 360.0f;                                  // 通知容器最大宽度
constexpr auto kLifetime = std::chrono::milliseconds(4000);          // 通知停留时间
constexpr auto kExpiryCheckInterval = std::chrono::milliseconds(40); // 超时检查间隔
constexpr auto kFadeOut = std::chrono::milliseconds(150);            // 淡出时长
constexpr float kFadeInMs = 180.0f;                                  // 淡入动画时长（毫秒）
constexpr float kFadeOutMs = static_cast<float>(kFadeOut.count());   // 淡出动画时长（毫秒）
constexpr float kSlideDistance = 16.0f;                              // 淡入时从右侧滑入的距离

/** 把通知卡片从顶部向下按期望高度堆叠，并拉伸到容器宽度的布局。 */
class NotificationStackLayout final : public Layout<ui::widgets::Widget> {
public:
  /**
   * 从顶部依次排列可见的子控件。
   * @param parent 拥有此布局的通知容器
   */
  void apply(ui::widgets::Widget &parent) const override;

  /**
   * 汇总可见子控件的高度和最大宽度。
   * @param parent 拥有此布局的通知容器
   * @return 通知堆叠的期望尺寸
   */
  [[nodiscard]] SkSize measure(const ui::widgets::Widget &parent) const override;
};

export namespace ui::widgets {

/**
 * 通知类型
 */
enum class NotificationType : std::uint8_t { Normal, Success, Info, Warning, Error };

/**
 * 通知消息
 */
struct NotificationMessage {
  std::string message;      // 通知内容
  NotificationType type {}; // 通知类型
};

/** 单条通知卡片，左侧用强调色标记类型，到达停留时间后淡出。 */
class NotificationCard final : public Border {
public:
  /**
   * 创建通知卡片并开始淡入。
   * @param message 通知内容
   * @param type 通知类型
   * @param colors 卡片使用的主题颜色
   * @param parent 父控件
   */
  NotificationCard(
    std::string_view message,
    NotificationType type,
    const ColorTokens &colors,
    Widget *parent
  );

  /** 取消尚未结束的淡入或淡出动画。 */
  ~NotificationCard() override;

  /**
   * 绘制卡片阴影、背景、边框和类型标记。
   * @param canvas 目标画布
   */
  void paint(SkCanvas *canvas) override;

  /**
   * 按透明度绘制整张卡片，淡入期间同时从右侧滑入。
   * @param canvas 目标画布
   */
  void render(SkCanvas *canvas) override;

  /**
   * 通知是否已到停留时间。
   * @param now 当前时间
   * @return 已到停留时间时返回 true
   */
  [[nodiscard]] bool expired(std::chrono::steady_clock::time_point now) const noexcept {
    return now >= expires_at_;
  }

  /**
   * 淡出是否已经结束。
   * @param now 当前时间
   * @return 淡出已结束时返回 true
   */
  [[nodiscard]] bool faded(std::chrono::steady_clock::time_point now) const noexcept {
    return gone_at_ != std::chrono::steady_clock::time_point {} && now >= gone_at_;
  }

  /** 开始淡出，淡出期间重复调用不会重新计时。 */
  void fade_out();

private:
  /**
   * 更新淡入淡出的透明度。
   * @param opacity 透明度，范围为 0 到 1
   */
  void set_opacity(float opacity) noexcept;

  SkColor mark_color_;                               // 类型标记颜色
  std::chrono::steady_clock::time_point expires_at_; // 停留截止时间
  std::chrono::steady_clock::time_point gone_at_ {}; // 淡出结束时间
  float opacity_ = 0.0f;                             // 当前透明度
};

/** 通知容器，作为窗口的覆盖层把通知从右上角向下堆叠。 */
class NotificationContainer final : public Widget {
public:
  /**
   * 创建通知容器并注册到通知服务，随后通过 Widget::set_overlay 挂到窗口上。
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
  /** 移除超时的通知，没有剩余通知时停止计时。 */
  void expire_notifications();

  /** 当前是否没有通知。 */
  [[nodiscard]] bool empty() const noexcept {
    return children_.empty();
  }

  ColorTokens colors_;                 // 卡片使用的主题颜色
  std::unique_ptr<UiTimer> expiry_timer_; // 通知超时检查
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
   */
  void notify(std::string_view message, NotificationType type = NotificationType::Normal) const;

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

} // namespace ui::widgets

/**
 * 返回通知类型对应的强调色。
 * @param type 通知类型
 * @param colors 主题颜色
 * @return 强调色
 */
SkColor
notification_color(const ui::widgets::NotificationType type, const ColorTokens &colors) {
  using ui::widgets::NotificationType;
  switch (type) {
    case NotificationType::Success: return colors.success;
    case NotificationType::Info: return colors.accent;
    case NotificationType::Warning: return colors.warning;
    case NotificationType::Error: return colors.danger;
    case NotificationType::Normal: break;
  }
  return colors.text_muted;
}

void NotificationStackLayout::apply(ui::widgets::Widget &parent) const {
  float y = 0.0f;
  for (auto *const child : parent.children()) {
    if (!child->visible()) continue;
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    const auto &constraints = child->size_constraints();
    // 卡片宽度跟随最宽的一条通知，高度保持各自的期望高度
    const auto available_width = std::max(0.0f, parent.width() - margin.left - margin.right);
    const auto height = constraints.clamp_height(desired.height());
    child->apply_layout_geometry(
      SkRect::MakeXYWH(
        margin.left, y + margin.top, constraints.clamp_width(available_width), height
      )
    );
    y += height + margin.top + margin.bottom + spacing();
  }
}

SkSize NotificationStackLayout::measure(const ui::widgets::Widget &parent) const {
  float width = 0.0f;
  float height = 0.0f;
  bool first = true;
  for (const auto *const child : parent.children()) {
    if (!child->visible()) continue;
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    width = std::max(width, desired.width() + margin.left + margin.right);
    height += desired.height() + margin.top + margin.bottom;
    if (!first) {
      height += spacing();
    }
    first = false;
  }
  return SkSize::Make(width, height);
}

namespace ui::widgets {

NotificationCard::NotificationCard(
  const std::string_view message,
  const NotificationType type,
  const ColorTokens &colors,
  Widget *parent
) :
  Border(parent), mark_color_(notification_color(type, colors)),
  expires_at_(std::chrono::steady_clock::now() + kLifetime) {
  set_margin(kCardInset);
  set_background(colors.surface_solid);
  set_border(colors.border, 1.0f);
  set_radius(kCardRadius);
  // 左侧内边距为类型标记留出位置
  set_padding(
    Insets(kMarkLeft + kMarkWidth + kMarkSpacing, kCardPaddingY, kCardPaddingX, kCardPaddingY)
  );

  auto *const label = new Label(message, this);
  label->set_font_size(theme::theme().metrics.font_body);
  label->set_color(colors.text_title);
  label->set_context_alignment(Alignment::CenterLeft);

  start_animation<&NotificationCard::set_opacity>(
    opacity_, 1.0f, kFadeInMs, CubicBezier::EaseOut()
  );
}

NotificationCard::~NotificationCard() {
  animation_manager->cancel(this);
}

void NotificationCard::paint(SkCanvas *canvas) {
  // 柔和阴影把卡片从页面内容中托起，模糊限制在独立图层内
  const auto panel = local_bounds().makeInset(kCardInset, kCardInset);
  const auto bounds = panel.makeOutset(3.0f * kShadowSigma, 3.0f * kShadowSigma);
  SkPaint blur;
  blur.setImageFilter(SkImageFilters::Blur(kShadowSigma, kShadowSigma, nullptr));
  canvas->saveLayer(&bounds, &blur);
  canvas->drawRoundRect(
    panel.makeOffset(0.0f, kShadowOffset),
    kCardRadius,
    kCardRadius,
    PaintDesc { .color = kCardShadow }
  );
  canvas->restore();

  Border::paint(canvas);

  // 左侧强调色标记区分通知类型
  const auto mark =
    SkRect::MakeXYWH(kMarkLeft, (height() - kMarkHeight) * 0.5f, kMarkWidth, kMarkHeight);
  canvas->drawRoundRect(mark, kMarkRadius, kMarkRadius, PaintDesc { .color = mark_color_ });
}

void NotificationCard::render(SkCanvas *canvas) {
  canvas->save();
  // 透明度与位移共用同一个进度，通知从右侧滑入、原地淡出
  canvas->translate((1.0f - opacity_) * kSlideDistance, 0.0f);
  if (opacity_ < 1.0f) {
    canvas->saveLayerAlphaf(nullptr, opacity_);
  }
  Widget::render(canvas);
  if (opacity_ < 1.0f) {
    canvas->restore();
  }
  canvas->restore();
}

void NotificationCard::fade_out() {
  if (gone_at_ != std::chrono::steady_clock::time_point {}) {
    return;
  }

  gone_at_ = std::chrono::steady_clock::now() + kFadeOut;
  // 同一目标上正在进行的淡入会被动画管理器的去重逻辑取消
  start_animation<&NotificationCard::set_opacity>(
    opacity_, 0.0f, kFadeOutMs, CubicBezier::EaseIn()
  );
}

void NotificationCard::set_opacity(const float opacity) noexcept {
  opacity_ = opacity;
}

NotificationContainer::NotificationContainer(const ColorTokens &colors) :
  Widget(), colors_(colors) {
  auto *const stack = new NotificationStackLayout();
  stack->set_spacing(kCardInset);
  set_layout(stack);
  // 宽度随最宽的一条通知收缩，过长或过短的文字都保持在合理范围内
  set_min_width(kMinWidth);
  set_max_width(kMaxWidth);
  // 没有通知时不参与绘制和命中检测
  set_visible(false);
  NotificationService::service().register_container(this);
}

NotificationContainer::~NotificationContainer() {
  // 先注销再销毁卡片，服务不会在析构期间再向本容器投递通知
  NotificationService::service().unregister_container(this);
}

void NotificationContainer::show_notification(const NotificationMessage &notification) {
  // 同时显示的通知有上限，超出时最早的一条立即让出位置
  while (children_.size() >= kMaxVisible) {
    delete children_.front();
  }

  new NotificationCard(notification.message, notification.type, colors_, this);
  set_visible(true);
  // 计时器由事件循环驱动，只在有通知显示时运行
  if (expiry_timer_) {
    expiry_timer_->start();
  } else {
    expiry_timer_ = std::make_unique<UiTimer>(kExpiryCheckInterval, [this] {
      expire_notifications();
    });
  }
}

void NotificationContainer::layout_children() {
  // 尺寸取通知堆叠的期望尺寸，位置贴到宿主窗口扣除外边距后的右上角
  const auto size = desired_size();
  const auto host = parent_ != nullptr ? parent_->local_bounds() : SkRect::MakeEmpty();
  const auto area = SkRect::MakeLTRB(
    host.left() + margin_.left,
    host.top() + margin_.top,
    host.right() - margin_.right,
    host.bottom() - margin_.bottom
  );
  const auto position = Alignment::TopRight.calc_aligned_position(area, SkRect::MakeSize(size));
  apply_layout_geometry(SkRect::MakeXYWH(position.x(), position.y(), size.width(), size.height()));

  Widget::layout_children();
}

void NotificationContainer::expire_notifications() {
  const auto now = std::chrono::steady_clock::now();

  // 通知按加入顺序超时，遇到尚未超时或仍在淡出的卡片即可停止
  for (constexpr std::size_t index = 0; index < children_.size();) {
    auto *const card = static_cast<NotificationCard *>(children_[index]);
    if (!card->expired(now)) {
      break;
    }
    card->fade_out();
    if (!card->faded(now)) {
      break;
    }
    // 卡片析构时把自己从容器的子控件列表中移除，下一条通知随之下标不变
    delete card;
  }

  if (!empty()) {
    return;
  }
  expiry_timer_->stop();
  set_visible(false);
}

void NotificationService::notify(
  const std::string_view message,
  const NotificationType type
) const {
  NotificationMessage notification { std::string(message), type };
  if (!dispatcher.on_ui_thread()) {
    // 后台线程只负责投递，控件只在 UI 线程访问
    dispatcher.post([notification = std::move(notification)] mutable {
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
    const auto *const window = container->attached_window();
    if (window != nullptr && window->is_focused()) {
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

} // namespace ui::widgets
