//
// 通用弹出式上下文菜单
//

export module yuri.ui.components:context_menu;

import yuri.ui.core;
import yuri.core;
import yuri.graphics;
import yuri.ui.render;
import yuri.ui.theme;
import yuri.ui.style;
import yuri.ui.animation;
import yuri.ui.layout.core;
import std;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::render;

namespace yuri::ui::components {

constexpr float kDefaultMenuWidth = 156.0f; // 默认菜单宽度
constexpr float kMenuPadding = 6.0f;        // 菜单内边距
constexpr float kMenuItemHeight = 36.0f;    // 菜单项高度
constexpr float kMenuRadius = 12.0f;        // 菜单圆角

} // namespace yuri::ui::components

export namespace yuri::ui::components {

/** 上下文菜单项。 */
class ContextMenuItem {
public:
  /** 创建上下文菜单项。 */
  explicit ContextMenuItem(std::string name, std::function<void()> action = {});

  /** 创建分隔线。 */
  ContextMenuItem() = default;

  /** 当前条目是否为分隔线。 */
  [[nodiscard]] bool separator() const noexcept {
    return separator_;
  }

  /** 获取菜单项名称。 */
  [[nodiscard]] const std::string &name() const noexcept;

private:
  friend class ContextMenu;
  std::function<void()> action_; // 可选操作，菜单重建时随条目替换
  bool separator_ = true;        // 分隔条不接收点击
  std::string name_;             // 菜单项名称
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
  explicit ContextMenu(
    std::vector<ContextMenuItem> items,
    Widget *anchor,
    bool remove_with_anchor = false
  );

  /** 更新菜单项。 */
  void set_items(std::vector<ContextMenuItem> items);

  /** 在鼠标当前位置弹出菜单。 */
  void popup_at_cursor();

  /** 在窗口指定位置弹出菜单。 */
  void popup(float x, float y);

  /** 隐藏菜单。 */
  void hide();

  /** 绘制上下文菜单。 */
  void paint(Canvas *canvas) override;

  Signal<std::size_t> item_clicked {}; // 菜单项点击事件

protected:
  /** 更新菜单项悬浮状态。 */
  bool on_mouse_move(float x, float y) override;

  /** 指针离开时清除菜单项高亮，关闭策略由窗口处理。 */
  void on_mouse_leave(float x, float y) override;

  /** 菜单内部的按键不向窗口内容传播。 */
  bool on_mouse_press(MouseButton, float, float) override {
    return true;
  }

  /** 处理菜单项点击。 */
  bool on_mouse_release(MouseButton button, float x, float y) override;

private:
  /** 根据坐标获取菜单项索引。 */
  [[nodiscard]] int item_index_at(float x, float y) const noexcept;

  /** 获取菜单当前高度。 */
  [[nodiscard]] float menu_height() const noexcept;

  std::vector<ContextMenuItem> items_;    // 菜单项
  std::vector<RenderText> item_texts_ {}; // 菜单项渲染节点
  std::vector<float> offsets_;            // 每项起点与末尾边界
  float menu_width_ = kDefaultMenuWidth;  // 菜单宽度
  Point origin_;                          // 与指针相邻的入场动画原点
  float reveal_ = 1.0f;                   // 菜单入场进度
  int hovered_item_ = -1;                 // 当前悬浮菜单项
};

ContextMenuItem::ContextMenuItem(std::string name, std::function<void()> action) :
  action_(std::move(action)), separator_(false), name_(std::move(name)) {
}

const std::string &ContextMenuItem::name() const noexcept {
  return name_;
}

ContextMenu::ContextMenu(
  std::vector<ContextMenuItem> items,
  Widget *anchor,
  const bool remove_with_anchor
) : MouseWidget(nullptr) {
  set_items(std::move(items));
  set_visible(false);
  // 菜单是窗口的覆盖层：绘制在整棵控件树之上，挂在按键所在的窗口上
  if (anchor != nullptr) {
    if (auto *host = anchor->attached_window()) {
      host->add_overlay(
        this,
        {
          .layer = OverlayLayer::Menu,
          .anchor = anchor,
          .dismiss_on_outside_press = true,
          .dismiss_on_escape = true,
          .dismiss_on_focus_lost = true,
          .consume_outside_press = true,
          .remove_with_anchor = remove_with_anchor,
          .on_dismiss =
            [this] {
              if (reveal_ < 1.f) {
                animation_manager->cancel(&reveal_);
              }
              hovered_item_ = -1;
              set_cursor(std::nullopt);
            },
        }
      );
    }
  }
}

void ContextMenu::set_items(std::vector<ContextMenuItem> items) {
  // 延迟菜单每次打开都刷新操作；标题未变时复用字形和原有布局。
  const bool same_labels =
    !items.empty() && std::ranges::equal(items_, items, [](const auto &a, const auto &b) {
      return a.separator() == b.separator() && a.name() == b.name();
    });
  items_ = std::move(items);
  if (same_labels) {
    return;
  }
  hovered_item_ = -1;
  offsets_ = { kMenuPadding };
  item_texts_.clear();
  item_texts_.reserve(items_.size());

  for (std::size_t index = 0; index < items_.size(); ++index) {
    offsets_.push_back(offsets_.back() + (items_[index].separator() ? 9.f : kMenuItemHeight));
    auto &text = item_texts_.emplace_back(items_[index].name());
    text.set_font_size(13.5f);
    text.set_alignment(Alignment::CenterLeft);
    text.update(Rect::make_xywh(18.0f, offsets_[index], menu_width_ - 36.0f, kMenuItemHeight));
  }

  set_geometry(x(), y(), menu_width_, menu_height());
  if (items_.empty()) {
    hide();
  }
}

void ContextMenu::popup_at_cursor() {
  if (!attached_window()) {
    return;
  }
  const auto cursor_position = window().cursor_position();
  popup(cursor_position.x, cursor_position.y);
}

void ContextMenu::popup(const float x, const float y) {
  auto *const host = attached_window();
  if (items_.empty() || host == nullptr) {
    return;
  }

  // 靠近右边缘或下边缘时向反方向展开，保留圆角和阴影所需的空隙。
  const auto place = [](float cursor, float size, float viewport) {
    const float limit = std::max(0.f, viewport - size);
    const float inset = std::min(kMenuPadding, limit * .5f);
    if (cursor > limit - inset) {
      cursor -= size - 1.f;
    }
    return std::clamp(cursor, inset, limit - inset);
  };
  const float menu_x = place(x, menu_width_, static_cast<float>(host->content_width()));
  const float menu_y = place(y, menu_height(), static_cast<float>(host->content_height()));
  origin_ = Point::make(x - menu_x, y - menu_y);
  move(menu_x, menu_y);
  host->show_overlay(this);
  if (style::prefers_reduced_motion()) {
    animation_manager->cancel(&reveal_);
    reveal_ = 1.f;
  } else {
    reveal_ = 0.f;
    start_animation(0.f, 1.f, 125.f, &reveal_, animation::CubicBezier::EaseOut());
  }
}

void ContextMenu::hide() {
  if (auto *host = attached_window()) {
    host->hide_overlay(this);
  } else {
    set_visible(false);
  }
}

void ContextMenu::paint(Canvas *canvas) {
  const auto menu_rect = local_bounds();
  const auto &scheme = theme::theme();
  const auto &palette = scheme.colors;

  const auto shadow_bounds = menu_rect.make_outset(24.0f, 24.0f);
  if (reveal_ < 1.f) {
    // 只在入场的几帧合成菜单局部，点击命中始终沿用最终布局。
    const float scale = std::lerp(.955f, 1.f, reveal_);
    canvas->save_layer_alpha(shadow_bounds, reveal_);
    canvas->translate(origin_.x, origin_.y);
    canvas->scale(scale, scale);
    canvas->translate(-origin_.x, -origin_.y);
  }

  Paint shadow_layer;
  shadow_layer.set_blur_sigma(8.0f);
  Paint shadow;
  shadow.set_anti_alias(true);
  shadow.set_color(from_argb(42, 15, 23, 42));
  canvas->save_layer(&shadow_bounds, &shadow_layer);
  canvas->draw_round_rect(menu_rect.make_offset(0.0f, 4.0f), kMenuRadius, kMenuRadius, shadow);
  canvas->restore();

  Paint background;
  background.set_anti_alias(true);
  background.set_color(palette.surface_solid);
  canvas->draw_round_rect(menu_rect, kMenuRadius, kMenuRadius, background);

  if (hovered_item_ >= 0) {
    Paint hover;
    hover.set_anti_alias(true);
    hover.set_color(with_alpha_f(palette.accent, scheme.dark ? .15f : .09f));
    const float hover_y = offsets_[hovered_item_];
    canvas->draw_round_rect(
      Rect::make_xywh(kMenuPadding, hover_y, menu_width_ - kMenuPadding * 2.0f, kMenuItemHeight),
      8.0f,
      8.0f,
      hover
    );
  }

  Paint border;
  border.set_anti_alias(true);
  border.set_style(PaintStyle::Stroke);
  border.set_stroke_width(1.0f);
  border.set_color(palette.border);
  canvas->draw_round_rect(menu_rect.make_inset(0.5f, 0.5f), kMenuRadius, kMenuRadius, border);

  for (std::size_t i = 0; i < items_.size(); ++i) {
    if (items_[i].separator()) {
      const float y = (offsets_[i] + offsets_[i + 1]) * 0.5f;
      canvas->draw_line(12.f, y, menu_width_ - 12.f, y, border);
    } else {
      item_texts_[i].set_color(
        static_cast<int>(i) == hovered_item_ ? palette.accent : palette.text_title
      );
      item_texts_[i].draw(canvas);
    }
  }
  if (reveal_ < 1.f) {
    canvas->restore();
  }
}

bool ContextMenu::on_mouse_move(const float x, const float y) {
  // 指针形状随悬停的菜单项变化；离开菜单项后沿用窗口的默认指针
  const int item = item_index_at(x, y);
  set_cursor(item >= 0 ? std::optional(CursorShape::Hand) : std::nullopt);
  if (item == hovered_item_) {
    return true;
  }
  hovered_item_ = item;
  request_repaint();
  return true;
}

void ContextMenu::on_mouse_leave(const float x, const float y) {
  static_cast<void>(x);
  static_cast<void>(y);
  set_cursor(std::nullopt);
  if (std::exchange(hovered_item_, -1) >= 0) {
    request_repaint();
  }
}

bool ContextMenu::on_mouse_release(const MouseButton button, const float x, const float y) {
  if (button != MouseButton::Left || !visible()) {
    return false;
  }
  const int clicked_item = item_index_at(x, y);
  set_cursor(std::nullopt);
  // 选中操作可能重建列表并释放菜单，先保留回调，执行之后不再访问成员。
  auto action = clicked_item >= 0 ? items_[clicked_item].action_ : std::function<void()> {};
  hide();
  if (clicked_item >= 0) {
    item_clicked.emit(static_cast<std::size_t>(clicked_item));
  }
  if (action) {
    action();
  }
  return true;
}

int ContextMenu::item_index_at(const float x, const float y) const noexcept {
  if (
    x < kMenuPadding || x >= menu_width_ - kMenuPadding || y < kMenuPadding
    || y >= menu_height() - kMenuPadding
  ) {
    return -1;
  }

  const auto index =
    static_cast<std::size_t>(std::ranges::upper_bound(offsets_, y) - offsets_.begin() - 1);
  return index < items_.size() && !items_[index].separator() ? static_cast<int>(index) : -1;
}

float ContextMenu::menu_height() const noexcept {
  return offsets_.back() + kMenuPadding;
}

} // namespace yuri::ui::components
