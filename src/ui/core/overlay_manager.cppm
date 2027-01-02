export module yuri.ui.core:overlay_manager;

import :widget_base;
import std;

export namespace yuri::ui {

/** 同一层内后打开的浮层位于上方。 */
enum class OverlayLayer : std::uint8_t { Decoration, Notification, Popup, Menu, Modal, Tooltip };

/** 手动放置或相对锚点放置。 */
enum class Placement : std::uint8_t { Manual, Top, Bottom, Left, Right, Center, Cover };

/** 窗口覆盖层的定位和交互策略。 */
struct OverlayOptions {
  OverlayLayer layer = OverlayLayer::Popup; // 绘制层级
  Widget *anchor = nullptr;                 // 定位锚点，点击锚点由其自身处理
  Placement placement = Placement::Manual;  // 首选方向
  float gap = 0.f;                          // 与锚点的间隔
  bool auto_flip = true;                    // 空间不足时翻转方向
  bool keep_in_window = true;               // 将自动定位的浮层限制在窗口内
  bool dismiss_on_outside_press = false;    // 外部按下时关闭
  bool dismiss_on_escape = false;           // Esc 关闭
  bool dismiss_on_focus_lost = false;       // 失焦关闭
  bool consume_outside_press = false;       // 关闭时拦截本次按下
  bool modal = false;                       // 阻止鼠标事件到达下层
  bool remove_with_anchor = false;          // 锚点离开窗口时释放浮层
  std::function<void()> on_dismiss;         // 隐藏时同步业务状态
};

/** 每个窗口独立管理浮层的顺序、锚点和关闭策略。 */
class OverlayManager final {
public:
  /** 按绘制顺序获取覆盖层。 */
  [[nodiscard]] std::span<Widget *const> ordered() const noexcept {
    return order_;
  }

  /** 获取最上方可见模态层。 */
  [[nodiscard]] Widget *modal() const noexcept;

private:
  friend class WindowBase;

  /** 在所属层级内置顶。 */
  void raise(Widget *overlay);

  /** 移除对象，清理随子树失效的锚点。 */
  std::vector<Widget *> forget(const Widget &subtree) noexcept;

  /** 初始化或更新锚点位置。 */
  void position(Widget &overlay, const Widget &root);

  /** 处理外部按下，返回是否拦截输入。 */
  bool outside_press(float x, float y, const Widget &root, bool context_request);

  /** 隐藏一个浮层并通知拥有者。 */
  void dismiss(Widget *overlay) const;

  /** 处理 Esc 或失焦导致的关闭，返回是否消费了 Esc。 */
  bool dismiss_transient(bool focus_lost);

  /** 菜单内拦截滚轮，菜单外滚动时先收起菜单。 */
  bool menu_wheel(float x, float y);

  /** 获取锚点在宿主中的可见边界，隐藏时返回空。 */
  [[nodiscard]] static std::optional<graphics::Rect>
  anchor_bounds(const Widget &anchor, const Widget &root);

  std::vector<Widget *> order_;                                // 从下到上
  std::unordered_map<const Widget *, OverlayOptions> options_; // 每个浮层的配置
};

Widget *OverlayManager::modal() const noexcept {
  for (auto *entry : std::views::reverse(order_)) {
    if (entry->visible() && options_.at(entry).modal) {
      return entry;
    }
  }
  return nullptr;
}

void OverlayManager::raise(Widget *overlay) {
  const auto layer = options_.at(overlay).layer;
  std::erase(order_, overlay);
  const auto it = std::ranges::find_if(order_, [&](const auto *item) {
    return options_.at(item).layer > layer;
  });
  order_.insert(it, overlay);
}

std::vector<Widget *> OverlayManager::forget(const Widget &subtree) noexcept {
  std::vector<Widget *> removed;
  if (options_.erase(&subtree)) {
    std::erase(order_, &subtree);
  }
  for (auto *overlay : order_) {
    auto &options = options_.at(overlay);
    for (const auto *node = options.anchor; node; node = node->parent_) {
      if (node != &subtree) {
        continue;
      }
      // 锚点可能正在析构，此时不回调业务对象。
      if (options.remove_with_anchor) {
        removed.push_back(overlay);
      }
      options.anchor = nullptr;
      options.on_dismiss = {};
      overlay->set_visible(false);
      break;
    }
  }
  return removed;
}

std::optional<graphics::Rect>
OverlayManager::anchor_bounds(const Widget &anchor, const Widget &root) {
  auto rect = anchor.local_bounds();
  auto visible = rect;
  for (auto *node = &anchor; node && node != &root; node = node->parent_) {
    if (!node->visible()) {
      return std::nullopt;
    }
    // 与鼠标命中保持一致，滚出父视口时关闭锚定浮层。
    visible = visible.intersect(node->local_bounds()).make_offset(node->x(), node->y());
    if (visible.is_empty()) {
      return std::nullopt;
    }
    rect = rect.make_offset(node->x(), node->y());
    if (node->parent_) {
      if (const auto *viewport = node->parent_->child_viewport()) {
        visible = visible.intersect(viewport->bounds);
        if (visible.is_empty()) {
          return std::nullopt;
        }
        visible = viewport->transform.map_rect(visible);
        rect = viewport->transform.map_rect(rect);
      }
    }
  }
  if (visible.intersect(root.local_bounds()).is_empty()) {
    return std::nullopt;
  }
  return rect;
}

void OverlayManager::position(Widget &overlay, const Widget &root) {
  const auto &opts = options_.at(&overlay);
  if (!opts.anchor || !overlay.visible()) {
    return;
  }
  const auto anchor = anchor_bounds(*opts.anchor, root);
  if (!anchor) {
    dismiss(&overlay);
    return;
  }
  if (opts.placement == Placement::Manual) {
    return;
  }
  if (opts.placement == Placement::Cover) {
    overlay.set_geometry(*anchor);
    return;
  }
  const auto size = overlay.desired_size();
  const auto w = size.width, h = size.height;
  float x = anchor->left + (anchor->width() - w) * 0.5f;
  float y = anchor->top + (anchor->height() - h) * 0.5f;
  const auto place =
    [&](
      const bool before, const float low, const float high, const float extent, const float limit
    ) {
      const auto start = low - opts.gap - extent, end = high + opts.gap;
      bool use_start = before;
      if (opts.auto_flip && (before ? start < 0 : end + extent > limit)) {
        use_start = low > limit - high;
      }
      return use_start ? start : end;
    };
  if (opts.placement == Placement::Top || opts.placement == Placement::Bottom) {
    y = place(opts.placement == Placement::Top, anchor->top, anchor->bottom, h, root.height());
  } else if (opts.placement == Placement::Left || opts.placement == Placement::Right) {
    x = place(opts.placement == Placement::Left, anchor->left, anchor->right, w, root.width());
  }
  if (opts.keep_in_window) {
    x = std::clamp(x, 0.f, std::max(0.f, root.width() - w));
    y = std::clamp(y, 0.f, std::max(0.f, root.height() - h));
  }
  overlay.set_geometry(std::round(x), std::round(y), w, h);
}

void OverlayManager::dismiss(Widget *overlay) const {
  if (!overlay->visible()) {
    return;
  }
  const auto callback = options_.at(overlay).on_dismiss;
  overlay->set_visible(false);
  if (callback) {
    callback();
  }
}

bool OverlayManager::outside_press(
  const float x,
  const float y,
  const Widget &root,
  const bool context_request
) {
  for (auto *entry : std::views::reverse(order_)) {
    if (!entry->visible()) {
      continue;
    }
    const auto &opts = options_.at(entry);
    if (entry->accepts_hit(x, y)) {
      return false;
    }
    if (opts.dismiss_on_outside_press) {
      if (opts.anchor && opts.placement != Placement::Manual && !opts.modal) {
        auto bounds = anchor_bounds(*opts.anchor, root);
        if (bounds && bounds->contains(x, y)) {
          return false;
        }
      }
      // 在另一行右击时，允许同一次按下继续寻找新的菜单锚点。
      const bool switch_menu = context_request && opts.layer == OverlayLayer::Menu;
      const bool consume = opts.modal || (opts.consume_outside_press && !switch_menu);
      dismiss(entry);
      return consume;
    }
    if (opts.modal) {
      return true;
    }
  }
  return false;
}

bool OverlayManager::menu_wheel(const float x, const float y) {
  for (auto *entry : std::views::reverse(order_)) {
    const auto &opts = options_.at(entry);
    if (opts.layer < OverlayLayer::Menu) {
      break;
    }
    if (!entry->visible()) {
      continue;
    }
    if (opts.modal) {
      break;
    }
    if (opts.layer != OverlayLayer::Menu) {
      continue;
    }
    if (entry->accepts_hit(x, y)) {
      return true;
    }
    dismiss(entry);
    break;
  }
  return false;
}

bool OverlayManager::dismiss_transient(const bool focus_lost) {
  // 回调可能改变栈，使用副本并在每次访问前检查归属。
  const auto snapshot = order_;
  for (auto *entry : std::views::reverse(snapshot)) {
    if (!options_.contains(entry) || !entry->visible()) {
      continue;
    }
    const auto &opts = options_.at(entry);
    if (focus_lost) {
      if (opts.dismiss_on_focus_lost) {
        dismiss(entry);
      }
    } else if (opts.dismiss_on_escape) {
      dismiss(entry);
      return true;
    } else if (opts.modal) {
      break;
    }
  }
  return false;
}

} // namespace yuri::ui
