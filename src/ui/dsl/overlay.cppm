export module yuri.ui.dsl:overlay;

import std;
import :base;
import yuri.ui.core;
import yuri.ui.components;
import yuri.ui.layout;

export namespace yuri::ui::dsl {

/** 由可写布尔属性控制的锚定弹窗。 */
class Popup {
public:
  /**
   * 指定控制弹窗的状态。
   * @param open 窗口关闭时同步写回 false
   */
  explicit Popup(Property<bool> &open) : open_(open.expression()) {
    options_.placement = Placement::Bottom;
    options_.remove_with_anchor = true;
    options_.on_dismiss = [set = open.setter()] {
      set(false);
    };
  }

  /**
   * 设置首选方向。
   * @param value 相对锚点的方向
   */
  Popup &&placement(const Placement value) && {
    options_.placement = value;
    return std::move(*this);
  }

  /**
   * 设置与锚点的间距。
   * @param value 逻辑像素
   */
  Popup &&gap(const float value) && {
    options_.gap = value;
    return std::move(*this);
  }

  /** 按下外部区域时关闭。 */
  Popup &&dismiss_on_outside_press() && {
    options_.dismiss_on_outside_press = true;
    return std::move(*this);
  }

  /** 按 Esc 时关闭。 */
  Popup &&dismiss_on_escape() && {
    options_.dismiss_on_escape = true;
    return std::move(*this);
  }

  /** 阻止弹层外的触摸继续到达下层控件。 */
  Popup &&modal() && {
    options_.modal = true;
    return std::move(*this);
  }

  /** 窗口失焦时关闭。 */
  Popup &&dismiss_on_focus_lost() && {
    options_.dismiss_on_focus_lost = true;
    return std::move(*this);
  }

  /**
   * 设置弹窗内容。
   * @param node 子树
   */
  template <Buildable N>
  Popup &&content(N &&node) && {
    content_ = std::make_shared<Create>(detail::to_create(std::forward<N>(node)));
    return std::move(*this);
  }

  /**
   * 订阅状态，支持先构建子树再挂到窗口。
   * @param anchor 声明弹窗的控件
   */
  void install(Widget &anchor) const {
    if (!content_) {
      throw std::logic_error("Popup 需要 content");
    }
    auto update = [&anchor, options = options_, content = content_](const bool visible) mutable {
      auto *host = anchor.attached_window();
      if (!host) {
        return;
      }
      auto *popup =
        host->overlay_for(anchor, options.modal ? OverlayLayer::Modal : OverlayLayer::Popup);
      if (!visible) {
        if (popup) {
          host->hide_overlay(popup);
        }
        return;
      }
      if (!popup) {
        auto root = std::make_unique<Widget>();
        root->set_layout(new layout::VBoxLayout());
        (*content)(*root);
        options.anchor = &anchor;
        host->add_overlay(root.get(), options);
        popup = root.release();
      }
      // 首次挂载可能早于锚点布局，此时由窗口在布局结束后定位。
      if (anchor.local_bounds().is_empty()) {
        popup->set_visible(true);
      } else {
        host->show_overlay(popup);
      }
    };
    anchor.connect(anchor.triggers().attached, [update, open = open_]() mutable {
      update(open.get());
    });
    anchor.events().append(open_.bind(std::move(update)));
  }

private:
  Expression<const bool &> open_;   // 开关状态
  OverlayOptions options_;          // 定位和关闭策略
  std::shared_ptr<Create> content_; // 延迟创建内容
};

/** 菜单项，空标题表示不可点击的分隔线。 */
struct MenuItem {
  std::optional<std::string> title; // 项目名
  std::function<void()> callback;   // 选中操作

  /**
   * 添加点击回调。
   * @param fn 选中时执行
   */
  MenuItem &&on_click(std::function<void()> fn) && {
    callback = std::move(fn);
    return std::move(*this);
  }
};

/** 创建不可交互的菜单分隔线。 */
MenuItem MenuSeparator() {
  return {};
}

/** 复用窗口的上下文菜单，仅在第一次请求时创建。 */
class Menu {
public:
  /**
   * 声明菜单。
   * @param items 菜单项或分隔线
   */
  template <typename... Items>
    requires(std::same_as<std::remove_cvref_t<Items>, MenuItem> && ...)
  explicit Menu(Items &&...items) : items_ { std::forward<Items>(items)... } {
  }

  /**
   * 在锚点上安装右键入口。
   * @param anchor 锚点控件
   */
  void install(Widget &anchor) const {
    anchor.triggers().context_menu =
      [&anchor, items = std::make_shared<std::vector<MenuItem>>(items_)] {
        auto *host = anchor.attached_window();
        if (!host) return;
        auto *menu =
          static_cast<components::ContextMenu *>(host->overlay_for(anchor, OverlayLayer::Menu));
        if (!menu) {
          std::vector<components::ContextMenuItem> entries;
          for (const auto &item : *items) {
            if (item.title)
              entries.emplace_back(*item.title);
            else
              entries.emplace_back();
          }
          menu = new components::ContextMenu(std::move(entries), &anchor, true);
          menu->connect(menu->item_clicked, [items](const std::size_t index) {
            const auto &fn = (*items)[index].callback;
            if (fn) fn();
          });
        }
        menu->popup_at_cursor();
      };
  }

private:
  std::vector<MenuItem> items_; // 菜单项
};

} // namespace yuri::ui::dsl
