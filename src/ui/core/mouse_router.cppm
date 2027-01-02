//
// 鼠标路由器：集中保存一棵控件树的悬停路径、按键捕获和指针捕获，把指针事件分发到可交互控件。
// 纯 Widget 只是命中路径上的中间层，不占用任何鼠标状态，也不会收到回调。
//
// 性能上依赖三点：
// - 命中时沿上一次的路径逐级核对，路径没有变化就原地更新坐标，不重建、不分配；
// - 路径项带着逐层下探时算好的本地坐标，一次指针移动不访问任何父指针；
// - 命中检测对每个兄弟控件调用 Widget::contains()，它必须保持 inline：命名模块里类内定义的成员函数
//   不再隐式 inline，别的模块单元（同模块的另一个分区也算）只拿到声明，
//   每扫描一个兄弟控件就多一次函数调用。
//
export module yuri.ui.core:mouse_router;

import :mouse_widget;
import :overlay_manager;
import yuri.platform;
import std;

using yuri::graphics::Point; // 控件坐标系下的位置

export namespace yuri::ui {

/**
 * 鼠标路由器。
 *
 * 命中：从入口控件自上而下查找指针所在的可见分支，宿主的覆盖层优先于子控件，子控件按绘制顺序从上到下。
 * 可交互容器可以通过 intercept_children() 在命中阶段接管，使指针不再下发给子控件。
 *
 * 分发：
 * - enter 由外向内，leave 由内向外，两者不传播。
 * - move 发给悬停路径以及所有按键捕获路径上的可交互控件，同一事件每个控件只收到一次。
 * - press 由内向外传播，某个控件处理后就不再向外层传播；松开只发给曾收到按下的控件。
 * - wheel 由内向外传播，直到某个控件处理，适合让嵌套的滚动区域在边界处把滚动交给外层。
 *
 * 回调在分发过程中同步调用。处理器可以销毁自己或删除子控件，路由器的缓冲在这种用法下保持有效；
 * 但处理器不得在回调里再次分发事件。
 */
class MouseRouter final {
public:
  /** 命中路径上的一项：路径上的控件、它的可交互部分，以及指针在它坐标系里的位置。 */
  struct Hit {
    Widget *widget = nullptr;       // 路径上的控件，包含不参与鼠标分发的中间层
    MouseWidget *handler = nullptr; // 控件的可交互部分，纯 Widget 为空
    float x = 0.f;                  // 指针在该控件坐标系下的横坐标
    float y = 0.f;                  // 指针在该控件坐标系下的纵坐标
  };

  /** 创建没有入口控件的路由器，此时全部事件都被忽略。 */
  MouseRouter() = default;

  /**
   * 设置事件入口；入口控件必须比路由器活得久。
   * @param root 入口控件，空指针表示不再接受事件
   */
  inline void set_root(Widget *root) noexcept {
    root_ = root;
  }

  /** 获取事件入口控件。 */
  [[nodiscard]] inline Widget *root() const noexcept {
    return root_;
  }

  /**
   * 设置宿主的覆盖层，命中时它们排在入口控件的子控件之前。
   * 覆盖层是宿主的一部分，路由器只借用它；不设置时没有覆盖层。
   * @param overlays 覆盖层，由下到上排列，必须比路由器活得久
   */
  inline void set_overlays(const OverlayManager &overlays) noexcept {
    overlays_ = &overlays;
  }

  /**
   * 只同步悬停，不发送移动事件；指针进入入口范围，或控件在静止的指针下移动、显示、隐藏后调用。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   */
  void hover(float x, float y);

  /**
   * 指针移动到入口坐标。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   */
  void motion(float x, float y);

  /**
   * 鼠标按键按下。先同步悬停，再由内向外分发。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   * @param button 按下的按键
   */
  void press(float x, float y, MouseButton button);

  /**
   * 鼠标按键松开。只发给曾收到该按键按下的控件，没有配对的按下时不做任何事。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   * @param button 松开的按键
   */
  void release(float x, float y, MouseButton button);

  /**
   * 滚轮，沿悬停路径由内向外传播。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量
   */
  void wheel(float x, float y, float delta_x, float delta_y);

  /** 指针离开入口范围：清除悬停，按键捕获保持不变；离开回调使用最近一次事件的坐标。 */
  void leave() noexcept;

  /**
   * 指针离开入口范围，离开回调使用给定的坐标。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   */
  void leave(float x, float y) noexcept;

  /** 清除全部鼠标状态并发出 leave 回调；宿主隐藏或丢弃控件树时调用。 */
  void reset() noexcept;

  /** 模态层接管输入时解除下层捕获，保留指针位置用于重新命中。 */
  void cancel_capture() noexcept;

  /**
   * 一棵子树即将销毁或脱离宿主：丢弃它（含后代）的悬停、按键和指针捕获状态，不产生回调。
   * @param subtree 子树的根控件
   */
  void forget(const Widget &subtree) noexcept;

  /**
   * 捕获指针：之后的移动、按键和滚轮事件只发给该控件及其外层，悬停暂停更新。
   * @param widget 发起捕获的可交互控件
   */
  void grab(MouseWidget &widget);

  /** 结束指针捕获，悬停在下一次指针移动时重新计算。 */
  void ungrab() noexcept;

  /** 是否有控件持有指针捕获。 */
  [[nodiscard]] inline bool has_grab() const noexcept {
    return !grab_.empty();
  }

  /**
   * 控件是否是当前命中路径的最内层可交互控件，即指针正下方的事件目标。
   * @param widget 待查询的控件
   * @return 控件是事件目标时为真
   */
  [[nodiscard]] bool is_mouse_target(const MouseWidget &widget) const noexcept;

  /** 指针是否位于入口控件的可见范围内。 */
  [[nodiscard]] inline bool is_pointer_inside() const noexcept {
    return inside_;
  }

  /** 获取当前悬停路径，由外向内。 */
  [[nodiscard]] inline std::span<const Hit> hover_path() const noexcept {
    return hover_;
  }

  /**
   * 取走“鼠标状态自上次询问后发生变化”的标记。
   * 悬停路径、按键按下或指针捕获发生变化时置位，宿主据此请求一帧重绘并重新解析指针形状；
   * 指针移动但状态不变时不置位，因此不会引起重绘。
   * @return 自上次调用以来状态是否变化
   */
  [[nodiscard]] inline bool take_state_changed() noexcept {
    return std::exchange(state_changed_, false);
  }

private:
  using Path = std::vector<Hit>; // 命中路径或捕获路径，由外向内

  /**
   * 自上而下追踪指针所在的分支，并与上一次的悬停路径逐级比较。
   * 路径与上次完全一致时只原地更新坐标，这是绝大多数指针移动走的分支；
   * 从第一处不同开始，路径项写进 next_。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   * @param changed 接收路径是否与上次不同
   * @return 新旧路径公共前缀的长度，仅在路径不同时有意义
   */
  std::size_t trace(float x, float y, bool &changed);

  /**
   * 重新命中并把悬停路径切换到新的命中结果，产生 enter 和 leave 回调。
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   */
  void update_hover(float x, float y);

  /** 清空悬停路径，由内向外发出 leave 回调。 */
  void clear_hover() noexcept;

  /** 从内向外取出旧命中项，回调允许清除剩余路径。 */
  void send_leave() noexcept;

  /**
   * 把移动事件由内向外发给一条路径上的可交互控件。
   * @param path 待分发的路径
   * @param x 入口坐标系下的横坐标，仅在换算坐标时使用
   * @param y 入口坐标系下的纵坐标，仅在换算坐标时使用
   * @param relocate 路径项的坐标是否已经过时：捕获路径在按下后几何可能变化，需要按当前几何重新换算
   * @param dedupe 是否与其他路径一起分发；为真时用分发序号保证每个控件只收到一次
   */
  void send_move(const Path &path, float x, float y, bool relocate, bool dedupe) const;

  /**
   * 从一条路径上去掉属于某棵子树的部分。
   * @param path 待清理的路径
   * @param subtree 子树的根控件
   */
  void drop_subtree(Path &path, const Widget &subtree) noexcept;

  /** 重新统计还有哪些按键处于按下状态。 */
  void recount_pressed() noexcept;

  /**
   * 按当前几何把入口坐标换算成某个控件的本地坐标。
   * 只用于按下后几何可能变化的捕获路径，以及离开回调。
   * @param widget 目标控件
   * @param x 入口坐标系下的横坐标
   * @param y 入口坐标系下的纵坐标
   * @return 控件坐标系下的位置
   */
  [[nodiscard]] Point local_position(const Widget &widget, float x, float y) const noexcept;

  /**
   * 控件及其全部祖先（到入口为止）是否都可见。
   * @param widget 待检查的控件
   * @return 链路上没有任何隐藏控件时为真
   */
  [[nodiscard]] bool effectively_visible(const Widget &widget) const noexcept;

  /**
   * 控件是否位于某棵子树里（含子树的根）。
   * @param widget 待判断的控件
   * @param subtree 子树的根控件
   * @return 控件是子树的根或后代时为真
   */
  [[nodiscard]] static bool in_subtree(const Widget &widget, const Widget &subtree) noexcept;

  Widget *root_ = nullptr;                   // 事件入口控件
  const OverlayManager *overlays_ = nullptr; // 宿主的覆盖层，由下到上；空指针表示没有覆盖层
  Path hover_;                               // 当前悬停路径，由外向内
  Path next_;                                // 路径变化时接收新路径项的缓冲
  Path leaving_;                             // 正在发出 leave 回调的路径项，由内向外
  Path dispatch_;                            // 分发事件时使用的路径副本
  Path cancelling_;                          // 正在取消的按键捕获
  Path grab_;                                // 持有指针捕获的控件及其外层，由外向内
  std::array<Path, platform::kMouseButtonCount> pressed_ {}; // 各按键按下时收到事件的控件，由外向内
  float last_x_ = 0.f;                                       // 最近一次事件在入口坐标系下的横坐标
  float last_y_ = 0.f;                                       // 最近一次事件在入口坐标系下的纵坐标
  std::uint32_t stamp_ = 0;                                  // 移动事件的分发序号，用于去重
  unsigned pressed_count_ = 0;                               // 处于按下状态的按键数量
  bool state_changed_ = false;      // 悬停、按下或捕获状态自上次取走后是否变化
  bool cancelling_capture_ = false; // 防止取消回调重复进入
  bool inside_ = false;             // 指针是否位于入口控件的可见范围内
};

std::size_t MouseRouter::trace(const float x, const float y, bool &changed) {
  next_.clear();
  inside_ = false;
  auto *widget = root_;
  // 指针不在入口范围内：新的命中路径为空，旧路径全部离开
  const bool outside = widget == nullptr || !widget->visible() || x < 0.f || y < 0.f
                       || x >= widget->width_ || y >= widget->height_;
  if (outside) {
    changed = !hover_.empty();
    return 0;
  }
  inside_ = true;

  // 模态层截断向根控件的冒泡，只有更高的浮层和模态层自身参与命中。
  auto *const modal = overlays_ ? overlays_->modal() : nullptr;
  Widget *top = nullptr;
  if (overlays_) {
    for (auto *entry : std::views::reverse(overlays_->ordered())) {
      if (entry->accepts_hit(x, y)) {
        top = entry;
        break;
      }
      if (entry == modal) {
        break;
      }
    }
  }
  // 入口使用自身局部坐标，accepts_hit 则接受父坐标。
  if (!top && (modal || !widget->accepts_hit(x + widget->x_, y + widget->y_))) {
    changed = !hover_.empty();
    return 0;
  }

  float local_x = x;
  float local_y = y;
  if (modal) {
    widget = top;
    local_x -= widget->x_;
    local_y -= widget->y_;
  }
  std::size_t depth = 0;
  std::size_t common = 0;
  bool same = true;
  for (;;) {
    if (same) {
      if (depth < hover_.size() && hover_[depth].widget == widget) {
        // 与上一次路径一致：只更新坐标，之后分发移动时直接使用
        hover_[depth].x = local_x;
        hover_[depth].y = local_y;
      } else {
        same = false;
        common = depth;
      }
    }
    if (!same) {
      next_.push_back(
        Hit {
          widget,
          widget->mouse_handler_ ? static_cast<MouseWidget *>(widget) : nullptr,
          local_x,
          local_y,
        }
      );
    }
    ++depth;

    // 覆盖层绘制在最上面，优先于入口控件的子控件命中；其余子控件按绘制顺序从上到下
    Widget *child = widget == root_ ? top : nullptr;
    Point position { local_x, local_y };
    if (!child && !widget->children_.empty() && widget->hit_mode_ != HitTestMode::SelfOnly) {
      child = widget->hit_child(position);
    }
    if (child == nullptr) {
      break;
    }

    // 可交互容器可以在命中阶段接管，指针不再下发给子控件
    if (
      child != top && widget->mouse_handler_
      && static_cast<MouseWidget *>(widget)->intercept_children(local_x, local_y)
    ) {
      break;
    }
    // 进入子控件后，坐标换算到子控件的坐标系
    local_x = position.x - child->x_;
    local_y = position.y - child->y_;
    widget = child;
  }

  if (same && depth != hover_.size()) {
    // 前缀一致但新的路径更短
    same = false;
    common = depth;
  }
  changed = !same;
  return common;
}

void MouseRouter::update_hover(const float x, const float y) {
  bool changed = false;
  const std::size_t common = trace(x, y, changed);
  if (!changed) {
    return;
  }
  state_changed_ = true;

  // 摘除旧路径再回调。回调可主动捕获或重置，此时 clear_hover 会接管剩余离开项。
  leaving_.assign(hover_.begin() + common, hover_.end());
  hover_.resize(common);
  send_leave();
  // 新路径项的坐标来自刚才的命中
  for (const auto &hit : next_) {
    hover_.push_back(hit);
  }
  next_.clear();
  for (std::size_t index = std::min(common, hover_.size()); index < hover_.size(); ++index) {
    auto *widget = hover_[index].widget;
    if (widget->triggers_ && widget->triggers_->hover) {
      widget->triggers_->hover(true);
    }
    if (index >= hover_.size()) {
      break;
    }
    auto *const handler = hover_[index].handler;
    if (handler == nullptr) {
      continue;
    }
    // 回调可能销毁内层控件而截短路径，循环条件保证不再访问它们
    handler->hovered_ = true;
    handler->on_mouse_enter(hover_[index].x, hover_[index].y);
  }
}

void MouseRouter::clear_hover() noexcept {
  state_changed_ = state_changed_ || !hover_.empty();
  next_.clear();
  leaving_.insert(leaving_.begin(), hover_.begin(), hover_.end());
  hover_.clear();
  send_leave();
}

void MouseRouter::send_leave() noexcept {
  while (!leaving_.empty()) {
    auto *widget = leaving_.back().widget;
    if (widget && widget->triggers_ && widget->triggers_->hover) {
      widget->triggers_->hover(false);
    }
    auto *const handler = leaving_.back().handler;
    leaving_.pop_back();
    if (!handler) {
      continue;
    }
    handler->hovered_ = false;
    const auto local = local_position(*handler, last_x_, last_y_);
    handler->on_mouse_leave(local.x, local.y);
  }
}

inline void MouseRouter::hover(const float x, const float y) {
  last_x_ = x;
  last_y_ = y;
  if (grab_.empty()) {
    update_hover(x, y);
  }
}

void MouseRouter::send_move(
  const Path &path,
  const float x,
  const float y,
  const bool relocate,
  const bool dedupe
) const {
  for (std::size_t index = path.size(); index-- > 0;) {
    if (index >= path.size()) {
      continue; // 回调可能移除祖先或主动解除捕获
    }
    auto *const handler = path[index].handler;
    if (handler == nullptr) {
      continue;
    }
    if (dedupe) {
      if (handler->dispatch_stamp_ == stamp_) {
        continue;
      }
      handler->dispatch_stamp_ = stamp_;
    }
    float local_x = path[index].x;
    float local_y = path[index].y;
    if (relocate) {
      // 捕获路径上的控件或其祖先可能已经隐藏，隐藏的分支不再接收移动
      if (!effectively_visible(*path[index].widget)) {
        continue;
      }
      const Point local = local_position(*handler, x, y);
      local_x = local.x;
      local_y = local.y;
    }
    handler->on_mouse_move(local_x, local_y);
  }
}

void MouseRouter::motion(const float x, const float y) {
  last_x_ = x;
  last_y_ = y;
  if (!grab_.empty()) {
    send_move(grab_, x, y, true, false);
    return;
  }
  update_hover(x, y);
  // 没有按键按下时只有悬停路径一条，不需要去重
  const bool dedupe = pressed_count_ != 0;
  if (dedupe) {
    ++stamp_;
  }
  send_move(hover_, x, y, false, dedupe);
  if (dedupe) {
    for (auto &path : pressed_) {
      if (!path.empty()) {
        send_move(path, x, y, true, true);
      }
    }
  }
}

void MouseRouter::press(const float x, const float y, const MouseButton button) {
  last_x_ = x;
  last_y_ = y;
  Path &recorded = pressed_[static_cast<std::size_t>(button)];
  // 按键已经按下时忽略重复的按下
  if (!recorded.empty()) {
    return;
  }
  if (grab_.empty()) {
    update_hover(x, y);
  }
  const Path &source = grab_.empty() ? hover_ : grab_;
  if (source.empty()) {
    return;
  }

  // 从命中目标向外寻找最近的菜单，避免同时触发控件原有的右键操作。
  if (button == MouseButton::Right && grab_.empty()) {
    for (const auto &hit : std::views::reverse(source)) {
      auto &triggers = hit.widget->triggers_;
      if (triggers && triggers->context_menu) {
        auto show = triggers->context_menu;
        show();
        return;
      }
    }
  }

  // 处理器可能改动悬停路径，先拷贝再分发
  dispatch_ = source;
  state_changed_ = true;
  const bool fresh = grab_.empty();
  const auto mask = button_mask(button);
  for (std::size_t index = dispatch_.size(); index-- > 0;) {
    auto *const handler = dispatch_[index].handler;
    if (handler == nullptr) {
      continue;
    }
    handler->pressed_ |= mask;
    recorded.insert(recorded.begin(), dispatch_[index]);
    // 指针捕获路径项的坐标属于捕获时，按当前位置换算
    const Point local =
      fresh ? Point::make(dispatch_[index].x, dispatch_[index].y) : local_position(*handler, x, y);
    if (handler->on_mouse_press(button, local.x, local.y)) {
      break;
    }
    if (recorded.empty() && dispatch_[index].handler) {
      break; // 按下回调中取消了捕获
    }
  }
  dispatch_.clear();
  recount_pressed();
}

void MouseRouter::release(const float x, const float y, const MouseButton button) {
  last_x_ = x;
  last_y_ = y;
  Path &recorded = pressed_[static_cast<std::size_t>(button)];
  if (recorded.empty()) {
    return;
  }
  if (grab_.empty()) {
    update_hover(x, y);
  }

  if (recorded.empty()) {
    return; // 同步悬停的回调可能删除捕获目标
  }
  // 取走按下路径，重复松开不会再分发
  dispatch_.swap(recorded);
  recorded.clear();
  --pressed_count_;
  state_changed_ = true;
  const auto mask = static_cast<std::uint8_t>(~button_mask(button));
  for (std::size_t index = dispatch_.size(); index-- > 0;) {
    auto *const handler = dispatch_[index].handler;
    if (handler == nullptr) {
      continue;
    }
    handler->pressed_ &= mask;
    // 按下之后控件可能移动、内容可能滚动，按当前几何换算松开的位置
    const Point local = local_position(*handler, x, y);
    handler->on_mouse_release(button, local.x, local.y);
  }
  dispatch_.clear();
}

void MouseRouter::wheel(const float x, const float y, const float delta_x, const float delta_y) {
  last_x_ = x;
  last_y_ = y;
  if (grab_.empty()) {
    update_hover(x, y);
  }
  // 处理器可能改动悬停路径，先拷贝再分发；滚轮不带坐标，路径项的坐标不被使用
  dispatch_ = grab_.empty() ? hover_ : grab_;
  for (std::size_t index = dispatch_.size(); index-- > 0;) {
    auto *const handler = dispatch_[index].handler;
    if (handler != nullptr && handler->on_mouse_wheel(delta_x, delta_y)) {
      break;
    }
  }
  dispatch_.clear();
}

inline void MouseRouter::leave() noexcept {
  clear_hover();
  inside_ = false;
}

void MouseRouter::leave(const float x, const float y) noexcept {
  last_x_ = x;
  last_y_ = y;
  clear_hover();
  inside_ = false;
}

void MouseRouter::reset() noexcept {
  clear_hover();
  inside_ = false;
  cancel_capture();
}

void MouseRouter::cancel_capture() noexcept {
  if (cancelling_capture_) {
    return;
  }
  cancelling_capture_ = true;
  ungrab();
  for (std::size_t index = 0; index < pressed_.size(); ++index) {
    auto &path = pressed_[index];
    if (path.empty()) {
      continue;
    }
    state_changed_ = true;
    cancelling_.swap(path);
    const auto button = static_cast<MouseButton>(index);
    for (const auto &hit : std::views::reverse(cancelling_)) {
      if (auto *handler = hit.handler) {
        handler->pressed_ &= static_cast<std::uint8_t>(~button_mask(button));
        handler->on_mouse_cancel(button);
      }
    }
    cancelling_.clear();
  }
  pressed_count_ = 0;
  cancelling_capture_ = false;
}

void MouseRouter::drop_subtree(Path &path, const Widget &subtree) noexcept {
  for (std::size_t index = 0; index < path.size(); ++index) {
    if (!in_subtree(*path[index].widget, subtree)) {
      continue;
    }
    // 路径由外向内，命中之处直到末尾都在这棵子树里
    for (std::size_t victim = index; victim < path.size(); ++victim) {
      if (auto *const handler = path[victim].handler; handler != nullptr) {
        handler->hovered_ = false;
        handler->pressed_ = 0;
        handler->grabbed_ = false;
      }
    }
    path.resize(index);
    state_changed_ = true;
    break;
  }
}

void MouseRouter::recount_pressed() noexcept {
  pressed_count_ = 0;
  for (const auto &path : pressed_) {
    if (!path.empty()) {
      ++pressed_count_;
    }
  }
}

void MouseRouter::forget(const Widget &subtree) noexcept {
  drop_subtree(hover_, subtree);
  drop_subtree(next_, subtree);
  // 分发快照可能正在反向遍历，只置空失效项，避免迭代器失效和访问已析构控件。
  for (auto *path : { &leaving_, &dispatch_, &cancelling_ }) {
    for (auto &hit : *path) {
      if (hit.widget && in_subtree(*hit.widget, subtree)) {
        if (hit.handler) {
          hit.handler->hovered_ = false;
          hit.handler->pressed_ = 0;
        }
        hit = {};
      }
    }
  }
  // 显式捕获只有路径末端一个拥有者，失去它时不能把捕获转给祖先。
  if (!grab_.empty() && in_subtree(*grab_.back().widget, subtree)) {
    ungrab();
  }
  if (root_ == &subtree) {
    root_ = nullptr;
  }
  for (auto &path : pressed_) {
    drop_subtree(path, subtree);
  }
  recount_pressed();
}

void MouseRouter::grab(MouseWidget &widget) {
  ungrab();

  // 由内向外收集入口到该控件之间的全部控件，再反转为由外向内
  for (auto *node = static_cast<Widget *>(&widget);; node = node->parent_) {
    const auto [x, y] = local_position(*node, last_x_, last_y_);
    grab_.push_back(
      Hit {
        node,
        node->mouse_handler_ ? static_cast<MouseWidget *>(node) : nullptr,
        x,
        y,
      }
    );
    if (node == root_ || node->parent_ == nullptr) {
      break;
    }
  }
  std::ranges::reverse(grab_);
  widget.grabbed_ = true;
  clear_hover();
  state_changed_ = true;
}

void MouseRouter::ungrab() noexcept {
  state_changed_ = state_changed_ || !grab_.empty();
  for (const auto &hit : grab_) {
    if (hit.handler != nullptr) {
      hit.handler->grabbed_ = false;
    }
  }
  grab_.clear();
}

bool MouseRouter::is_mouse_target(const MouseWidget &widget) const noexcept {
  const Path &path = grab_.empty() ? hover_ : grab_;
  for (std::size_t index = path.size(); index-- > 0;) {
    if (path[index].handler != nullptr) {
      return path[index].handler == &widget;
    }
  }
  return false;
}

Point MouseRouter::local_position(
  const Widget &widget,
  const float x,
  const float y
) const noexcept {
  return widget.map_from_ancestor(root_, { x, y });
}

bool MouseRouter::effectively_visible(const Widget &widget) const noexcept {
  for (const auto *node = &widget; node != nullptr && node != root_; node = node->parent_) {
    if (!node->visible()) {
      return false;
    }
  }
  return root_ != nullptr && root_->visible();
}

bool MouseRouter::in_subtree(const Widget &widget, const Widget &subtree) noexcept {
  for (const auto *node = &widget; node != nullptr; node = node->parent_) {
    if (node == &subtree) {
      return true;
    }
  }
  return false;
}

} // namespace yuri::ui
