//
// 通用弹出式上下文菜单
//

export module yuri.ui.components:context_menu;

import yuri.ui.core;
import yuri.core;
import yuri.graphics;
import yuri.ui.render;
import yuri.ui.layout.core;
import std;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::render;

namespace yuri::ui::components {

constexpr float kDefaultMenuWidth = 156.0f;                   // 默认菜单宽度
constexpr float kOuterPadding = 8.0f;                         // 菜单外层鼠标缓冲区
constexpr float kMenuPadding = 6.0f;                          // 菜单内边距
constexpr float kMenuItemHeight = 36.0f;                      // 菜单项高度
constexpr float kMenuRadius = 12.0f;                          // 菜单圆角
constexpr Color kMenuBgColor = from_argb(250, 255, 255, 255); // 菜单背景色
constexpr Color kMenuBorderColor = from_argb(32, 24, 31, 42); // 菜单描边色
constexpr Color kMenuHoverColor = from_argb(24, 218, 52, 92); // 菜单项悬浮色
constexpr Color kMenuTextColor = from_argb(255, 35, 43, 56);  // 菜单文字色

} // namespace yuri::ui::components

export namespace yuri::ui::components {

/** 上下文菜单项。 */
class ContextMenuItem {
public:
  /** 创建上下文菜单项。 */
  explicit ContextMenuItem(std::string name);

  /** 获取菜单项名称。 */
  [[nodiscard]] const std::string &name() const noexcept;

private:
  std::string name_; // 菜单项名称
};

/** 通用弹出式上下文菜单。 */
class ContextMenu final : public MouseWidget {
public:
  /**
   * 创建上下文菜单并挂到锚点所在窗口的覆盖层上，由那个窗口负责销毁。
   * 锚点为空或尚未挂到窗口时菜单不属于任何窗口，由调用方销毁。
   * @param items 菜单项
   * @param anchor 决定菜单所在窗口的锚点控件
   */
  explicit ContextMenu(std::vector<ContextMenuItem> items, Widget *anchor);

  /** 销毁上下文菜单。 */
  ~ContextMenu() override;

  /** 更新菜单项。 */
  void set_items(std::vector<ContextMenuItem> items);

  /** 在鼠标当前位置弹出菜单。 */
  void popup_at_cursor();

  /** 在窗口指定位置弹出菜单。 */
  void popup(float x, float y);

  /** 隐藏菜单。 */
  void hide();

  /** 隐藏当前处于活动状态的上下文菜单。 */
  static void hide_active();

  /** 绘制上下文菜单。 */
  void paint(Canvas *canvas) override;

  Signal<std::size_t> item_clicked {}; // 菜单项点击事件

protected:
  /** 更新菜单项悬浮状态。 */
  bool on_mouse_move(float x, float y) override;

  /** 指针离开菜单后隐藏菜单。 */
  void on_mouse_leave(float x, float y) override;

  /** 处理菜单项点击。 */
  bool on_mouse_release(MouseButton button, float x, float y) override;

private:
  /** 根据坐标获取菜单项索引。 */
  [[nodiscard]] int item_index_at(float x, float y) const noexcept;

  /** 获取菜单当前高度。 */
  [[nodiscard]] float menu_height() const noexcept;

  inline static ContextMenu *active_menu_ = nullptr; // 当前活动菜单
  std::vector<ContextMenuItem> items_;               // 菜单项
  std::vector<RenderText> item_texts_ {};            // 菜单项渲染节点
  float menu_width_ = kDefaultMenuWidth;             // 菜单宽度
  int hovered_item_ = -1;                            // 当前悬浮菜单项
};

ContextMenuItem::ContextMenuItem(std::string name) : name_(std::move(name)) {
}

const std::string &ContextMenuItem::name() const noexcept {
  return name_;
}

ContextMenu::ContextMenu(std::vector<ContextMenuItem> items, Widget *anchor) :
  MouseWidget(nullptr) {
  set_items(std::move(items));
  set_visible(false);
  // 菜单是窗口的覆盖层：绘制在整棵控件树之上，挂在按键所在的窗口上
  if (anchor != nullptr) {
    if (auto *const host = anchor->attached_window()) host->add_overlay(this);
  }
}

ContextMenu::~ContextMenu() {
  if (active_menu_ == this) {
    active_menu_ = nullptr;
  }
}

void ContextMenu::set_items(std::vector<ContextMenuItem> items) {
  items_ = std::move(items);
  item_texts_.clear();
  item_texts_.reserve(items_.size());

  for (std::size_t index = 0; index < items_.size(); ++index) {
    auto &text = item_texts_.emplace_back(items_[index].name());
    text.set_font_size(13.5f);
    text.set_color(kMenuTextColor);
    text.set_alignment(Alignment::CenterLeft);
    text.update(
      Rect::make_xywh(
        kOuterPadding + 18.0f,
        kOuterPadding + kMenuPadding + static_cast<float>(index) * kMenuItemHeight,
        menu_width_ - 36.0f,
        kMenuItemHeight
      )
    );
  }

  set_geometry(x(), y(), menu_width_ + kOuterPadding * 2.0f, menu_height() + kOuterPadding * 2.0f);
  if (items_.empty()) {
    hide();
  }
}

void ContextMenu::popup_at_cursor() {
  const auto cursor_position = window().cursor_position();
  popup(cursor_position.x, cursor_position.y);
}

void ContextMenu::popup(const float x, const float y) {
  const auto *const host = attached_window();
  if (items_.empty() || host == nullptr) {
    return;
  }

  if (active_menu_ != nullptr && active_menu_ != this) {
    active_menu_->hide();
  }

  // 覆盖层的坐标与窗口内容区相同，菜单完整地留在窗口内
  const auto window_width = static_cast<float>(host->content_width());
  const auto window_height = static_cast<float>(host->content_height());
  const float menu_x = std::clamp(x, 0.0f, std::max(0.0f, window_width - menu_width_));
  float menu_y = y;
  if (menu_y + menu_height() > window_height) {
    menu_y = y - menu_height() + 1.0f;
  }
  menu_y = std::clamp(menu_y, 0.0f, std::max(0.0f, window_height - menu_height()));

  move(menu_x - kOuterPadding, menu_y - kOuterPadding);
  set_visible(true);
  active_menu_ = this;
}

void ContextMenu::hide() {
  set_visible(false);
  hovered_item_ = -1;
  if (active_menu_ == this) {
    active_menu_ = nullptr;
  }
}

void ContextMenu::hide_active() {
  if (active_menu_ != nullptr) {
    active_menu_->hide();
  }
}

void ContextMenu::paint(Canvas *canvas) {
  const auto menu_rect = Rect::make_xywh(kOuterPadding, kOuterPadding, menu_width_, menu_height());

  Paint shadow_layer;
  shadow_layer.set_blur_sigma(8.0f);
  Paint shadow;
  shadow.set_anti_alias(true);
  shadow.set_color(from_argb(42, 15, 23, 42));
  const auto shadow_bounds = menu_rect.make_outset(24.0f, 24.0f);
  canvas->save_layer(&shadow_bounds, &shadow_layer);
  canvas->draw_round_rect(menu_rect.make_offset(0.0f, 4.0f), kMenuRadius, kMenuRadius, shadow);
  canvas->restore();

  Paint background;
  background.set_anti_alias(true);
  background.set_color(kMenuBgColor);
  canvas->draw_round_rect(menu_rect, kMenuRadius, kMenuRadius, background);

  if (hovered_item_ >= 0) {
    Paint hover;
    hover.set_anti_alias(true);
    hover.set_color(kMenuHoverColor);
    const float hover_y =
      kOuterPadding + kMenuPadding + static_cast<float>(hovered_item_) * kMenuItemHeight;
    canvas->draw_round_rect(
      Rect::make_xywh(
        kOuterPadding + kMenuPadding, hover_y, menu_width_ - kMenuPadding * 2.0f, kMenuItemHeight
      ),
      8.0f,
      8.0f,
      hover
    );
  }

  Paint border;
  border.set_anti_alias(true);
  border.set_style(PaintStyle::Stroke);
  border.set_stroke_width(1.0f);
  border.set_color(kMenuBorderColor);
  canvas->draw_round_rect(menu_rect.make_inset(0.5f, 0.5f), kMenuRadius, kMenuRadius, border);

  for (auto &text : item_texts_) {
    text.draw(canvas);
  }
}

bool ContextMenu::on_mouse_move(const float x, const float y) {
  // 指针形状随悬停的菜单项变化；离开菜单项后沿用窗口的默认指针
  const int item = item_index_at(x, y);
  set_cursor(item >= 0 ? std::optional(CursorShape::Hand) : std::nullopt);
  if (item == hovered_item_) return true;
  hovered_item_ = item;
  request_repaint();
  return true;
}

void ContextMenu::on_mouse_leave(const float x, const float y) {
  static_cast<void>(x);
  static_cast<void>(y);
  set_cursor(std::nullopt);
  hide();
}

bool ContextMenu::on_mouse_release(const MouseButton button, const float x, const float y) {
  if (button != MouseButton::Left) return false;
  const int clicked_item = item_index_at(x, y);
  set_cursor(std::nullopt);
  hide();
  if (clicked_item >= 0) {
    item_clicked.emit(static_cast<std::size_t>(clicked_item));
  }
  return true;
}

int ContextMenu::item_index_at(const float x, const float y) const noexcept {
  const float content_x = x - kOuterPadding;
  const float content_y = y - kOuterPadding;
  if (
    content_x < kMenuPadding || content_x >= menu_width_ - kMenuPadding || content_y < kMenuPadding
    || content_y >= menu_height() - kMenuPadding
  ) {
    return -1;
  }

  const auto index = static_cast<std::size_t>((content_y - kMenuPadding) / kMenuItemHeight);
  return index < items_.size() ? static_cast<int>(index) : -1;
}

float ContextMenu::menu_height() const noexcept {
  return kMenuPadding * 2.0f + static_cast<float>(items_.size()) * kMenuItemHeight;
}

} // namespace yuri::ui::components
