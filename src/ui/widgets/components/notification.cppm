//
// Created by love-yuri on 2026/12/8.
//

export module yuri.ui.widgets:notification;

import std;
import :base;

export namespace ui::widgets {

/**
 * 通知类型
 */
enum class NotificationType : std::uint8_t { Normal, Success, Info, Warning, Error };

/**
 * 通知消息
 */
struct NotificationMessage {
  std::string message;
  NotificationType type;
};

/**
 * 通知服务
 */
class NotificationService {
public:
  /**
   * 全局单例
   */
  static NotificationService &service() {
    static NotificationService service;
    return service;
  }

  void register_notification(Widget *widget) {
    windows.push_back(widget);
  }

private:
  NotificationService() = default;
  NotificationService(const NotificationService &) = delete;
  NotificationService(const NotificationService &&) = delete;
  NotificationService &operator=(const NotificationService &) = delete;

  std::vector<Widget *> windows; // 所有挂载了通知控件的窗口
};

/**
 * 通知容器
 */
class NotificationContainer: public Widget {
public:
  explicit NotificationContainer(Widget *parent);

  /**
   * 更新布局
   */
  void layout_children() override;

private:
  std::vector<NotificationMessage> notifications_; // 所有通知
  Widget *parent_;                                 // 容器挂在附件

  /**
   * 设置ui
   */
  void setup_ui();
};

NotificationContainer::NotificationContainer(Widget *parent): parent_(parent) {
  NotificationService::service().register_notification(parent_);
  setup_ui();
}

void NotificationContainer::setup_ui() {
  // 获取最大边距
  auto bounds = parent_->local_bounds();
  bounds.fLeft = bounds.fLeft + margin_.left;
  bounds.fTop = bounds.fTop + margin_.top;
  bounds.fRight = bounds.fRight - margin_.right;
  bounds.fBottom = bounds.fBottom - margin_.bottom;

  const auto size = measure_content();
  yuri::info("size -> {}, {}", size.width(), size.height());
  const auto pos = Alignment::TopRight.calc_aligned_position(bounds, SkRect::MakeWH(size.width(), size.height()));
  set_geometry(pos.x(), pos.y(), size.width(), size.height());
}

void NotificationContainer::layout_children() {
  setup_ui();
  Widget::layout_children();
}

} // namespace ui::widgets
