//
// Created by love-yuri on 2026/1/16.
//
export module yuri.ui.core:widget_base;

import yuri.graphics;
import yuri.ui.layout.core;
import yuri.ui.animation;
import yuri.ui.runtime;
import yuri.core;
import std;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::animation;

namespace yuri::ui {

export enum class HitTestMode : std::uint8_t {
  Normal,       // 正常命中控件及其子树
  Ignore,       // 整棵子树穿透
  ChildrenOnly, // 仅子控件命中，空白处穿透
  SelfOnly,     // 仅命中自身
};

export class Widget;     // 控件基类，定义见下
export class WindowBase; // 控件树宿主，定义在 :window_base

/** 几何变化后通知宿主重新命中静止指针。 */
export void invalidate_hit_test(WindowBase *host) noexcept;

/**
 * 把控件树挂到宿主上，宿主为空指针时摘除。
 * 摘除时原宿主丢弃这棵树里全部控件的鼠标状态，之后不再向它们分发事件。
 * @param root 子树的根控件
 * @param host 目标宿主，空指针表示脱离宿主
 */
void attach_tree(Widget &root, WindowBase *host) noexcept;

/**
 * 控件即将销毁：让所属宿主丢弃它的悬停和按键捕获状态，不产生回调。
 * @param widget 即将销毁的控件
 */
void forget_widget(const Widget &widget) noexcept;

/**
 * 取得控件所属宿主的帧请求入口，未挂载时返回空指针。
 * 内容变化和动画推进都通过它请求宿主重绘。
 * @param widget 需要重绘的控件
 * @return 宿主的帧请求入口
 */
export AnimationSink *frame_sink(const Widget &widget) noexcept;

/**
 * 使覆盖层在下一次排列时重新定位。覆盖层由宿主持有、不属于控件树，控件树的布局变化
 * 不会自动使它失效，宿主在内容区每次排列后调用。
 * @param overlay 窗口的覆盖层
 */
void invalidate_overlay(Widget &overlay) noexcept;

} // namespace yuri::ui

export namespace yuri::ui {

/**
 * 控件基类：只负责几何、布局、绘制和父子关系。
 * 控件本身不参与鼠标分发；需要鼠标的控件继承 MouseWidget。
 */
class Widget {
public:
  /** 销毁控件及其子控件，并让所属宿主丢弃它们的鼠标状态。 */
  virtual ~Widget();

  /**
   * 不传递任何layout信息
   * 需要子类自行指定
   * @param parent 父控件，可为空
   */
  explicit Widget(Widget *parent = nullptr);

  /** 按需分配，普通控件无需维护鼠标状态。 */
  struct Triggers {
    Signal<> attached;                  // 接入宿主
    std::function<void(bool)> hover;    // 进入或离开
    std::function<void()> context_menu; // 请求上下文菜单
  };

  /** 获取浮层触发入口。 */
  Triggers &triggers() {
    if (!triggers_) {
      triggers_ = std::make_unique<Triggers>();
    }
    return *triggers_;
  }

  /** 设置本控件及其子树的命中策略。 */
  void set_hit_test_mode(HitTestMode mode) noexcept;

  /** 当前鼠标命中策略。 */
  [[nodiscard]] inline HitTestMode hit_test_mode() const noexcept {
    return hit_mode_;
  }

  /** 父坐标中的点是否能命中此分支，穿透分支允许继续查找其下方的兄弟。 */
  [[nodiscard]] inline bool accepts_hit(const float x, const float y) const noexcept {
    if (!visible() || !enabled_ || hit_mode_ == HitTestMode::Ignore || !contains(x, y)) {
      return false;
    }
    Point local { x - x_, y - y_ };
    return hit_mode_ != HitTestMode::ChildrenOnly || hit_child(local) != nullptr;
  }

  /**
   * 按当前布局将祖先坐标换算到本地。捕获期间允许指针移出视口。
   * @param ancestor 事件入口，覆盖层以窗口内容区为参照
   * @param point 入口坐标
   * @return 本地坐标
   */
  [[nodiscard]] Point map_from_ancestor(const Widget *ancestor, Point point) const noexcept;

  /** 获取控件的实际运行时类型。 */
  [[nodiscard]] const std::type_info &dynamic_type() const noexcept;

  /**
   * 获取父控件坐标系中的命中检测边界，不包含外边距。
   */
  [[nodiscard]] inline Rect hit_test_bounds() const noexcept {
    return Rect::make_xywh(x_, y_, width_, height_);
  }

  /**
   * 控件宽度
   */
  [[nodiscard]] inline float width() const noexcept {
    return width_;
  }

  /**
   * 控件x坐标
   */
  [[nodiscard]] inline float x() const noexcept {
    return x_;
  }

  /**
   * 控件y坐标
   */
  [[nodiscard]] inline float y() const noexcept {
    return y_;
  }

  /**
   * 控件高度
   */
  [[nodiscard]] inline float height() const noexcept {
    return height_;
  }

  /** 获取控件本地边界，以 (0, 0) 为原点，不包含外边距。 */
  [[nodiscard]] inline Rect local_bounds() const noexcept {
    return Rect::make_wh(width_, height_);
  }

  /**
   * 获取该控件所有子控件
   * @return child 合集
   */
  [[nodiscard]] inline std::vector<Widget *> &children() noexcept {
    return children_;
  }

  /** 获取子控件列表的只读视图。 */
  [[nodiscard]] inline const std::vector<Widget *> &children() const noexcept {
    return children_;
  }

  /**
   * 获取控件树的根控件
   * @return 根控件
   */
  [[nodiscard]] Widget *root_widget() noexcept;

  /**
   * 获取外边距，默认四边均为零。
   * @return 父布局在控件周围预留的间距
   */
  [[nodiscard]] inline Insets margin() const noexcept {
    return margin_;
  }

  /**
   * 获取控件尺寸约束
   * @return 约束合集
   */
  [[nodiscard]] inline const SizeConstraints &size_constraints() const noexcept {
    return size_constraints_;
  }

  /** 获取经过尺寸约束的期望尺寸，不包含外边距，不依赖上一次排列结果。 */
  [[nodiscard]] Size desired_size() const;

  /** 获取显式期望宽度，空值表示根据内容自动测量。 */
  [[nodiscard]] inline std::optional<float> preferred_width() const noexcept {
    return preferred_width_;
  }

  /** 获取显式期望高度，空值表示根据内容自动测量。 */
  [[nodiscard]] inline std::optional<float> preferred_height() const noexcept {
    return preferred_height_;
  }

  /** 清空预期尺寸并触发重新绘制 */
  void clear_preferred_size();

  /**
   * 设置显式期望尺寸，并触发自身及祖先重新测量和布局；实际尺寸由父布局分配。
   * @param width 非负且有限的期望宽度
   * @param height 非负且有限的期望高度
   */
  void set_preferred_size(float width, float height) noexcept;

  /**
   * 设置显式期望宽度，并触发重新布局。
   * @param width 非负且有限的期望宽度，空值恢复自动测量
   */
  void set_preferred_width(std::optional<float> width) noexcept;

  /**
   * 设置显式期望高度，并触发重新布局。
   * @param height 非负且有限的期望高度，空值恢复自动测量
   */
  void set_preferred_height(std::optional<float> height) noexcept;

  /**
   * 控件的水平对齐方式，默认 Stretch。
   * 在交叉轴为水平的布局（如 VBox）中决定控件在槽位内的水平摆放；
   * 主轴为水平的布局（如 HBox）中该属性通常不起作用。
   */
  [[nodiscard]] inline HorizontalAlignment horizontal_alignment() const noexcept {
    return horizontal_;
  }

  /**
   * 控件的垂直对齐方式，默认 Stretch。
   * 在交叉轴为垂直的布局（如 HBox）中决定控件在槽位内的垂直摆放；
   * 主轴为垂直的布局（如 VBox）中该属性通常不起作用。
   */
  [[nodiscard]] inline VerticalAlignment vertical_alignment() const noexcept {
    return vertical_;
  }

  /**
   * 设置控件在 VBox 布局中的水平对齐方式，并触发重新布局。
   * Stretch 填满可用宽度，其他对齐使用期望宽度；均遵守尺寸约束。
   * @param alignment 水平对齐方式
   */
  void set_horizontal_alignment(HorizontalAlignment alignment) noexcept;

  /**
   * 设置控件在 HBox 布局中的垂直对齐方式，并触发重新布局。
   * Stretch 填满可用高度，其他对齐使用期望高度；均遵守尺寸约束。
   * @param alignment 垂直对齐方式
   */
  void set_vertical_alignment(VerticalAlignment alignment) noexcept;

  /** 获取控件在弹性布局中的伸缩权重，默认 1。 */
  [[nodiscard]] inline float flex() const noexcept {
    return flex_;
  }

  /**
   * 设置控件在弹性布局中的伸缩权重，并触发重新布局。
   * @param value 非负权重，0 表示不参与伸缩
   */
  void set_flex(float value) noexcept;

  /** 是否启用交互。 */
  [[nodiscard]] bool enabled() const noexcept {
    return enabled_;
  }

  /**
   * 禁用时整棵子树跳过命中测试。
   * @param value 是否启用
   */
  virtual void set_enabled(const bool value) {
    if (enabled_ == value) {
      return;
    }
    enabled_ = value;
    invalidate_hit_test(host_);
    request_repaint();
  }

  /**
   * 是否显示控件
   */
  [[nodiscard]] inline bool visible() const noexcept {
    return visible_ && !collapsed_;
  }

  /**
   * 检查当前控件及祖先是否都可见，用于停止隐藏分支的刷新订阅。
   * @return 整条父链是否可见
   */
  [[nodiscard]] bool visible_in_tree() const noexcept {
    for (auto *node = this; node; node = node->parent_) {
      if (!node->visible()) {
        return false;
      }
    }
    return true;
  }

  /**
   * 条件容器隐藏分支，保留控件自身的可见性绑定。
   * @param value 是否从布局和命中测试中排除
   */
  void set_collapsed(const bool value) {
    if (collapsed_ == value) {
      return;
    }
    collapsed_ = value;
    mark_layout_dirty();
  }

  /**
   * 设置控件可见性
   */
  void set_visible(const bool v) noexcept {
    if (visible_ == v) {
      return;
    }
    visible_ = v;
    mark_layout_dirty();
  }

  /**
   * 获取布局指针-不拥有所有权
   * @return 布局指针
   */
  template <typename LayoutType>
    requires std::derived_from<LayoutType, Layout<Widget>>
  [[nodiscard]] LayoutType *layout() const {
    if (layout_ == nullptr) {
      return nullptr;
    }
    return static_cast<LayoutType *>(layout_);
  }

  /**
   * 获取当前控件所属的窗口，未挂载到窗口时抛出异常。
   * @return 窗口
   * @throws std::runtime_error 控件没有挂载到任何窗口
   */
  [[nodiscard]] WindowBase &window() const;

  /**
   * 获取当前控件所属的窗口，未挂载到窗口时返回空指针。
   * @return 窗口指针，未挂载时为空
   */
  [[nodiscard]] inline WindowBase *attached_window() const noexcept {
    return host_;
  }

  /**
   * 获取控件的事件连接作用域，控件销毁时断开其中全部连接。
   * @return 连接作用域
   */
  [[nodiscard]] inline Scope &events() noexcept {
    return scope_;
  }

  /**
   * 控件是否包含父控件坐标系中的点。
   * 鼠标命中检测对每个候选控件调用它，inline 不能省：命名模块里类内定义的成员函数不再隐式 inline，
   * 别的模块单元（包括同模块的 mouse_router 分区）只拿到声明，每扫描一个兄弟控件就多一次函数调用。
   */
  [[nodiscard]] inline bool contains(const float x, const float y) const noexcept {
    return x >= x_ && x < x_ + width_ && y >= y_ && y < y_ + height_;
  }

  /**
   * 移除布局
   */
  void remove_layout();

  /**
   * 设置手动几何状态，不改变期望尺寸；父控件有布局时由布局管理几何状态。
   * @param rect 控件所占rect，基于父控件
   */
  void set_geometry(const Rect &rect) noexcept;

  /**
   * 设置控件几何状态
   * @param x 相对于父控件：x
   * @param y 相对于父控件: y
   * @param width 控件宽度
   * @param height 控件高度
   */
  void set_geometry(float x, float y, float width, float height) noexcept;

  /**
   * 提交布局策略已计算完成的几何，并在几何变化时标记布局失效。
   * @param rect 相对于父控件内容区域的几何信息
   */
  void apply_layout_geometry(const Rect &rect) noexcept;

  /**
   * 设置四边相同的外边距，并触发父控件重新布局；手动几何不应用外边距。
   * @param margin 四边外边距，可为负值
   */
  void set_margin(float margin) noexcept;

  /**
   * 设置各边外边距，并触发父控件重新布局；外边距不参与绘制和命中检测。
   * @param insets 各边外边距，可为负值
   */
  void set_margin(const Insets &insets) noexcept;

  /**
   * 接管布局所有权，替换时销毁旧布局并使期望尺寸失效。
   * @param layout 非空的新布局，布局不可在多个控件间共享
   */
  void set_layout(Layout<Widget> *layout) noexcept;

  /**
   * 设置最大尺寸
   * @param w 不小于最小宽度的上限，可为正无穷
   * @param h 不小于最小高度的上限，可为正无穷
   */
  void set_max_size(float w, float h) noexcept;

  /**
   * 设置最小尺寸
   * @param w 非负且有限的最小宽度，不大于最大宽度
   * @param h 非负且有限的最小高度，不大于最大高度
   */
  void set_min_size(float w, float h) noexcept;

  /**
   * 设置最大宽度
   * @param w 不小于最小宽度的上限，可为正无穷
   */
  void set_max_width(float w) noexcept;

  /**
   * 设置最小宽度
   * @param w 非负且有限的最小宽度，不大于最大宽度
   */
  void set_min_width(float w) noexcept;

  /**
   * 设置最大高度
   * @param h 不小于最小高度的上限，可为正无穷
   */
  void set_max_height(float h) noexcept;

  /**
   * 设置最小高度
   * @param h 非负且有限的最小高度，不大于最大高度
   */
  void set_min_height(float h) noexcept;

  /**
   * 固定布局宽度，同时覆盖最小和最大宽度并触发重新布局。
   * @param width 非负且有限的固定宽度
   */
  void set_fixed_width(float width) noexcept;

  /**
   * 固定布局高度，同时覆盖最小和最大高度并触发重新布局。
   * @param height 非负且有限的固定高度
   */
  void set_fixed_height(float height) noexcept;

  /**
   * 固定布局尺寸，同时覆盖最小和最大宽高并触发重新布局。
   * @param width 非负且有限的固定宽度
   * @param height 非负且有限的固定高度
   */
  void set_fixed_size(float width, float height) noexcept;

  /**
   * 修改手动几何宽高，不改变期望尺寸；布局内请使用 set_preferred_size。
   * @param width 控件宽度
   * @param height 控件高度
   */
  void resize(float width, float height) noexcept;

  /**
   * 移动控件位置
   * @param x 新的坐标
   * @param y 新的坐标
   */
  void move(float x, float y) noexcept;

  /**
   * 移动控件位置
   * @param point 目标点
   */
  void move(const Point &point) noexcept;

  /**
   * 设置控件x坐标
   */
  void set_x(float x) noexcept;

  /**
   * 设置控件y坐标
   */
  void set_y(float y) noexcept;

  /**
   * 控件长什么样？
   */
  virtual void paint(Canvas *canvas) {
  }

  /**
   * 绘制所有控件
   */
  virtual void render(Canvas *canvas);

  /**
   * 添加控件
   * @param widget 非空的子控件指针
   */
  virtual void add_widget(Widget *widget);

  /**
   * 从父控件中移除控件 并delete
   * @param widget 控件指针
   */
  void remove_widget(Widget *widget);

  /**
   * 从父控件中移除自身并delete
   */
  void remove_this();

  /**
   * 更新布局
   */
  void update_layout();

  /** 控件或其子控件是否需要重新布局。 */
  [[nodiscard]] inline bool is_layout_dirty() const noexcept {
    return layout_dirty_ != LayoutDirty::None;
  }

  /**
   * 更新孩子布局
   */
  virtual void layout_children();

  /**
   * 开启一段动画。动画每推进一帧都会请求所属窗口重绘，动画结束时请求最后一帧。
   * @tparam ptr 成员函数指针
   * @tparam T 参数类型
   * @param from 起始值
   * @param to 目标值
   * @param duration 持续时间
   * @param bezier 可选贝塞尔曲线
   */
  template <auto ptr, typename T, typename... Bezier>
  void start_animation(const T &from, const T &to, float duration, Bezier &&...bezier) noexcept {
    using ClassType = meta::member_class_t<decltype(ptr)>;
    animation_manager->start<ptr>(
      from,
      to,
      duration,
      std::forward<Bezier>(bezier)...,
      static_cast<ClassType *>(this),
      frame_sink(*this),
      this
    );
  }

  /**
   * 开启一段动画。动画每推进一帧都会请求所属窗口重绘，动画结束时请求最后一帧。
   * @tparam T 参数类型
   * @param from 起始值
   * @param to 目标值
   * @param duration 持续时间
   * @param value 待更新的值
   * @param bezier 可选贝塞尔曲线
   */
  template <typename T, typename... Bezier>
  void start_animation(
    const T &from,
    const T &to,
    float duration,
    T *value,
    Bezier &&...bezier
  ) noexcept {
    animation_manager->start(
      from, to, duration, value, std::forward<Bezier>(bezier)..., frame_sink(*this), this
    );
  }

  /**
   * 连接信号，连接归控件所有，控件销毁时自动断开。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   * @param slot 槽函数
   */
  template <typename... Args>
  void connect(Signal<Args...> &signal, Signal<Args...>::SlotType slot) {
    scope_.store(signal.connect(std::move(slot)));
  }

  /**
   * 连接信号，连接归控件所有，控件销毁时自动断开。成员函数版，槽为本控件的成员函数。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam ptr 本控件的成员函数
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   */
  template <auto ptr, typename... Args>
  void connect(Signal<Args...> &signal) {
    using ClassType = meta::member_class_t<decltype(ptr)>;
    scope_.store(signal.connect(
      function_ref<void(Args...)>::template from<ptr>(static_cast<ClassType *>(this))
    ));
  }

  /**
   * 连接信号，连接归控件所有，控件销毁时自动断开。成员函数版，槽为指定对象的成员函数。
   * 等价于 events().store(signal.connect(slot))；槽在发射线程同步执行，
   * 后台线程发射的信号需自行切换到 UI 线程。
   * @tparam ptr 目标对象的成员函数
   * @tparam T 目标对象类型
   * @tparam Args 信号参数类型列表
   * @param signal 待连接的信号
   * @param object 目标对象
   */
  template <auto ptr, typename T, typename... Args>
  void connect(Signal<Args...> &signal, T *object) {
    scope_.store(signal.connect(function_ref<void(Args...)>::template from<ptr>(object)));
  }

  /**
   * 转发信号，连接归控件所有，控件销毁时自动断开。
   * 原信号发射时把参数原样传给目标信号，用于把子控件的信号汇总到本控件。
   * @tparam Args 信号参数类型列表
   * @param origin 原信号
   * @param target 待转发的信号
   */
  template <typename... Args>
  void forwarded_signal(Signal<Args...> &origin, Signal<Args...> &target) {
    connect<&Signal<Args...>::emit>(origin, &target);
  }

  /**
   * 订阅属性变化，连接归控件所有，控件销毁时自动断开。
   * 订阅时立即以当前值回调一次；Property 的后台写入由调度器转到 UI 线程。
   * @tparam Source 提供 bind(slot) 的订阅源，例如 Property<T>
   * @tparam Slot 槽函数类型
   * @param source 订阅源
   * @param slot 槽函数
   */
  template <typename Source, typename Slot>
    requires requires(Source &source, Slot &slot) { source.bind(std::move(slot)); }
  void bind(Source &source, Slot &&slot) {
    scope_.append(source.bind(std::forward<Slot>(slot)));
  }

protected:
  /** 子控件的布局坐标系，仅允许正向缩放与平移。 */
  struct ChildViewport {
    Matrix transform; // 子布局坐标到容器本地坐标
    Rect bounds;      // 子布局坐标中的裁剪范围

    /**
     * 把容器本地坐标换算到子布局坐标系。
     * @param point 容器本地坐标
     * @return 子布局坐标
     */
    [[nodiscard]] Point unmap(const Point point) const noexcept {
      return { (point.x - transform.trans_x) / transform.scale_x,
               (point.y - transform.trans_y) / transform.scale_y };
    }
  };

  /** 普通容器的子布局直接使用本地坐标。 */
  [[nodiscard]] virtual const ChildViewport *child_viewport() const noexcept {
    return nullptr;
  }

  /**
   * 在已建立的本地坐标系中绘制自身和可见子控件。
   * @param canvas 当前画布
   */
  void paint_subtree(Canvas *canvas);

  /**
   * 批量摘除并销毁子控件，避免每次析构都在父列表中查找和移动元素。
   * @param removed 待删除的直接子控件
   */
  void destroy_children(const std::unordered_set<Widget *> &removed) {
    if (removed.empty()) {
      return;
    }
    std::erase_if(children_, [&](Widget *child) {
      return removed.contains(child);
    });
    for (auto *child : removed) {
      child->parent_ = nullptr;
      delete child;
    }
    mark_layout_dirty(LayoutDirty::Children);
  }

  Widget *parent_ = nullptr;                                      // 父控件
  std::vector<Widget *> children_;                                // 子控件列表
  LayoutDirty layout_dirty_ {};                                   // 脏布局类型
  Layout<Widget> *layout_ = nullptr;                              // 布局
  float x_ = 0.f;                                                 // 控件x 坐标
  float y_ = 0.f;                                                 // 控件y 坐标
  float width_ = 0.f;                                             // 控件宽度
  float height_ = 0.f;                                            // 控件高度
  Insets margin_;                                                 // 外边距，由父布局预留
  SizeConstraints size_constraints_;                              // 布局约束信息
  HorizontalAlignment horizontal_ = HorizontalAlignment::Stretch; // 水平对齐
  VerticalAlignment vertical_ = VerticalAlignment::Stretch;       // 垂直对齐
  float flex_ = 1.0f;                                             // 弹性伸缩权重

  HitTestMode hit_mode_ = HitTestMode::Normal; // 鼠标命中策略
  bool enabled_ = true;                        // 是否接受交互
  bool collapsed_ = false;                     // 条件容器暂时排除此分支
  bool visible_ = true;                        // 是否显示控件
  bool mouse_handler_ = false;                 // 是否参与鼠标分发，由 MouseWidget 的构造函数设置

  /**
   * 测量内容的自然尺寸；默认委托布局测量，没有布局时取可见子控件占用尺寸的最大值。
   * 自定义控件可重写此函数，内容变化后应调用 mark_layout_dirty 使测量缓存失效。
   * @return 不包含自身外边距、未应用自身尺寸约束的内容尺寸
   */
  [[nodiscard]] virtual Size measure_content() const;

  /**
   * 标记脏区域
   * @param reason 模式
   */
  void mark_layout_dirty(LayoutDirty reason = LayoutDirty::Self);

  /**
   * 仅请求所属窗口重绘，不触发布局失效；适用于随时间变化的纯绘制内容。
   */
  void request_repaint() const;

  /** 控件是否参与鼠标分发，只有 MouseWidget 及其派生类为真。 */
  [[nodiscard]] inline bool has_mouse_handler() const noexcept {
    return mouse_handler_;
  }

private:
  friend class Layout<Widget>; // 允许布局基类访问控件内部状态
  friend class OverlayManager; // 根据锚点的父链定位覆盖层
  friend class MouseRouter;    // 路由器沿控件树做命中检测
  friend void attach_tree(Widget &root, WindowBase *host) noexcept;
  friend void forget_widget(const Widget &widget) noexcept;
  friend AnimationSink *frame_sink(const Widget &widget) noexcept;
  friend void invalidate_overlay(Widget &overlay) noexcept;

  WindowBase *host_ = nullptr;               // 所属宿主，未挂载时为空
  std::optional<float> preferred_width_;     // 显式期望宽度，空值时自动测量
  std::optional<float> preferred_height_;    // 显式期望高度，空值时自动测量
  mutable std::optional<Size> desired_size_; // 经约束的测量缓存，几何变化不影响此值
  std::unique_ptr<Triggers> triggers_;       // 可选浮层触发入口
  Scope scope_;                              // 事件连接作用域，最后析构

  /**
   * 递归设置子树里全部控件的宿主，不通知原宿主。
   * @param host 新的宿主
   */
  void set_host(WindowBase *host) noexcept;

  /**
   * 在子布局坐标系中从上到下查找命中项。
   * @param point 输入本地坐标，输出子布局坐标
   * @return 命中的直接子控件，未命中时为空
   */
  [[nodiscard]] Widget *hit_child(Point &point) const noexcept;
};

Widget *Widget::hit_child(Point &point) const noexcept {
  if (const auto *viewport = child_viewport()) {
    point = viewport->unmap(point);
    if (!viewport->bounds.contains(point.x, point.y)) {
      return nullptr;
    }
  }
  for (auto *child : std::views::reverse(children_)) {
    if (child->accepts_hit(point.x, point.y)) {
      return child;
    }
  }
  return nullptr;
}

Point Widget::map_from_ancestor(const Widget *ancestor, Point point) const noexcept {
  if (this == ancestor) {
    return point;
  }
  // 覆盖层没有父控件，直接使用窗口坐标，跳过内容树中的变换。
  if (parent_) {
    point = parent_->map_from_ancestor(ancestor, point);
    if (const auto *viewport = parent_->child_viewport()) {
      point = viewport->unmap(point);
    }
  }
  return { point.x - x_, point.y - y_ };
}

void Widget::set_hit_test_mode(const HitTestMode mode) noexcept {
  if (hit_mode_ == mode) {
    return;
  }
  hit_mode_ = mode;
  invalidate_hit_test(host_);
}

void Widget::add_widget(Widget *widget) {
  widget->parent_ = this;
  children_.push_back(widget);
  // 新挂上的子树可能已经带着后代，整棵子树都归到本控件的宿主
  attach_tree(*widget, host_);
  mark_layout_dirty(LayoutDirty::Children);
}

void Widget::remove_widget(Widget *widget) {
  if (widget == nullptr) {
    return;
  }

  const auto it = std::ranges::find(children_, widget);
  if (it == children_.end()) {
    return;
  }

  // 立即脱离控件树，本帧后续的布局、绘制、命中检测不再访问它；
  // 对象本身延迟到任务队列销毁，避免在事件/定时器回调里 delete this。
  children_.erase(it);
  // 脱离宿主的同时丢弃鼠标状态，延迟销毁期间不再收到任何事件
  attach_tree(*widget, nullptr);
  widget->parent_ = nullptr;
  mark_layout_dirty(LayoutDirty::Children);
  dispatcher.post([widget] {
    delete widget;
  });
}

void Widget::remove_this() {
  if (parent_ != nullptr) {
    parent_->remove_widget(this);
  }
}

void Widget::render(Canvas *canvas) {
  canvas->save();
  canvas->translate(x_, y_);
  paint_subtree(canvas);
  canvas->restore();
}

void Widget::paint_subtree(Canvas *canvas) {
  paint(canvas);

  // 子控件位置已由父布局扣除其外边距，无需再次平移。
  for (auto *const child : children_) {
    if (child->visible()) {
      child->render(canvas);
    }
  }
}

void Widget::mark_layout_dirty(const LayoutDirty reason) {
  // 内容可能在已标记布局失效后再次被测量，因此每次变化都需要清除整条祖先链的缓存。
  invalidate_hit_test(host_);
  desired_size_.reset();
  layout_dirty_ |= reason;

  // 传播标记：祖先的测量缓存可能在带病状态后被重新计算，所以每次都要清
  for (auto *ancestor = parent_; ancestor != nullptr; ancestor = ancestor->parent_) {
    ancestor->desired_size_.reset();
    ancestor->layout_dirty_ |= LayoutDirty::Children;
  }
}

void Widget::request_repaint() const {
  if (auto *const sink = frame_sink(*this)) {
    sink->request_redraw();
  }
}

void Widget::update_layout() {
  // 无需更新
  if (layout_dirty_ == LayoutDirty::None) {
    return;
  }

  layout_children();

  // 清空 dirty
  layout_dirty_ = LayoutDirty::None;
}

void Widget::layout_children() {
  // 重新布局
  if (layout_) {
    layout_->apply(*this);
  }

  // 更新子控件布局
  for (auto *const child : this->children_) {
    child->update_layout();
  }
}

Widget::~Widget() {
  animation_manager->set_source_sink(this, nullptr);
  // 让宿主丢弃整棵子树的鼠标状态；随后子控件析构时不再逐个通知宿主
  if (host_ != nullptr) {
    forget_widget(*this);
  }
  for (auto *const child : children_) {
    // 本控件析构不需要再次处理自身
    child->parent_ = nullptr;
    child->set_host(nullptr);
    delete child;
  }
  if (parent_) {
    auto &v = parent_->children_;
    if (const auto it = std::ranges::find(v, this); it != v.end()) {
      v.erase(it);
      parent_->mark_layout_dirty(LayoutDirty::Children);
    }
  }
  if (layout_) {
    delete layout_;
    layout_ = nullptr;
  }
}

Widget::Widget(Widget *parent) : parent_(parent) {
  if (parent != nullptr) {
    parent_->add_widget(this);
  }
}

const std::type_info &Widget::dynamic_type() const noexcept {
  // 在定义控件基类的模块单元内查询 RTTI，避免 MSVC 跨模块返回静态类型。
  return typeid(*this);
}

Widget *Widget::root_widget() noexcept {
  auto *root = this;
  while (root->parent_ != nullptr) {
    root = root->parent_;
  }
  return root;
}

WindowBase &Widget::window() const {
  if (auto *const attached = attached_window()) {
    return *attached;
  }

  throw std::runtime_error("控件没有挂载到窗口！");
}

void Widget::set_geometry(const Rect &rect) noexcept {
  if (parent_ && parent_->layout_ != nullptr) {
    return;
  }

  apply_layout_geometry(rect);
}

// clang-format off
void Widget::set_geometry(const float x, const float y, const float width, const float height) noexcept {
  set_geometry(Rect::make_xywh(x, y, width, height));
}

// clang-format on

void Widget::apply_layout_geometry(const Rect &rect) noexcept {
  if (x_ == rect.x() && y_ == rect.y() && width_ == rect.width() && height_ == rect.height()) {
    return;
  }

  x_ = rect.x();
  y_ = rect.y();
  width_ = rect.width();
  height_ = rect.height();

  // 标记self更新
  mark_layout_dirty(LayoutDirty::Self);
}

Size Widget::desired_size() const {
  if (!desired_size_) {
    const auto content =
      preferred_width_ && preferred_height_ ? Size::make_empty() : measure_content();
    desired_size_ = Size::make(
      size_constraints_.clamp_width(preferred_width_.value_or(content.width)),
      size_constraints_.clamp_height(preferred_height_.value_or(content.height))
    );
  }
  return *desired_size_;
}

/**
 * 如果自身存在布局则通过布局计算期望值 比如 vbox等
 * 如果自身不存在则找到所有child里期望最高的
 */
Size Widget::measure_content() const {
  if (layout_) {
    return layout_->measure(*this);
  }

  float width = 0.f, height = 0.f;
  for (const auto *const child : children_) {
    if (!child->visible()) {
      continue;
    }
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    width = std::max(width, desired.width + margin.left + margin.right);
    height = std::max(height, desired.height + margin.top + margin.bottom);
  }
  return Size::make(width, height);
}

void Widget::clear_preferred_size() {
  preferred_width_ = preferred_height_ = std::nullopt;
  mark_layout_dirty();
}

void Widget::set_preferred_size(const float width, const float height) noexcept {
  set_preferred_width(width);
  set_preferred_height(height);
}

void Widget::set_preferred_width(const std::optional<float> width) noexcept {
  if (preferred_width_ == width) {
    return;
  }
  preferred_width_ = width;
  mark_layout_dirty();
}

void Widget::set_preferred_height(const std::optional<float> height) noexcept {
  if (preferred_height_ == height) {
    return;
  }
  preferred_height_ = height;
  mark_layout_dirty();
}

void Widget::set_margin(const float margin) noexcept {
  set_margin(Insets(margin));
}

void Widget::set_margin(const Insets &insets) noexcept {
  if (margin_ == insets) {
    return;
  }

  margin_ = insets;
  mark_layout_dirty(LayoutDirty::Self);
}

void Widget::set_horizontal_alignment(const HorizontalAlignment alignment) noexcept {
  if (horizontal_ == alignment) {
    return;
  }

  horizontal_ = alignment;
  mark_layout_dirty();
}

void Widget::set_vertical_alignment(const VerticalAlignment alignment) noexcept {
  if (vertical_ == alignment) {
    return;
  }

  vertical_ = alignment;
  mark_layout_dirty();
}

void Widget::set_flex(const float value) noexcept {
  const auto next = std::max(0.0f, value);
  if (flex_ == next) {
    return;
  }
  flex_ = next;
  mark_layout_dirty();
}

void Widget::set_layout(Layout<Widget> *layout) noexcept {
  if (layout_ == layout) {
    return;
  }
  delete layout_;
  layout_ = layout;
  layout_->owner_ = this;
  mark_layout_dirty();
}

void Widget::remove_layout() {
  delete layout_;
  layout_ = nullptr;
  mark_layout_dirty();
}

void Widget::set_max_size(const float w, const float h) noexcept {
  size_constraints_.max_w = w;
  size_constraints_.max_h = h;
  mark_layout_dirty();
}

void Widget::set_min_size(const float w, const float h) noexcept {
  size_constraints_.min_w = w;
  size_constraints_.min_h = h;
  mark_layout_dirty();
}

void Widget::set_max_width(const float w) noexcept {
  size_constraints_.max_w = w;
  mark_layout_dirty();
}

void Widget::set_min_width(const float w) noexcept {
  size_constraints_.min_w = w;
  mark_layout_dirty();
}

void Widget::set_max_height(const float h) noexcept {
  size_constraints_.max_h = h;
  mark_layout_dirty();
}

void Widget::set_min_height(const float h) noexcept {
  size_constraints_.min_h = h;
  mark_layout_dirty();
}

void Widget::set_fixed_width(const float width) noexcept {
  size_constraints_.min_w = size_constraints_.max_w = width;
  mark_layout_dirty();
}

void Widget::set_fixed_height(const float height) noexcept {
  size_constraints_.min_h = size_constraints_.max_h = height;
  mark_layout_dirty();
}

void Widget::set_fixed_size(const float width, const float height) noexcept {
  set_fixed_width(width);
  set_fixed_height(height);
}

void Widget::resize(const float width, const float height) noexcept {
  set_geometry(x_, y_, width, height);
}

void Widget::move(const float x, const float y) noexcept {
  if (parent_ && parent_->layout_ || x == x_ && y == y_) {
    return;
  }

  x_ = x;
  y_ = y;
  invalidate_hit_test(host_);
}

void Widget::move(const Point &point) noexcept {
  move(point.x, point.y);
}

void Widget::set_x(const float x) noexcept {
  if (parent_ && parent_->layout_ || x == x_) {
    return;
  }

  x_ = x;
  invalidate_hit_test(host_);
}

void Widget::set_y(const float y) noexcept {
  if (parent_ && parent_->layout_ || y == y_) {
    return;
  }

  y_ = y;
  invalidate_hit_test(host_);
}

void Widget::set_host(WindowBase *host) noexcept {
  host_ = host;
  if (host && triggers_) {
    triggers_->attached.emit();
  }
  animation_manager->set_source_sink(this, frame_sink(*this));
  for (auto *const child : children_) {
    child->set_host(host);
  }
}

} // namespace yuri::ui
