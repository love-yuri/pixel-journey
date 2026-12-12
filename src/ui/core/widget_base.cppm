//
// Created by love-yuri on 2026/1/16.
//
export module yuri.ui.core:widget_base;

import :window_base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.animation;
import yuri.core;
import std;

using namespace skia;
using namespace ui::layout;
using namespace ui::animation;

export namespace ui {

/**
 * 控件基类
 */
class Widget {
public:
  /** 销毁控件及其子控件，并解除父控件持有的事件状态指针。 */
  virtual ~Widget();

  /**
   * 不传递任何layout信息
   * 需要子类自行指定
   * @param parent 父控件，可为空
   */
  explicit Widget(Widget *parent = nullptr);

  /** 获取控件的实际运行时类型。 */
  [[nodiscard]] const std::type_info &dynamic_type() const noexcept;

  /**
   * 获取父控件坐标系中的命中检测边界，不包含外边距。
   */
  [[nodiscard]] SkRect hit_test_bounds() const noexcept {
    return SkRect::MakeXYWH(x_, y_, width_, height_);
  }

  /**
   * 控件宽度
   */
  [[nodiscard]] float width() const noexcept {
    return width_;
  }

  /**
   * 控件x坐标
   */
  [[nodiscard]] float x() const noexcept {
    return x_;
  }

  /**
   * 控件y坐标
   */
  [[nodiscard]] float y() const noexcept {
    return y_;
  }

  /**
   * 控件高度
   */
  [[nodiscard]] float height() const noexcept {
    return height_;
  }

  /** 获取控件本地边界，以 (0, 0) 为原点，不包含外边距。 */
  [[nodiscard]] SkRect local_bounds() const noexcept {
    return SkRect::MakeWH(width_, height_);
  }

  /**
   * 获取该控件所有子控件
   * @return child 合集
   */
  [[nodiscard]] std::vector<Widget *> &children() noexcept {
    return children_;
  }

  /** 获取子控件列表的只读视图。 */
  [[nodiscard]] const std::vector<Widget *> &children() const noexcept {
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
  [[nodiscard]] Insets margin() const noexcept {
    return margin_;
  }

  /**
   * 获取控件尺寸约束
   * @return 约束合集
   */
  [[nodiscard]] const SizeConstraints &size_constraints() const noexcept {
    return size_constraints_;
  }

  /** 获取经过尺寸约束的期望尺寸，不包含外边距，不依赖上一次排列结果。 */
  [[nodiscard]] SkSize desired_size() const;

  /** 获取显式期望宽度，空值表示根据内容自动测量。 */
  [[nodiscard]] std::optional<float> preferred_width() const noexcept {
    return preferred_width_;
  }

  /** 获取显式期望高度，空值表示根据内容自动测量。 */
  [[nodiscard]] std::optional<float> preferred_height() const noexcept {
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
  [[nodiscard]] HorizontalAlignment horizontal_alignment() const noexcept {
    return horizontal_;
  }

  /**
   * 控件的垂直对齐方式，默认 Stretch。
   * 在交叉轴为垂直的布局（如 HBox）中决定控件在槽位内的垂直摆放；
   * 主轴为垂直的布局（如 VBox）中该属性通常不起作用。
   */
  [[nodiscard]] VerticalAlignment vertical_alignment() const noexcept {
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
  [[nodiscard]] float flex() const noexcept {
    return flex_;
  }

  /**
   * 设置控件在弹性布局中的伸缩权重，并触发重新布局。
   * @param value 非负权重，0 表示不参与伸缩
   */
  void set_flex(float value) noexcept;

  /**
   * 是否显示控件
   */
  [[nodiscard]] bool visible() const noexcept {
    return visible_;
  }

  /**
   * 设置控件可见性
   */
  void set_visible(const bool v) noexcept {
    if (visible_ == v) return;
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
   * 获取当前控件所属指针
   * @return 窗口指针
   */
  [[nodiscard]] WindowBase *window();

  /**
   * 获取当前控件所属窗口，未挂载到窗口时返回空指针。
   * @return 窗口指针，未挂载时为空
   */
  [[nodiscard]] WindowBase *attached_window() noexcept;

  /**
   * 获取控件的事件连接作用域，控件销毁时断开其中全部连接。
   * @return 连接作用域
   */
  [[nodiscard]] Scope &events() noexcept {
    return scope_;
  }

  /**
   * 坐标是否被控件包含
   */
  [[nodiscard]] bool contains(float x, float y) const;

  /**
   * 移除布局
   */
  void remove_layout();

  /**
   * 设置手动几何状态，不改变期望尺寸；父控件有布局时由布局管理几何状态。
   * @param rect 控件所占rect，基于父控件
   */
  void set_geometry(const SkRect &rect) noexcept;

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
  void apply_layout_geometry(const SkRect &rect) noexcept;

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
  void move(const SkPoint &point) noexcept;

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
  virtual void paint(SkCanvas *canvas) {
  }

  /**
   * 绘制所有控件
   */
  virtual void render(SkCanvas *canvas);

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
   * 设置覆盖层并接管其所有权；覆盖层绘制在子控件之上、优先参与命中检测，不参与子控件布局。
   * @param overlay 挂到本控件下的覆盖层，须为没有父控件的新建控件；空指针表示移除并销毁
   */
  void set_overlay(Widget *overlay) noexcept;

  /**
   * 更新布局
   */
  void update_layout();

  /**
   * 更新孩子布局
   */
  virtual void layout_children();

  /**
   * 开启一段动画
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
      from, to, duration, std::forward<Bezier>(bezier)..., static_cast<ClassType *>(this)
    );
  }

  /**
   * 开启一段动画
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
    animation_manager->start(from, to, duration, value, std::forward<Bezier>(bezier)...);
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
   * 订阅时立即以当前值回调一次；回调在属性写入线程同步执行，
   * 后台线程写入的属性需自行切换到 UI 线程。
   * @tparam Source 提供 bind(slot) 的订阅源，例如 Property<T>
   * @tparam Slot 槽函数类型
   * @param source 订阅源
   * @param slot 槽函数
   */
  template <typename Source, typename Slot>
    requires requires(Source &source, Slot &slot) { source.bind(std::move(slot)); }
  void bind(Source &source, Slot &&slot) {
    scope_.store(source.bind(std::forward<Slot>(slot)));
  }

protected:
  Widget *parent_ = nullptr;         // 父控件
  std::vector<Widget *> children_;   // 子控件列表
  Widget *overlay_ = nullptr;        // 覆盖层，由本控件持有，不进入子控件列表
  LayoutDirty layout_dirty_ {};      // 脏布局类型
  Layout<Widget> *layout_ = nullptr; // 布局
  float x_ = 0.f;                    // 控件x 坐标
  float y_ = 0.f;                    // 控件y 坐标
  float width_ = 0.f;                // 控件宽度
  float height_ = 0.f;               // 控件高度
  Insets margin_;                    // 外边距，由父布局预留
  SizeConstraints size_constraints_; // 布局约束信息
  HorizontalAlignment horizontal_ = HorizontalAlignment::Stretch; // 水平对齐
  VerticalAlignment vertical_ = VerticalAlignment::Stretch;       // 垂直对齐
  float flex_ = 1.0f;                                             // 弹性伸缩权重

  /**
   * 是否位于当前 hover 路径上
   */
  bool visible_ = true;

  /**
   * 是否正在被hover - 自动修改
   * 判断鼠标是否在控件内，该属性自动修改，无需手动赋值
   */
  bool hovered_ = false;

  /**
   * 是否正在被鼠标左键按下，由分发逻辑自动维护
   */
  bool pressed_ = false;

  /**
   * 当前控件是否收到尚未松开的右键按下事件
   */
  bool right_pressed_ = false;

  /**
   * 测量内容的自然尺寸；默认委托布局测量，没有布局时取可见子控件占用尺寸的最大值。
   * 自定义控件可重写此函数，内容变化后应调用 mark_layout_dirty 使测量缓存失效。
   * @return 不包含自身外边距、未应用自身尺寸约束的内容尺寸
   */
  [[nodiscard]] virtual SkSize measure_content() const;

  /**
   * 鼠标移动事件分发
   * @param x x: 相对于控件左上角
   * @param y y: 相对于控件左上角
   */
  virtual void mouse_move(float x, float y);

  /**
   * 鼠标左侧点击事件分发
   * @param x 鼠标位置x: 相对于控件左上角
   * @param y 鼠标位置y: 相对于控件左上角
   */
  virtual void mouse_left_pressed(float x, float y);

  /**
   * 鼠标左侧松开事件分发
   * @param x 鼠标位置x: 相对于控件左上角
   * @param y 鼠标位置y: 相对于控件左上角
   */
  virtual void mouse_left_released(float x, float y);

  /**
   * 鼠标右侧点击事件分发
   * @param x 鼠标位置x: 相对于控件左上角
   * @param y 鼠标位置y: 相对于控件左上角
   */
  virtual void mouse_right_pressed(float x, float y);

  /**
   * 鼠标右侧松开事件分发
   * @param x 鼠标位置x: 相对于控件左上角
   * @param y 鼠标位置y: 相对于控件左上角
   */
  virtual void mouse_right_released(float x, float y);

  /**
   * 鼠标滚轮事件分发
   * @param x 鼠标位置x（相对于控件左上角）
   * @param y 鼠标位置y（相对于控件左上角）
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量
   */
  virtual void mouse_wheel(float x, float y, float delta_x, float delta_y);

  /**
   * 鼠标移动事件
   * @param x 鼠标当前位置 x
   * @param y 相对于左上角
   */
  virtual void on_mouse_move(float x, float y) {
  }

  /**
   * 鼠标进入
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_enter(float x, float y) {
  }

  /**
   * 鼠标移出
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_leave(float x, float y) {
  }

  /**
   * 鼠标左侧点击事件
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_left_pressed(float x, float y) {
  }

  /**
   * 鼠标左侧松开事件
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_left_released(float x, float y) {
  }

  /**
   * 鼠标右侧点击事件
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_right_pressed(float x, float y) {
  }

  /**
   * 鼠标右侧松开事件
   * @param x 鼠标当前位置 x
   * @param y 鼠标当前位置 y
   */
  virtual void on_mouse_right_released(float x, float y) {
  }

  /**
   * 鼠标滚轮事件
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量（正值向上，负值向下）
   */
  virtual void on_mouse_wheel(float delta_x, float delta_y) {
  }

  /**
   * 标记脏区域
   * @param reason 模式
   */
  void mark_layout_dirty(LayoutDirty reason = LayoutDirty::Self);

  /**
   * 仅请求所属窗口重绘，不触发布局失效；适用于随时间变化的纯绘制内容。
   */
  void request_repaint();

  /**
   * 按实际命中结果更新整条 hover 路径，仅产生 enter / leave，不产生 move。
   * 调用方应先确认当前控件已命中；平台入口负责在事件分发前调用。
   * @param x 相对于控件左上角的横坐标
   * @param y 相对于控件左上角的纵坐标
   */
  void update_hover_state(float x, float y);

  /**
   * 沿唯一 hover 路径递归清除悬浮状态，路径上已隐藏的控件也需要清理。
   * @param x 相对于控件左上角的横坐标
   * @param y 相对于控件左上角的纵坐标
   */
  void clear_hover_state(float x = 0.f, float y = 0.f);

private:
  friend class Layout<Widget>;                 // 允许布局基类访问控件内部状态
  WindowBase *window_ = nullptr;               // 窗口指针
  Widget *hovered_child_ = nullptr;            // hover 路径上的唯一直接子控件
  Widget *mouse_capture_ = nullptr;            // 左键按下时捕获的直接子控件
  Widget *right_mouse_capture_ = nullptr;      // 右键按下时捕获的直接子控件
  std::optional<float> preferred_width_;       // 显式期望宽度，空值时自动测量
  std::optional<float> preferred_height_;      // 显式期望高度，空值时自动测量
  mutable std::optional<SkSize> desired_size_; // 经约束的测量缓存，几何变化不影响此值
  Scope scope_;                                // 事件连接作用域，最后析构

  /**
   * 按绘制顺序从上到下查找唯一命中的直接子控件。
   * @param x 内容区域中的横坐标
   * @param y 内容区域中的纵坐标
   * @return 命中的子控件，无命中时返回空指针
   */
  [[nodiscard]] Widget *hit_test_child(float x, float y) const;

  /** 解除并销毁当前覆盖层，析构期间覆盖层不再回调本控件。 */
  void release_overlay() noexcept;
};

void Widget::add_widget(Widget *widget) {
  widget->parent_ = this;
  children_.push_back(widget);
  mark_layout_dirty(LayoutDirty::Children);
}

void Widget::remove_widget(Widget *widget) {
  if (widget == nullptr) {
    return;
  }

  // 覆盖层不进入 children_，单独摘除
  if (widget == overlay_) {
    overlay_ = nullptr;
    if (hovered_child_ == widget) hovered_child_ = nullptr;
    if (mouse_capture_ == widget) mouse_capture_ = nullptr;
    if (right_mouse_capture_ == widget) right_mouse_capture_ = nullptr;
    widget->parent_ = nullptr;
    mark_layout_dirty(LayoutDirty::Children);
    dispatcher.post([widget] { delete widget; });
    return;
  }

  const auto it = std::ranges::find(children_, widget);
  if (it == children_.end()) {
    return;
  }

  // 立即脱离控件树，本帧后续的布局、绘制、命中检测不再访问它；
  // 对象本身延迟到任务队列销毁，避免在事件/定时器回调里 delete this。
  children_.erase(it);
  if (hovered_child_ == widget) hovered_child_ = nullptr;
  if (mouse_capture_ == widget) mouse_capture_ = nullptr;
  if (right_mouse_capture_ == widget) right_mouse_capture_ = nullptr;
  widget->parent_ = nullptr;
  mark_layout_dirty(LayoutDirty::Children);
  dispatcher.post([widget] { delete widget; });
}

void Widget::remove_this() {
  if (parent_ != nullptr) {
    parent_->remove_widget(this);
  }
}

void Widget::set_overlay(Widget *overlay) noexcept {
  if (overlay_ == overlay) {
    return;
  }

  release_overlay();
  overlay_ = overlay;
  if (overlay_ != nullptr) {
    // 覆盖层挂到控件树上以找到所属窗口，但不进入子控件列表
    overlay_->parent_ = this;
  }
  mark_layout_dirty(LayoutDirty::Children);
}

void Widget::render(SkCanvas *canvas) {
  canvas->save();

  // 变换到self_box
  canvas->translate(x_, y_);

  // 绘制自身
  paint(canvas);

  // 子控件位置已由父布局扣除其外边距，无需再次平移。
  for (auto *const child : children_) {
    if (child->visible_) {
      child->render(canvas);
    }
  }

  // 绘制overlay
  if (overlay_ && overlay_->visible_) {
    overlay_->render(canvas);
  }

  canvas->restore();
}

void Widget::mark_layout_dirty(const LayoutDirty reason) {
  // 内容可能在已标记布局失效后再次被测量，因此每次变化都需要清除整条祖先链的缓存。
  desired_size_.reset();
  layout_dirty_ |= reason;

  // 控件内容变化时立刻请求所属窗口重绘，事件循环可以按窗口调度刷新。
  if (auto *const owner = attached_window()) {
    owner->request_redraw();
  }

  // 传播标记
  if (parent_ != nullptr) {
    parent_->mark_layout_dirty(LayoutDirty::Children);
  }
}

void Widget::request_repaint() {
  if (auto *const owner = attached_window()) {
    owner->request_redraw();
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

  // 覆盖层的定位依赖本控件的最新几何，本控件每次布局后都重新布局覆盖层
  if (overlay_) {
    overlay_->layout_dirty_ |= LayoutDirty::Self;
    overlay_->update_layout();
  }
}

void Widget::release_overlay() noexcept {
  auto *const overlay = std::exchange(overlay_, nullptr);
  if (overlay == nullptr) {
    return;
  }

  // 覆盖层可能正处于 hover 或鼠标捕获状态，先解除本控件持有的状态指针
  if (hovered_child_ == overlay) {
    hovered_child_ = nullptr;
  }
  if (mouse_capture_ == overlay) {
    mouse_capture_ = nullptr;
  }
  if (right_mouse_capture_ == overlay) {
    right_mouse_capture_ = nullptr;
  }
  overlay->parent_ = nullptr;
  delete overlay;
}

Widget::~Widget() {
  for (auto *const child : children_) {
    // 本控件析构不需要再次处理自身
    child->parent_ = nullptr;
    delete child;
  }
  release_overlay();
  if (parent_) {
    // 子控件可被单独销毁，父控件不能继续持有其事件状态指针。
    if (parent_->hovered_child_ == this) {
      parent_->hovered_child_ = nullptr;
    }
    if (parent_->mouse_capture_ == this) {
      parent_->mouse_capture_ = nullptr;
    }
    if (parent_->right_mouse_capture_ == this) {
      parent_->right_mouse_capture_ = nullptr;
    }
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

WindowBase *Widget::window() {
  if (auto *const attached = attached_window()) {
    return attached;
  }

  throw std::runtime_error("Can not find a window!");
}

WindowBase *Widget::attached_window() noexcept {
  if (window_) {
    return window_;
  }

  auto *parent = parent_;
  while (parent) {
    if (auto *const attached = dynamic_cast<WindowBase *>(parent)) {
      window_ = attached;
      return attached;
    }
    parent = parent->parent_;
  }
  return nullptr;
}

bool Widget::contains(const float x, const float y) const {
  return x >= x_ && x < x_ + width_ && y >= y_ && y < y_ + height_;
}

void Widget::set_geometry(const SkRect &rect) noexcept {
  if (parent_ && parent_->layout_ != nullptr) {
    return;
  }

  apply_layout_geometry(rect);
}

// clang-format off
void Widget::set_geometry(const float x, const float y, const float width, const float height) noexcept {
  set_geometry(SkRect::MakeXYWH(x, y, width, height));
}

// clang-format on

void Widget::apply_layout_geometry(const SkRect &rect) noexcept {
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

SkSize Widget::desired_size() const {
  if (!desired_size_) {
    const auto content =
      preferred_width_ && preferred_height_ ? SkSize::MakeEmpty() : measure_content();
    desired_size_ = SkSize::Make(
      size_constraints_.clamp_width(preferred_width_.value_or(content.width())),
      size_constraints_.clamp_height(preferred_height_.value_or(content.height()))
    );
  }
  return *desired_size_;
}

/**
 * 如果自身存在布局则通过布局计算期望值 比如 vbox等
 * 如果自身不存在则找到所有child里期望最高的
 */
SkSize Widget::measure_content() const {
  if (layout_) {
    return layout_->measure(*this);
  }

  float width = 0.f, height = 0.f;
  for (const auto *const child : children_) {
    if (!child->visible()) continue;
    const auto desired = child->desired_size();
    const auto margin = child->margin();
    width = std::max(width, desired.width() + margin.left + margin.right);
    height = std::max(height, desired.height() + margin.top + margin.bottom);
  }
  return { width, height };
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
  if (preferred_width_ == width) return;
  preferred_width_ = width;
  mark_layout_dirty();
}

void Widget::set_preferred_height(const std::optional<float> height) noexcept {
  if (preferred_height_ == height) return;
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
  if (horizontal_ == alignment) return;

  horizontal_ = alignment;
  mark_layout_dirty();
}

void Widget::set_vertical_alignment(const VerticalAlignment alignment) noexcept {
  if (vertical_ == alignment) return;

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
}

void Widget::move(const SkPoint &point) noexcept {
  move(point.x(), point.y());
}

void Widget::set_x(const float x) noexcept {
  if (parent_ && parent_->layout_ || x == x_) {
    return;
  }

  x_ = x;
}

void Widget::set_y(const float y) noexcept {
  if (parent_ && parent_->layout_ || y == y_) {
    return;
  }

  y_ = y;
}

Widget *Widget::hit_test_child(const float x, const float y) const {
  // 优先判定覆盖层
  if (overlay_ && overlay_->visible_ && overlay_->contains(x, y)) {
    return overlay_;
  }

  for (auto *const child : std::views::reverse(children_)) {
    if (child->visible_ && child->contains(x, y)) {
      return child;
    }
  }
  return nullptr;
}

void Widget::update_hover_state(const float x, const float y) {
  if (!hovered_) {
    hovered_ = true;
    on_mouse_enter(x, y);
  }

  if (auto *const target = hit_test_child(x, y); hovered_child_ != target) {
    // 只清理旧 hover 分支，不受其当前可见性影响。
    if (auto *const previous = std::exchange(hovered_child_, nullptr)) {
      previous->clear_hover_state(x - previous->x_, y - previous->y_);
    }
    hovered_child_ = target;
  }

  if (hovered_child_ != nullptr) {
    hovered_child_->update_hover_state(x - hovered_child_->x_, y - hovered_child_->y_);
  }
}

void Widget::mouse_move(const float x, const float y) {
  on_mouse_move(x, y);

  // hover 和捕获独立：拖出边界后仍能移动，但不会占用其他控件的 hover。
  const std::array targets { hovered_child_, mouse_capture_, right_mouse_capture_ };
  for (std::size_t index = 0; index < targets.size(); ++index) {
    auto *const child = targets[index];
    if (child == nullptr || !child->visible_) continue;
    if (std::find(targets.begin(), targets.begin() + index, child) != targets.begin() + index) {
      continue;
    }
    child->mouse_move(x - child->x_, y - child->y_);
  }
}

void Widget::mouse_left_pressed(const float x, const float y) {
  if (!hovered_ || pressed_) return;

  // 必须先建立捕获和按下状态，再调用用户回调。
  pressed_ = true;
  mouse_capture_ = hovered_child_;
  if (mouse_capture_ != nullptr) {
    mouse_capture_->mouse_left_pressed(x - mouse_capture_->x_, y - mouse_capture_->y_);
  }
  on_mouse_left_pressed(x, y);
}

void Widget::mouse_left_released(const float x, const float y) {
  // 松开只回到原来的按下分支，不交给当前位置的新目标。
  auto *const captured = std::exchange(mouse_capture_, nullptr);
  const bool was_pressed = pressed_;
  pressed_ = false;
  if (captured != nullptr) {
    captured->mouse_left_released(x - captured->x_, y - captured->y_);
  }
  if (was_pressed) {
    on_mouse_left_released(x, y);
  }
}

void Widget::mouse_right_pressed(const float x, const float y) {
  if (!hovered_ || right_pressed_) {
    return;
  }

  right_pressed_ = true;
  right_mouse_capture_ = hovered_child_;
  if (right_mouse_capture_ != nullptr) {
    right_mouse_capture_->mouse_right_pressed(
      x - right_mouse_capture_->x_, y - right_mouse_capture_->y_
    );
  }
  on_mouse_right_pressed(x, y);
}

void Widget::mouse_right_released(const float x, const float y) {
  auto *const captured = std::exchange(right_mouse_capture_, nullptr);
  const bool was_pressed = right_pressed_;
  right_pressed_ = false;
  if (captured != nullptr) {
    captured->mouse_right_released(x - captured->x_, y - captured->y_);
  }
  if (was_pressed) {
    on_mouse_right_released(x, y);
  }
}

void Widget::mouse_wheel(const float x, const float y, const float delta_x, const float delta_y) {
  if (!hovered_) return;

  on_mouse_wheel(delta_x, delta_y);
  if (hovered_child_ != nullptr) {
    hovered_child_->mouse_wheel(x - hovered_child_->x_, y - hovered_child_->y_, delta_x, delta_y);
  }
}

void Widget::clear_hover_state(const float x, const float y) {
  if (auto *const child = std::exchange(hovered_child_, nullptr)) {
    child->clear_hover_state(x - child->x_, y - child->y_);
  }
  if (hovered_) {
    hovered_ = false;
    on_mouse_leave(x, y);
  }
}

} // namespace ui
