export module yuri.test.mouse_dispatch;

import std;
import yuri.ui.core;
import yuri.ui.components;
import yuri.graphics;
import yuri.log;
import yuri.core;
import yuri.ui.animation;
import yuri.ui.layout;
import yuri.ui.dsl;
import yuri.ui.render;
import yuri.ui.runtime;
import yuri.ui.style;
import yuri.ui.theme;
import yuri.ui.views;
import yuri.profiling;
import yuri.platform;

using namespace yuri;

using namespace yuri::ui;
using namespace yuri::ui::components;

namespace {

struct TestContext {
public:
  std::size_t checks = 0; // 当前用例的断言数量
  std::size_t inputs = 0; // 当前用例的输入数量
  std::size_t events = 0; // 当前用例记录的探针回调数量
};

TestContext context; // 当前串行执行用例的统计信息

struct Event {
public:
  std::string name;               // 事件所属控件
  std::string type;               // 事件类型
  yuri::graphics::Point position; // 控件本地坐标，滚轮事件记录滚动量
};

/**
 * 检查测试条件，失败时在所有构建模式下报告错误。
 * @param condition 需要满足的条件
 * @param message 检查目的和失败原因
 * @param location 断言所在的源码位置
 */
void require(
  const bool condition,
  const std::string_view message,
  const std::source_location location = std::source_location::current()
) {
  ++context.checks;
  if (!condition) {
    throw std::runtime_error(
      std::format(
        "{}:{} [{}] {}", location.file_name(), location.line(), location.function_name(), message
      )
    );
  }
  yuri::debug("  [断言通过] {}", message);
}

/**
 * 返回鼠标按键在事件记录里使用的前缀。
 * @param button 鼠标按键
 * @return 事件类型的前缀
 */
std::string_view button_prefix(const platform::MouseButton button) {
  switch (button) {
    case platform::MouseButton::Left: return "left";
    case platform::MouseButton::Middle: return "middle";
    case platform::MouseButton::Right: return "right";
    case platform::MouseButton::Extra1: return "extra1";
    case platform::MouseButton::Extra2: return "extra2";
  }
  return "unknown";
}

/** 可记录鼠标事件的测试控件；纯 Widget 不参与鼠标分发，所以探针继承 MouseWidget。 */
class Probe : public MouseWidget {
public:
  /**
   * 创建可记录鼠标事件的测试控件。
   * @param name 控件名称
   * @param events 共享事件记录
   * @param parent 父控件
   */
  /**
   * 创建探针。
   * @param name 控件名称
   * @param events 共享事件记录
   * @param parent 父控件
   */
  Probe(std::string name, std::vector<Event> &events, Widget *parent = nullptr);

  std::function<void()> leave_action; // 离开回调记录事件之后执行的动作
  std::function<void()> press_action; // 按下回调记录事件之后执行的动作

  /** 获取当前悬浮状态。 */
  [[nodiscard]] bool hovered() const {
    return is_hovered();
  }

  /** 获取当前左键按下状态。 */
  [[nodiscard]] bool pressed() const {
    return is_pressed(platform::MouseButton::Left);
  }

protected:
  bool require_hover = true; // 回调里是否断言悬停状态；作为事件入口时捕获期间悬停不成立，需要关闭

  /**
   * 记录鼠标进入事件。
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   */
  void on_mouse_enter(float x, float y) override;

  /**
   * 记录鼠标离开事件。
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   */
  void on_mouse_leave(float x, float y) override;

  /**
   * 记录鼠标移动事件，不拦截事件。
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   * @return 恒为 false，移动继续向外层传播
   */
  bool on_mouse_move(float x, float y) override;

  /**
   * 检查按下状态并记录事件，不拦截事件。
   * @param button 按下的按键
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   * @return 恒为 false，按下继续向外层传播
   */
  bool on_mouse_press(platform::MouseButton button, float x, float y) override;

  /**
   * 检查松开状态并记录事件，不拦截事件。
   * @param button 松开的按键
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   * @return 恒为 false，松开继续向外层传播
   */
  bool on_mouse_release(platform::MouseButton button, float x, float y) override;

  /**
   * 记录滚轮事件，不拦截事件。
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量
   * @return 恒为 false，滚动继续向外层传播
   */
  bool on_mouse_wheel(float delta_x, float delta_y) override;

protected:
  /**
   * 记录并打印回调及其坐标，保留事件顺序以便断言。
   * @param type 回调类型
   * @param x 本地横坐标，滚轮回调中为水平滚动量
   * @param y 本地纵坐标，滚轮回调中为垂直滚动量
   */
  void record_event(std::string_view type, float x, float y);

  std::string name_;           // 控件名称
  std::vector<Event> &events_; // 共享事件记录
};

enum class MouseEventType {
  Enter,         // 进入输入区域，不产生 move
  Leave,         // 离开输入区域，不取消按键捕获
  Move,          // 鼠标移动
  LeftPressed,   // 左键按下
  LeftReleased,  // 左键松开
  RightPressed,  // 右键按下
  RightReleased, // 右键松开
  Wheel,         // 滚轮滚动
};

/**
 * 返回输入事件的可读名称。
 * @param type 鼠标事件类型
 * @return 日志使用的事件名称
 */
std::string_view input_name(const MouseEventType type) {
  switch (type) {
    case MouseEventType::Enter: return "enter";
    case MouseEventType::Leave: return "leave";
    case MouseEventType::Move: return "move";
    case MouseEventType::LeftPressed: return "left_pressed";
    case MouseEventType::LeftReleased: return "left_released";
    case MouseEventType::RightPressed: return "right_pressed";
    case MouseEventType::RightReleased: return "right_released";
    case MouseEventType::Wheel: return "wheel";
  }
  return "unknown";
}

/**
 * 测试用的宿主：没有原生窗口，记录生效过的指针形状，并提供“已绘制一帧”的入口。
 */
class TestHost final : public WindowBase {
public:
  using WindowBase::WindowBase;

  /** 模拟绘制了一帧，清除重绘请求。 */
  void present() noexcept {
    redraw_requested_ = false;
  }

  /**
   * 指针以给定坐标离开内容区：离开回调使用给定坐标，随后的收尾与平台离开事件相同。
   * @param x 离开时的横坐标
   * @param y 离开时的纵坐标
   */
  void leave_at(const float x, const float y) {
    mouse_router().leave(x, y);
    settle_mouse();
  }

  /** 获取依次生效过的指针形状。 */
  [[nodiscard]] const std::vector<platform::CursorShape> &cursor_history() const noexcept {
    return cursors_;
  }

  /** 平台是否被告知当前由界面控件独占指针。 */
  [[nodiscard]] bool pointer_captured() const noexcept {
    return pointer_captured_;
  }

protected:
  void apply_cursor(const platform::CursorShape shape) override {
    cursors_.push_back(shape);
  }

  void apply_pointer_capture(const bool captured) noexcept override {
    pointer_captured_ = captured;
  }

private:
  std::vector<platform::CursorShape> cursors_; // 依次生效过的指针形状
  bool pointer_captured_ = false;              // 指向平台的捕获状态
};

/**
 * 模拟平台入口的探针：自带一个无原生窗口的宿主，把平台事件投进以本控件为入口的子树，
 * 与真实窗口走同一条事件路由。
 */
class InputHost : public Probe {
public:
  /**
   * 创建带宿主的输入入口。
   * @param name 控件名称
   * @param events 共享事件记录
   * @param parent 父控件，可为空
   */
  InputHost(std::string name, std::vector<Event> &events, Widget *parent = nullptr) :
    Probe(std::move(name), events, parent), host_(std::make_unique<TestHost>(*this)) {
    // 入口控件是捕获路径的最外层，指针捕获期间它不处于悬停状态
    require_hover = false;
  }

  /**
   * 向入口子树注入一个事件，入口控件不可见时忽略。
   * @param type 鼠标事件类型
   * @param x 入口控件的本地横坐标
   * @param y 入口控件的本地纵坐标
   * @param delta_x 水平滚动量
   * @param delta_y 垂直滚动量
   */
  void
  send_mouse_event(MouseEventType type, float x, float y, float delta_x = 0, float delta_y = 0);

  /**
   * 清除整条悬停路径，离开回调使用给定的坐标。
   * @param x 入口控件的本地横坐标
   * @param y 入口控件的本地纵坐标
   */
  void clear_hover_state(const float x, const float y) {
    host_->leave_at(x, y);
  }

  /** 获取把事件路由进本控件子树的宿主。 */
  [[nodiscard]] TestHost &host() noexcept {
    return *host_;
  }

private:
  std::unique_ptr<TestHost> host_; // 本控件子树的宿主，先于探针本身销毁
};

Probe::Probe(std::string name, std::vector<Event> &events, Widget *parent) :
  MouseWidget(parent), name_(std::move(name)), events_(events) {
}

void Probe::record_event(const std::string_view type, const float x, const float y) {
  ++context.events;
  yuri::debug(
    "  [回调 #{}] {}.{} {}=({}, {}) hover={} pressed={}",
    context.events,
    name_,
    type,
    type == "wheel" ? "滚动量" : "本地坐标",
    x,
    y,
    static_cast<bool>(is_hovered()),
    static_cast<bool>(is_pressed(platform::MouseButton::Left))
  );
  events_.push_back({ name_, std::string(type), yuri::graphics::Point::make(x, y) });
}

void Probe::on_mouse_enter(const float x, const float y) {
  if (require_hover) {
    require(is_hovered(), "enter callback must observe hovered state");
  }
  record_event("enter", x, y);
}

void Probe::on_mouse_leave(const float x, const float y) {
  if (require_hover) {
    require(!is_hovered(), "leave callback must observe cleared hover state");
  }
  record_event("leave", x, y);
  if (leave_action) {
    leave_action();
  }
}

bool Probe::on_mouse_move(const float x, const float y) {
  record_event("move", x, y);
  return false;
}

bool Probe::on_mouse_press(const platform::MouseButton button, const float x, const float y) {
  if (require_hover) {
    require(is_hovered(), "press callback must observe hover state");
  }
  require(is_pressed(button), "press callback must observe pressed state");
  record_event(std::format("{}_pressed", button_prefix(button)), x, y);
  if (press_action) {
    press_action();
  }
  return false;
}

bool Probe::on_mouse_release(const platform::MouseButton button, const float x, const float y) {
  require(!is_pressed(button), "release callback must observe cleared pressed state");
  record_event(std::format("{}_released", button_prefix(button)), x, y);
  return false;
}

bool Probe::on_mouse_wheel(const float delta_x, const float delta_y) {
  record_event("wheel", delta_x, delta_y);
  return false;
}

void InputHost::send_mouse_event(
  const MouseEventType type,
  const float x,
  const float y,
  const float delta_x,
  const float delta_y
) {
  ++context.inputs;
  yuri::info(
    "  [输入 #{}] {} 坐标=({}, {}) 滚动量=({}, {})",
    context.inputs,
    input_name(type),
    x,
    y,
    delta_x,
    delta_y
  );
  if (!visible()) {
    yuri::debug("  [忽略输入] 入口控件不可见");
    return;
  }
  // 与真实窗口一致：把平台事件交给宿主，由宿主的路由器分发
  namespace input = yuri::platform;
  switch (type) {
    case MouseEventType::Enter: host_->handle_event(input::PointerEnter { x, y }); break;
    case MouseEventType::Leave: host_->leave_at(x, y); break;
    case MouseEventType::Move: host_->handle_event(input::PointerMotion { x, y }); break;
    case MouseEventType::LeftPressed:
      host_->handle_event(input::PointerButton { x, y, input::MouseButton::Left, true });
      break;
    case MouseEventType::LeftReleased:
      host_->handle_event(input::PointerButton { x, y, input::MouseButton::Left, false });
      break;
    case MouseEventType::RightPressed:
      host_->handle_event(input::PointerButton { x, y, input::MouseButton::Right, true });
      break;
    case MouseEventType::RightReleased:
      host_->handle_event(input::PointerButton { x, y, input::MouseButton::Right, false });
      break;
    case MouseEventType::Wheel:
      host_->handle_event(input::PointerAxis { x, y, delta_x, delta_y });
      break;
  }
}

/**
 * 统计指定控件收到的事件数量。
 * @param events 事件记录
 * @param name 控件名称
 * @param type 事件类型
 * @return 匹配的事件数量
 */
auto event_count(
  const std::vector<Event> &events,
  const std::string_view name,
  const std::string_view type
) {
  return std::ranges::count_if(events, [&](const Event &event) {
    return event.name == name && event.type == type;
  });
}

/**
 * 严格核对全部回调的目标、类型、顺序和坐标，失败时打印预期值与实际值。
 * @param actual 实际回调列表
 * @param expected 预期回调列表
 */
void require_events(const std::vector<Event> &actual, const std::initializer_list<Event> expected) {
  require(
    actual.size() == expected.size(),
    std::format("回调数量：预期 {}，实际 {}", expected.size(), actual.size())
  );
  std::size_t index = 0;
  for (const auto &event : expected) {
    const auto &received = actual.at(index++);
    require(
      received.name == event.name && received.type == event.type
        && received.position == event.position,
      std::format(
        "回调 #{}：预期 {}.{}({}, {})，实际 {}.{}({}, {})",
        index,
        event.name,
        event.type,
        event.position.x,
        event.position.y,
        received.name,
        received.type,
        received.position.x,
        received.position.y
      )
    );
  }
}

/**
 * 比较滚动位置，允许浮点计算产生的小误差。
 * @param actual 实际值
 * @param expected 预期值
 * @param message 检查目的
 */
void require_near(const float actual, const float expected, const std::string_view message) {
  constexpr float kTolerance = 0.001f; // 滚动位置的比较精度
  require(
    std::abs(actual - expected) <= kTolerance,
    std::format("{}：预期 {}，实际 {}", message, expected, actual)
  );
}

class AnimationScope {
public:
  /** 隔离动画管理器和帧时间，避免滚动动画跨用例持有已销毁控件。 */
  AnimationScope();

  /** 恢复原管理器和帧时间，未完成动画随局部管理器一起销毁。 */
  ~AnimationScope();

  /** 推进测试帧时间，使本用例已启动的滚动和反馈动画确定性完成，无需等待。 */
  void finish();

  /** 推进指定毫秒并更新动画，模拟动画进行中的一个渲染帧。 */
  void advance(std::uint64_t milliseconds);

  /** 是否还有没有结束的动画。 */
  [[nodiscard]] bool has_animations() const noexcept {
    return manager_.has_animations();
  }

private:
  yuri::ui::animation::AnimationManager manager_;           // 本用例独立的动画管理器
  yuri::ui::animation::AnimationManager *previous_manager_; // 原动画管理器
  std::uint64_t previous_time_;                             // 原帧时间
};

AnimationScope::AnimationScope() :
  previous_manager_(animation_manager), previous_time_(yuri::profiling::frame_clock.now) {
  animation_manager = &manager_;
}

AnimationScope::~AnimationScope() {
  animation_manager = previous_manager_;
  yuri::profiling::frame_clock.now = previous_time_;
}

void AnimationScope::finish() {
  constexpr std::uint64_t kFrameStep = 1'000'000; // 测试专用的一秒帧步长，单位为微秒
  yuri::profiling::frame_clock.now += kFrameStep;
  require(!manager_.update(), "本轮动画应全部完成");
}

void AnimationScope::advance(const std::uint64_t milliseconds) {
  yuri::profiling::frame_clock.now += milliseconds * 1000;
  manager_.update();
}

/** 验证无 move 直接按下时，整条路径先 enter，随后再处理 pressed。 */
void test_press_without_move() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(10, 20, 100, 100);
  auto *const leaf = new Probe("leaf", events, panel);
  leaf->set_geometry(5, 6, 50, 50);

  root.send_mouse_event(MouseEventType::LeftPressed, 18, 30);
  require(events.size() == 6, "press must emit three enters and three presses without moves");
  require(
    events.at(0).name == "root" && events.at(1).name == "panel" && events.at(2).name == "leaf",
    "enter must run from root to leaf"
  );
  for (std::size_t index = 0; index < 3; ++index) {
    require(events.at(index).type == "enter", "all enters must precede every press callback");
    require(events.at(index + 3).type == "left_pressed", "press must follow hover synchronization");
  }
  require(
    events.at(3).position == yuri::graphics::Point::make(3, 4),
    "nested press must use local coordinates"
  );
  root.send_mouse_event(MouseEventType::LeftReleased, 210, 220);
  require(!root.hovered() && !panel->hovered() && !leaf->hovered(), "outside release clears hover");
  require(!root.pressed() && !panel->pressed() && !leaf->pressed(), "outside release clears press");
  require(events.at(6).name == "leaf" && events.at(6).type == "leave", "leave must run from leaf");
  require(
    events.at(6).position == yuri::graphics::Point::make(195, 194),
    "leave preserves actual coordinates"
  );
  require(event_count(events, "leaf", "left_released") == 1, "outside release reaches capture");
}

/** 验证重叠控件的 move、点击、滚轮采用同一绘制层级，隐藏分支会收到 leave。 */
void test_overlap_and_visibility() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const bottom = new Probe("bottom", events, &root);
  bottom->set_geometry(0, 0, 100, 100);
  auto *const top = new Probe("top", events, &root);
  top->set_geometry(20, 20, 100, 100);

  root.send_mouse_event(MouseEventType::Move, 30, 30);
  root.send_mouse_event(MouseEventType::LeftPressed, 30, 30);
  root.send_mouse_event(MouseEventType::LeftReleased, 30, 30);
  root.send_mouse_event(MouseEventType::RightPressed, 30, 30);
  root.send_mouse_event(MouseEventType::RightReleased, 30, 30);
  root.send_mouse_event(MouseEventType::Wheel, 30, 30, 2, -3);
  require(top->hovered() && !bottom->hovered(), "only the topmost sibling may hover");
  require(
    event_count(events, "top", "left_pressed") == 1
      && event_count(events, "bottom", "left_pressed") == 0,
    "左键也只命中最上层的重叠控件"
  );
  require(event_count(events, "bottom", "move") == 0, "covered sibling must not receive move");
  require(event_count(events, "top", "right_pressed") == 1, "right press uses topmost target");
  require(event_count(events, "top", "wheel") == 1, "wheel uses topmost target");
  require(event_count(events, "bottom", "wheel") == 0, "wheel must not leak to covered sibling");

  top->set_visible(false);
  root.send_mouse_event(MouseEventType::LeftPressed, 30, 30);
  require(!top->hovered() && bottom->hovered(), "hidden branch must lose hover before new press");
  require(event_count(events, "top", "leave") == 1, "hidden target must still receive leave");
  require(event_count(events, "bottom", "left_pressed") == 1, "press retests visibility");
  root.send_mouse_event(MouseEventType::LeftReleased, 30, 30);
}

/** 验证左右键捕获独立，移动不会重复分发，松开不会转交给新的 hover 目标。 */
void test_independent_capture() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 100);
  auto *const left = new Probe("left", events, &root);
  left->set_geometry(0, 0, 100, 100);
  auto *const right = new Probe("right", events, &root);
  right->set_geometry(100, 0, 100, 100);

  root.send_mouse_event(MouseEventType::LeftPressed, 10, 10);
  root.send_mouse_event(MouseEventType::RightPressed, 110, 10);
  require(!left->hovered() && right->hovered(), "capture must not retain geometric hover");
  events.clear();
  root.send_mouse_event(MouseEventType::Move, 120, 10);
  require(event_count(events, "left", "move") == 1, "left capture keeps receiving moves");
  require(event_count(events, "right", "move") == 1, "hover and right capture must deduplicate");
  root.send_mouse_event(MouseEventType::LeftReleased, 120, 10);
  require(event_count(events, "left", "left_released") == 1, "left release returns to capture");
  require(event_count(events, "right", "left_released") == 0, "hover gets no unmatched release");
  root.send_mouse_event(MouseEventType::RightReleased, 310, 10);
  require(event_count(events, "right", "right_released") == 1, "right capture stays active");
  require(!left->hovered() && !right->hovered(), "outside release leaves all siblings");
}

/** 验证无对应按下时不会派发松开，根控件外不能启动按下或滚轮分发。 */
void test_unmatched_and_outside_events() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  root.send_mouse_event(MouseEventType::LeftReleased, 10, 10);
  root.send_mouse_event(MouseEventType::RightReleased, 10, 10);
  require(event_count(events, "root", "left_released") == 0, "unmatched left release is ignored");
  require(event_count(events, "root", "right_released") == 0, "unmatched right release is ignored");
  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 100, 10);
  root.send_mouse_event(MouseEventType::RightPressed, -1, 10);
  root.send_mouse_event(MouseEventType::Wheel, 10, 100, 0, 1);
  require(!root.pressed(), "outside press must not establish capture");
  require(event_count(events, "root", "left_pressed") == 0, "outside left press is ignored");
  require(event_count(events, "root", "right_pressed") == 0, "outside right press is ignored");
  require(event_count(events, "root", "wheel") == 0, "outside wheel is ignored");
}

/** 验证内容偏移只应用于子控件，自身回调和视口裁剪仍使用本地坐标。 */
void test_content_coordinates() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const viewport = new Probe("viewport", events, &root);
  viewport->set_geometry(10, 10, 80, 80);
  auto *const content = new Probe("content", events, viewport);
  content->set_geometry(0, -10, 80, 100);

  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  require(content->hovered(), "offset content must be hittable inside viewport");
  require(
    events.at(3).name == "content" && events.at(3).position == yuri::graphics::Point::make(10, 20),
    "content press must use transformed local coordinates"
  );
  require(
    events.at(4).name == "viewport" && events.at(4).position == yuri::graphics::Point::make(10, 10),
    "viewport press must retain viewport coordinates"
  );
  root.send_mouse_event(MouseEventType::LeftReleased, 25, 25);
  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 95);
  require(!viewport->hovered() && !content->hovered(), "content must be clipped to viewport");
  require(event_count(events, "content", "left_pressed") == 0, "clipped content cannot be pressed");
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 95);
}

/** 验证显式离开清理隐藏后代，重新进入会再次产生完整的 enter 路径。 */
void test_clear_hover_tree() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  root.send_mouse_event(MouseEventType::Move, 20, 20);
  child->set_visible(false);
  root.clear_hover_state(110, 120);
  require(!root.hovered() && !child->hovered(), "leave must clear hidden descendants");
  require(
    events.at(4).position == yuri::graphics::Point::make(100, 110),
    "hidden leave uses child coordinates"
  );
  child->set_visible(true);
  root.send_mouse_event(MouseEventType::Move, 20, 20);
  require(event_count(events, "root", "enter") == 2, "root must reenter after window leave");
  require(event_count(events, "child", "enter") == 2, "child must reenter after window leave");
}

/** 验证按下控件被销毁后，后续移动和松开不再访问已释放的捕获指针。 */
void test_destroyed_capture() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(0, 0, 100, 100);
  root.send_mouse_event(MouseEventType::LeftPressed, 10, 10);
  root.send_mouse_event(MouseEventType::RightPressed, 10, 10);
  delete child;
  events.clear();
  root.send_mouse_event(MouseEventType::Move, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  root.send_mouse_event(MouseEventType::RightReleased, 20, 20);
  require(
    std::ranges::all_of(
      events,
      [](const Event &event) {
        return event.name == "root";
      }
    ),
    "destroyed child must be removed from hover and both capture chains"
  );
}

/** 验证实际滚动区域的滑块捕获、移出后松开以及滚动后的子控件命中。 */
void test_scroll_area_drag() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 300);
  auto *const area = new ScrollArea(&root);
  area->set_geometry(10, 10, 100, 100);
  auto *const content = new Probe("content", events, area);
  content->set_min_size(100, 300);
  content->set_max_size(100, 300);
  area->layout_children();

  root.send_mouse_event(MouseEventType::LeftPressed, 104, 20);
  require(event_count(events, "content", "left_pressed") == 0, "thumb consumes content press");
  root.host().present();
  root.send_mouse_event(MouseEventType::Move, 104, 35);
  require(root.host().needs_redraw(), "拖动滑块改变偏移时请求重绘");
  root.host().present();
  root.send_mouse_event(MouseEventType::Move, 104, 50);
  require(root.host().needs_redraw(), "悬停和捕获目标不变时继续重绘");
  const auto offset = area->scroll_offset();
  require(offset > 0, "captured thumb must scroll content");
  root.host().present();
  root.send_mouse_event(MouseEventType::Move, 104, 50);
  require(!root.host().needs_redraw(), "滑块位置不变时不重复请求重绘");
  root.send_mouse_event(MouseEventType::Move, 104, 500);
  require_near(area->scroll_offset(), area->max_scroll(), "拖出窗口下方后限制到滚动底部");
  root.send_mouse_event(MouseEventType::Move, 104, -100);
  require_near(area->scroll_offset(), 0, "拖出窗口上方后限制到滚动顶部");
  root.send_mouse_event(MouseEventType::Move, 104, 50);
  require_near(area->scroll_offset(), offset, "移回窗口后继续同一次滑块拖动");
  root.send_mouse_event(MouseEventType::LeftReleased, 250, 250);
  require(event_count(events, "content", "left_released") == 0, "thumb release bypasses content");
  root.send_mouse_event(MouseEventType::Move, 104, 60);
  require(area->scroll_offset() == offset, "outside release must finish scrollbar drag");

  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  const auto event = std::ranges::find_if(events, [](const Event &value) {
    return value.name == "content" && value.type == "left_pressed";
  });
  require(event != events.end(), "scrolled content must receive press without preceding move");
  require(
    event->position == yuri::graphics::Point::make(10, 10 + offset), "scroll offset must apply once"
  );
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
}

/** 验证按钮在按下后被覆盖时不会误触发点击，恢复可见命中后仍可正常点击。 */
void test_covered_button_release() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const button = new Button("Test", &root);
  button->set_geometry(10, 10, 100, 50);
  int clicks = 0;
  auto on_click = [&] {
    ++clicks;
  };
  const Connection on_click_conn = button->clicked.connect(on_click);

  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  auto *const overlay = new Probe("overlay", events, &root);
  overlay->set_geometry(10, 10, 100, 50);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 0, "covered button must not click even when release is within its geometry");
  overlay->set_visible(false);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 1, "uncovered button must click after a new press");
}

/** 验证窗口的覆盖层由宿主持有：优先于控件树命中，后添加的在上层，未处理的按键向外传到入口。 */
void test_window_overlay() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const button = new Button("Test", &root);
  button->set_geometry(10, 10, 100, 50);
  int clicks = 0;
  auto on_click = [&] {
    ++clicks;
  };
  const Connection on_click_conn = button->clicked.connect(on_click);

  auto *const overlay = new Probe("overlay", events);
  overlay->set_geometry(10, 10, 100, 50);
  auto &host = root.host();
  host.add_overlay(overlay);
  require(host.overlays().size() == 1 && host.overlays().front() == overlay, "宿主持有覆盖层");
  require(overlay->attached_window() == &host, "覆盖层挂到宿主上以找到所属窗口");
  require(overlay->root_widget() == overlay, "覆盖层不进入控件树");
  host.add_overlay(overlay);
  require(host.overlays().size() == 1, "重复添加同一个覆盖层不会重复持有");

  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  require(overlay->hovered() && !button->is_hovered(), "覆盖层优先于控件树命中");
  require(overlay->is_mouse_target(), "覆盖层是指针正下方的事件目标");
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 20) },
      { "overlay", "enter", yuri::graphics::Point::make(10, 10) },
      { "overlay", "left_pressed", yuri::graphics::Point::make(10, 10) },
      { "root", "left_pressed", yuri::graphics::Point::make(20, 20) },
    }
  );
  require(root.hovered() && overlay->pressed(), "入口在覆盖层外侧，两者都收到这次按下");

  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 0, "被覆盖层挡住的按钮收不到按下，松开时不会点击");
  require(!overlay->pressed(), "松开只发给收到按下的覆盖层和入口");

  // 后添加的覆盖层绘制在上层，同样优先命中；隐藏的不参与命中
  auto *const top = new Probe("top", events);
  top->set_geometry(10, 10, 100, 50);
  host.add_overlay(top);
  require(host.overlays().size() == 2 && host.overlays().back() == top, "覆盖层由下到上排列");
  root.send_mouse_event(MouseEventType::Move, 25, 25);
  require(top->hovered() && !overlay->hovered(), "后添加的覆盖层在上层");
  top->set_visible(false);
  root.send_mouse_event(MouseEventType::Move, 26, 26);
  require(!top->hovered() && overlay->hovered(), "隐藏的覆盖层不参与命中");

  // 移除后覆盖层立即脱离宿主，对象由任务队列销毁
  host.remove_overlay(overlay);
  host.remove_overlay(overlay);
  require(host.overlays().size() == 1, "移除后宿主不再持有这个覆盖层，重复移除不做任何事");
  require(overlay->attached_window() == nullptr, "移除后覆盖层立即脱离宿主");
  require(yuri::ui::dispatcher.process_pending(), "移除的覆盖层由任务队列销毁");

  root.send_mouse_event(MouseEventType::LeftPressed, 150, 80);
  root.send_mouse_event(MouseEventType::LeftReleased, 150, 80);
  require(clicks == 0 && !button->is_hovered(), "入口上没有被覆盖的控件时不命中任何控件");
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 1, "覆盖层移除后按钮恢复点击");
}

/** 验证输入入口可以是有父节点的普通控件，分发不依赖根节点或窗口身份。 */
void test_input_entry_with_parent() {
  std::vector<Event> events;
  Probe outer("outer", events);
  outer.set_geometry(0, 0, 300, 300);
  auto *const host = new InputHost("host", events, &outer);
  host->set_geometry(20, 20, 100, 100);
  auto *const child = new Probe("child", events, host);
  child->set_geometry(10, 10, 50, 50);

  require(host->root_widget() == &outer, "input host must remain attached to its parent");
  host->send_mouse_event(MouseEventType::LeftPressed, 15, 15);
  require(host->hovered() && child->hovered(), "a subtree entry must establish its hover path");
  require(!outer.hovered(), "subtree input must not implicitly dispatch to its parent");
  require(event_count(events, "child", "left_pressed") == 1, "subtree entry must reach the child");
  require(
    events.at(2).position == yuri::graphics::Point::make(5, 5),
    "subtree press must use local coordinates"
  );
  host->send_mouse_event(MouseEventType::LeftReleased, 110, 110);
  require(!host->hovered() && !child->hovered(), "subtree exit must clear its hover path");
  require(event_count(events, "child", "left_released") == 1, "subtree capture receives release");
}

/** 验证显式 enter / leave 与 move 的区别，重复进入、离开不会重复回调。 */
void test_hover_lifecycle() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 20, 50, 50);

  root.send_mouse_event(MouseEventType::Enter, 15, 25);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(15, 25) },
      { "child", "enter", yuri::graphics::Point::make(5, 5) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::Enter, 16, 26);
  require_events(events, {});
  root.send_mouse_event(MouseEventType::Move, 17, 28);
  require_events(
    events,
    {
      { "child", "move", yuri::graphics::Point::make(7, 8) },
      { "root", "move", yuri::graphics::Point::make(17, 28) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::Leave, -2, 30);
  require_events(
    events,
    {
      { "child", "leave", yuri::graphics::Point::make(-12, 10) },
      { "root", "leave", yuri::graphics::Point::make(-2, 30) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::Leave, -3, 30);
  require_events(events, {});
  root.send_mouse_event(MouseEventType::Enter, 15, 25);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(15, 25) },
      { "child", "enter", yuri::graphics::Point::make(5, 5) },
    }
  );
}

/** 验证切换兄弟分支时先从叶子离开旧路径，再进入新路径，公共祖先不离开。 */
void test_nested_branch_transition() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(0, 0, 100, 100);
  auto *const leaf = new Probe("leaf", events, panel);
  leaf->set_geometry(10, 10, 50, 50);
  auto *const sibling = new Probe("sibling", events, &root);
  sibling->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::Enter, 20, 20);
  events.clear();

  root.send_mouse_event(MouseEventType::Move, 120, 20);
  require_events(
    events,
    {
      { "leaf", "leave", yuri::graphics::Point::make(110, 10) },
      { "panel", "leave", yuri::graphics::Point::make(120, 20) },
      { "sibling", "enter", yuri::graphics::Point::make(20, 20) },
      { "sibling", "move", yuri::graphics::Point::make(20, 20) },
      { "root", "move", yuri::graphics::Point::make(120, 20) },
    }
  );
  require(root.hovered() && sibling->hovered(), "新路径及公共祖先保持 hover");
  require(!panel->hovered() && !leaf->hovered(), "旧路径所有后代退出 hover");
}

/** 验证命中矩形左闭右开、上闭下开，小数坐标、外边距及零尺寸控件。 */
void test_hit_boundaries() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 20, 30, 40);
  child->set_margin(8);
  const std::array points {
    yuri::graphics::Point::make(10, 20),    yuri::graphics::Point::make(39.75f, 59.75f),
    yuri::graphics::Point::make(40, 30),    yuri::graphics::Point::make(20, 60),
    yuri::graphics::Point::make(9.75f, 30), yuri::graphics::Point::make(20, 19.75f),
  };
  for (std::size_t index = 0; index < points.size(); ++index) {
    const auto point = points[index];
    events.clear();
    root.send_mouse_event(MouseEventType::Wheel, point.x, point.y, 0.25f, -0.5f);
    const bool expected = index < 2;
    require(child->hovered() == expected, std::format("边界采样 #{} 的 hover 正确", index));
    require(
      event_count(events, "child", "wheel") == (expected ? 1 : 0), "外边距和右下边界不扩大命中范围"
    );
  }
  child->set_geometry(10, 20, 0, 40);
  events.clear();
  root.send_mouse_event(MouseEventType::Move, 10, 20);
  require(!child->hovered() && event_count(events, "child", "move") == 0, "零宽控件不能命中");
  child->set_geometry(10, 20, 30, 0);
  root.send_mouse_event(MouseEventType::Move, 10, 20);
  require(!child->hovered(), "零高控件不能命中");
}

/** 验证隐藏的父分支阻止所有后代接收输入，重新显示后可通过滚轮恢复 hover。 */
void test_hidden_branch_and_host() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, panel);
  child->set_geometry(0, 0, 100, 100);
  root.send_mouse_event(MouseEventType::Enter, 20, 20);
  panel->set_visible(false);
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 1, -1);
  require_events(
    events,
    {
      { "child", "leave", yuri::graphics::Point::make(20, 20) },
      { "panel", "leave", yuri::graphics::Point::make(20, 20) },
      { "root", "wheel", yuri::graphics::Point::make(1, -1) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightReleased, 20, 20);
  require(
    std::ranges::all_of(
      events,
      [](const Event &event) {
        return event.name == "root";
      }
    ),
    "隐藏父分支的后代不能收到任意按键事件"
  );
  panel->set_visible(true);
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, 1);
  require_events(
    events,
    {
      { "panel", "enter", yuri::graphics::Point::make(20, 20) },
      { "child", "enter", yuri::graphics::Point::make(20, 20) },
      { "child", "wheel", yuri::graphics::Point::make(0, 1) },
      { "panel", "wheel", yuri::graphics::Point::make(0, 1) },
      { "root", "wheel", yuri::graphics::Point::make(0, 1) },
    }
  );
  root.set_visible(false);
  events.clear();
  for (const auto type :
       { MouseEventType::Enter,
         MouseEventType::Move,
         MouseEventType::LeftPressed,
         MouseEventType::LeftReleased,
         MouseEventType::RightPressed,
         MouseEventType::RightReleased,
         MouseEventType::Wheel }) {
    root.send_mouse_event(type, 20, 20, 1, 1);
  }
  require_events(events, {});
}

/** 验证鼠标静止时几何位置和绘制层级变化会在下一次输入前重新命中。 */
void test_geometry_and_stacking_changes() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const first = new Probe("first", events, &root);
  first->set_geometry(0, 0, 100, 100);
  auto *const second = new Probe("second", events, &root);
  second->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::Enter, 20, 20);
  first->move(100, 0);
  second->move(0, 0);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  require(!first->hovered() && second->hovered(), "几何变化后按下应切换 hover");
  require(event_count(events, "second", "right_pressed") == 1, "按下发送到移动后的控件");
  root.send_mouse_event(MouseEventType::RightReleased, 20, 20);
  first->move(0, 0);
  std::ranges::reverse(root.children());
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  require(first->hovered() && !second->hovered(), "绘制顺序变化后更新唯一 hover 目标");
  require(
    event_count(events, "first", "wheel") == 1 && event_count(events, "second", "wheel") == 0,
    "滚轮采用最新绘制层级"
  );
}

/** 验证左右键均支持无 move 按下、忽略重复按下、窗口外松开及忽略重复松开。 */
void test_button_lifecycles() {
  for (const bool right : { false, true }) {
    std::vector<Event> events;
    InputHost root("root", events);
    root.set_geometry(0, 0, 100, 100);
    auto *const child = new Probe("child", events, &root);
    child->set_geometry(10, 20, 50, 50);
    const auto press = right ? MouseEventType::RightPressed : MouseEventType::LeftPressed;
    const auto release = right ? MouseEventType::RightReleased : MouseEventType::LeftReleased;
    const std::string press_name(input_name(press));
    const std::string release_name(input_name(release));
    root.send_mouse_event(press, 15, 25);
    require_events(
      events,
      {
        { "root", "enter", yuri::graphics::Point::make(15, 25) },
        { "child", "enter", yuri::graphics::Point::make(5, 5) },
        { "child", press_name, yuri::graphics::Point::make(5, 5) },
        { "root", press_name, yuri::graphics::Point::make(15, 25) },
      }
    );
    require(child->pressed() == !right, "右键不会设置左键 pressed 状态");
    events.clear();
    root.send_mouse_event(press, 16, 26);
    require_events(events, {});
    root.send_mouse_event(release, -5, 120);
    require_events(
      events,
      {
        { "child", "leave", yuri::graphics::Point::make(-15, 100) },
        { "root", "leave", yuri::graphics::Point::make(-5, 120) },
        { "child", release_name, yuri::graphics::Point::make(-15, 100) },
        { "root", release_name, yuri::graphics::Point::make(-5, 120) },
      }
    );
    require(!child->pressed() && !root.pressed(), "松开后整条捕获链没有左键按下残留");
    events.clear();
    root.send_mouse_event(release, -5, 120);
    require_events(events, {});
  }
}

/** 验证同一目标同时被左右键捕获时只收到一次 move，两种松开顺序均保持独立。 */
void test_shared_capture_release_orders() {
  for (const bool right_first : { false, true }) {
    std::vector<Event> events;
    InputHost root("root", events);
    root.set_geometry(0, 0, 100, 100);
    auto *const child = new Probe("child", events, &root);
    child->set_geometry(0, 0, 100, 100);
    root.send_mouse_event(MouseEventType::LeftPressed, 10, 10);
    root.send_mouse_event(MouseEventType::RightPressed, 10, 10);
    events.clear();
    root.send_mouse_event(MouseEventType::Move, 20, 20);
    require_events(
      events,
      {
        { "child", "move", yuri::graphics::Point::make(20, 20) },
        { "root", "move", yuri::graphics::Point::make(20, 20) },
      }
    );
    const auto first = right_first ? MouseEventType::RightReleased : MouseEventType::LeftReleased;
    const auto second = right_first ? MouseEventType::LeftReleased : MouseEventType::RightReleased;
    root.send_mouse_event(first, 110, 110);
    require(child->pressed() == right_first, "先松开右键不影响仍然按下的左键");
    events.clear();
    root.send_mouse_event(MouseEventType::Move, 120, 120);
    require_events(
      events,
      {
        { "child", "move", yuri::graphics::Point::make(120, 120) },
        { "root", "move", yuri::graphics::Point::make(120, 120) },
      }
    );
    root.send_mouse_event(second, 120, 120);
    events.clear();
    // 两个按键都松开后捕获结束，入口范围之外不再有控件收到移动
    root.send_mouse_event(MouseEventType::Move, 130, 130);
    require_events(events, {});
  }
}

/** 验证显式离开窗口清除 hover 但保留捕获，重新进入不会重复按下。 */
void test_window_leave_preserves_capture() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  root.send_mouse_event(MouseEventType::Leave, -10, 20);
  require(child->pressed() && !child->hovered(), "窗口 leave 不取消已建立的按下记录");
  events.clear();
  root.send_mouse_event(MouseEventType::Move, -20, 20);
  require_events(
    events,
    {
      { "child", "move", yuri::graphics::Point::make(-30, 10) },
      { "root", "move", yuri::graphics::Point::make(-20, 20) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::Enter, 20, 20);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 20) },
      { "child", "enter", yuri::graphics::Point::make(10, 10) },
    }
  );
  root.send_mouse_event(MouseEventType::RightReleased, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(!child->pressed() && child->hovered(), "重新进入并松开后仅保留 hover");
}

/** 验证按下分支隐藏后停止接收 move，但仍能收到配对的左右键松开。 */
void test_hidden_capture_release() {
  for (const bool right : { false, true }) {
    std::vector<Event> events;
    InputHost root("root", events);
    root.set_geometry(0, 0, 200, 100);
    auto *const panel = new Probe("panel", events, &root);
    panel->set_geometry(10, 10, 80, 80);
    auto *const leaf = new Probe("leaf", events, panel);
    leaf->set_geometry(5, 5, 50, 50);
    const auto press = right ? MouseEventType::RightPressed : MouseEventType::LeftPressed;
    const auto release = right ? MouseEventType::RightReleased : MouseEventType::LeftReleased;
    root.send_mouse_event(press, 20, 20);
    panel->set_visible(false);
    events.clear();
    root.send_mouse_event(MouseEventType::Move, 120, 20);
    require(
      event_count(events, "panel", "move") == 0 && event_count(events, "leaf", "move") == 0,
      "隐藏的捕获分支不接收移动"
    );
    require(!panel->hovered() && !leaf->hovered(), "隐藏分支的全部 hover 被清理");
    events.clear();
    root.send_mouse_event(release, 120, 20);
    const std::string release_name(input_name(release));
    require_events(
      events,
      {
        { "leaf", release_name, yuri::graphics::Point::make(105, 5) },
        { "panel", release_name, yuri::graphics::Point::make(110, 10) },
        { "root", release_name, yuri::graphics::Point::make(120, 20) },
      }
    );
    require(!leaf->pressed() && !panel->pressed(), "隐藏目标的按下状态完成清理");
  }
}

/** 验证捕获分支在按下后移动、内容滚动时，松开使用当前几何转换后的坐标。 */
void test_capture_coordinate_changes() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const viewport = new Probe("viewport", events, &root);
  viewport->set_geometry(10, 10, 80, 80);
  auto *const child = new Probe("child", events, viewport);
  child->set_geometry(0, 0, 80, 80);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  viewport->move(20, 30);
  child->set_y(-100);
  events.clear();
  root.send_mouse_event(MouseEventType::LeftReleased, 150, 160);
  require_events(
    events,
    {
      { "child", "leave", yuri::graphics::Point::make(130, 230) },
      { "viewport", "leave", yuri::graphics::Point::make(130, 130) },
      { "child", "left_released", yuri::graphics::Point::make(130, 230) },
      { "viewport", "left_released", yuri::graphics::Point::make(130, 130) },
      { "root", "left_released", yuri::graphics::Point::make(150, 160) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::RightReleased, 150, 160);
  require_events(
    events,
    {
      { "child", "right_released", yuri::graphics::Point::make(130, 230) },
      { "viewport", "right_released", yuri::graphics::Point::make(130, 130) },
      { "root", "right_released", yuri::graphics::Point::make(150, 160) },
    }
  );
}

/** 验证销毁整段捕获子树后，剩余控件可接收新输入且旧分支不会被再次访问。 */
void test_destroyed_capture_subtree() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(0, 0, 100, 100);
  auto *const leaf = new Probe("leaf", events, panel);
  leaf->set_geometry(0, 0, 100, 100);
  auto *const sibling = new Probe("sibling", events, &root);
  sibling->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  delete panel;
  events.clear();
  root.send_mouse_event(MouseEventType::Move, 120, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 120, 20);
  root.send_mouse_event(MouseEventType::RightReleased, 120, 20);
  require(
    std::ranges::none_of(
      events,
      [](const Event &event) {
        return event.name == "panel" || event.name == "leaf";
      }
    ),
    "销毁子树不会留下 hover 或左右键捕获指针"
  );
  require(
    event_count(events, "sibling", "left_released") == 0
      && event_count(events, "sibling", "right_released") == 0,
    "旧捕获的松开不会转交给新目标"
  );
  root.send_mouse_event(MouseEventType::LeftPressed, 120, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 120, 20);
  require(event_count(events, "sibling", "left_released") == 1, "剩余子树仍可完成新点击");
}

/** 验证纯水平、纯垂直、双轴、小数及零滚动量原样传递，并完整核对回调顺序。 */
void test_wheel_deltas_and_order() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(10, 20, 100, 100);
  auto *const leaf = new Probe("leaf", events, panel);
  leaf->set_geometry(5, 6, 50, 50);
  const std::array deltas {
    yuri::graphics::Point::make(1, 0),          yuri::graphics::Point::make(-2, 0),
    yuri::graphics::Point::make(0, 1),          yuri::graphics::Point::make(0, -3),
    yuri::graphics::Point::make(0.25f, -0.75f), yuri::graphics::Point::make(0, 0),
  };
  root.send_mouse_event(MouseEventType::Enter, 18, 30);
  for (const auto delta : deltas) {
    events.clear();
    root.send_mouse_event(MouseEventType::Wheel, 18, 30, delta.x, delta.y);
    require_events(
      events,
      {
        { "leaf", "wheel", delta },
        { "panel", "wheel", delta },
        { "root", "wheel", delta },
      }
    );
    require(!root.pressed() && !panel->pressed() && !leaf->pressed(), "滚轮不修改按下状态");
  }
}

/** 验证左右键捕获期间，滚轮仍发往实际 hover 分支，且不取消任何按键捕获。 */
void test_wheel_during_capture() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const captured = new Probe("captured", events, &root);
  captured->set_geometry(0, 0, 100, 100);
  auto *const hovered = new Probe("hovered", events, &root);
  hovered->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 120, 20, 0.5f, -2);
  require_events(
    events,
    {
      { "captured", "leave", yuri::graphics::Point::make(120, 20) },
      { "hovered", "enter", yuri::graphics::Point::make(20, 20) },
      { "hovered", "wheel", yuri::graphics::Point::make(0.5f, -2) },
      { "root", "wheel", yuri::graphics::Point::make(0.5f, -2) },
    }
  );
  require(captured->pressed() && !hovered->pressed(), "滚轮不会转移左键按下状态");
  events.clear();
  root.send_mouse_event(MouseEventType::LeftReleased, 120, 20);
  root.send_mouse_event(MouseEventType::RightReleased, 120, 20);
  require(
    event_count(events, "captured", "left_released") == 1
      && event_count(events, "captured", "right_released") == 1,
    "滚轮后左右键仍松开到原捕获目标"
  );
  require(
    event_count(events, "hovered", "left_released") == 0
      && event_count(events, "hovered", "right_released") == 0,
    "滚轮目标不接收未配对的松开"
  );
}

/** 验证空白区域只有祖先处理滚轮，移出入口后只清理 hover，滚轮不会越界派发。 */
void test_wheel_gaps_and_outside() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 30, 30);
  root.send_mouse_event(MouseEventType::Enter, 20, 20);
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 60, 60, -1, 2);
  require_events(
    events,
    {
      { "child", "leave", yuri::graphics::Point::make(50, 50) },
      { "root", "wheel", yuri::graphics::Point::make(-1, 2) },
    }
  );
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, 100, 60, 1, -1);
  require_events(events, { { "root", "leave", yuri::graphics::Point::make(100, 60) } });
  events.clear();
  root.send_mouse_event(MouseEventType::Wheel, -1, 60, 1, -1);
  require_events(events, {});
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 1, -1);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 20) },
      { "child", "enter", yuri::graphics::Point::make(10, 10) },
      { "child", "wheel", yuri::graphics::Point::make(1, -1) },
      { "root", "wheel", yuri::graphics::Point::make(1, -1) },
    }
  );
}

/** 验证多层内容偏移仅作用于命中坐标，不会叠加到水平或垂直滚动量。 */
void test_nested_content_wheel() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 300);
  auto *const outer = new Probe("outer", events, &root);
  outer->set_geometry(10, 20, 120, 100);
  auto *const inner = new Probe("inner", events, outer);
  inner->set_geometry(5, 10, 80, 60);
  auto *const leaf = new Probe("leaf", events, inner);
  leaf->set_geometry(2, 5, 60, 40);
  root.send_mouse_event(MouseEventType::Wheel, 20, 40, -0.25f, 0.75f);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 40) },
      { "outer", "enter", yuri::graphics::Point::make(10, 20) },
      { "inner", "enter", yuri::graphics::Point::make(5, 10) },
      { "leaf", "enter", yuri::graphics::Point::make(3, 5) },
      { "leaf", "wheel", yuri::graphics::Point::make(-0.25f, 0.75f) },
      { "inner", "wheel", yuri::graphics::Point::make(-0.25f, 0.75f) },
      { "outer", "wheel", yuri::graphics::Point::make(-0.25f, 0.75f) },
      { "root", "wheel", yuri::graphics::Point::make(-0.25f, 0.75f) },
    }
  );
}

/** 验证真实滚动区域的方向、小数滚动、上下限、水平滚轮及连续滚动目标累积。 */
void test_scroll_area_wheel_limits() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const area = new ScrollArea(&root);
  area->set_geometry(10, 10, 100, 100);
  auto *const content = new Probe("content", events, area);
  content->set_min_size(100, 300);
  content->set_max_size(100, 300);
  area->layout_children();
  require_near(area->max_scroll(), 200, "最大滚动范围");
  std::vector<float> offsets;
  auto on_scroll = [&](const float offset) {
    offsets.push_back(offset);
    yuri::debug("  [滚动位置变化] {}", offset);
  };
  const Connection on_scroll_conn = area->scroll_changed.connect(on_scroll);
  const std::array deltas { -1.f, 0.5f, -0.25f, -20.f, 30.f, -0.5f };
  const std::array expected { 40.f, 20.f, 30.f, 200.f, 0.f, 20.f };
  for (std::size_t index = 0; index < deltas.size(); ++index) {
    root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, deltas[index]);
    animation.finish();
    require_near(area->scroll_offset(), expected[index], "垂直滚动方向和边界");
    require(!offsets.empty(), "滚动位置变化应发送信号");
    require_near(offsets.back(), expected[index], "滚动信号携带实际位置");
  }
  const auto signal_count = offsets.size();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 3.5f, 0);
  animation.finish();
  require_near(area->scroll_offset(), 20, "纯水平滚轮不改变垂直位置");
  require(offsets.size() == signal_count, "无位置变化时不重复发送滚动信号");
  for (int index = 0; index < 3; ++index) {
    root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  }
  animation.finish();
  require_near(area->scroll_offset(), 140, "动画完成前的连续滚轮累积到目标位置");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 1, -100);
  animation.finish();
  require_near(area->scroll_offset(), 200, "双轴滚轮按垂直量滚动并限制下界");
  const auto at_bottom = offsets.size();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -100);
  animation.finish();
  require(offsets.size() == at_bottom, "已到底部时继续向下不产生位置变化");
}

/** 验证滚轮滚动逐帧平滑过渡到目标，中途反向不跳变，拖动滑块会终止进行中的动画。 */
void test_scroll_area_wheel_animation() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const area = new ScrollArea(&root);
  area->set_geometry(10, 10, 100, 100);
  auto *const content = new Probe("content", events, area);
  content->set_min_size(100, 300);
  content->set_max_size(100, 300);
  area->layout_children();
  constexpr std::uint64_t kFrameMs = 16; // 模拟的逐帧间隔
  constexpr int kFinishFrames = 20;      // 足以完成滚轮动画的帧数

  // 滚动一档后经过一帧，位置位于起点和目标之间，而不是直接到达目标
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  animation.advance(kFrameMs);
  const auto first = area->scroll_offset();
  require(first > 0 && first < 40, "滚轮后的首帧位置应位于起点和目标之间");

  // 动画进行中按下滑块，之后滚动位置不再被动画改写
  root.send_mouse_event(MouseEventType::LeftPressed, 104, 20);
  animation.advance(kFrameMs);
  animation.finish();
  require(area->scroll_offset() == first, "拖动滑块应终止进行中的滚轮动画");
  root.send_mouse_event(MouseEventType::LeftReleased, 250, 250);

  // 再次滚动一档，逐帧推进时位置单调增加并停在目标位置
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  auto previous = first;
  for (int frame = 0; frame < kFinishFrames; ++frame) {
    animation.advance(kFrameMs);
    const auto offset = area->scroll_offset();
    require(offset >= previous, "滚动动画过程中位置不应回退");
    previous = offset;
  }
  require_near(previous, first + 40, "动画结束后到达目标位置");

  // 动画进行中反向滚动一档，从当前位置平滑返回
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  animation.advance(kFrameMs * 2);
  const auto before = area->scroll_offset();
  require(before > previous && before < previous + 40, "反向前滚轮动画应仍在进行中");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, 1);
  animation.advance(kFrameMs);
  const auto reversed = area->scroll_offset();
  require(reversed < before && reversed > previous, "反向滚动应从当前位置平滑返回");
  animation.finish();
  require_near(area->scroll_offset(), previous, "反向滚动结束后回到上一档位置");
}

/** 验证内容未溢出时滚轮仍传递给内容，但不会产生滚动或动画位置变化。 */
void test_scroll_area_without_overflow() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const area = new ScrollArea(&root);
  area->set_geometry(0, 0, 100, 100);
  auto *const content = new Probe("content", events, area);
  content->set_min_size(100, 50);
  content->set_max_size(100, 50);
  area->layout_children();
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, -0.5f, -100);
  animation.finish();
  require_near(area->max_scroll(), 0, "未溢出时最大滚动范围为零");
  require_near(area->scroll_offset(), 0, "未溢出时滚动位置保持零");
  require(event_count(events, "content", "wheel") == 1, "未溢出时内容仍收到滚轮");
  require(
    events.back().position == yuri::graphics::Point::make(-0.5f, -100), "内容收到原始双轴滚动量"
  );
}

/** 验证按钮移出取消、移回点击、未配对松开及禁用状态下的实际点击信号。 */
void test_button_click_lifecycle() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const button = new Button("Test", &root);
  button->set_geometry(10, 10, 100, 50);
  int clicks = 0;
  auto on_click = [&] {
    ++clicks;
    yuri::debug("  [点击信号] 累计 {} 次", clicks);
  };
  const Connection on_click_conn = button->clicked.connect(on_click);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 0, "没有按下时松开不会点击");
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 150, 20);
  require(clicks == 0, "移出按钮后松开取消点击");
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::Move, 150, 20);
  root.send_mouse_event(MouseEventType::Move, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 1, "按下后移出再移回仍可完成一次点击");
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 1, "重复松开不重复点击");
  root.send_mouse_event(MouseEventType::RightPressed, 20, 20);
  root.send_mouse_event(MouseEventType::RightReleased, 20, 20);
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 1, -1);
  require(clicks == 1, "右键和滚轮不会触发左键点击信号");
  button->set_enabled(false);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 1, "禁用按钮不会触发点击信号");
  button->set_enabled(true);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  button->set_enabled(false);
  button->set_enabled(true);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 2, "松开时已重新启用且仍悬停，按当前状态触发点击");
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require(clicks == 3, "重新启用后下一次按下和松开仍可点击");
}

/** 验证导航按钮绑定、页面布局、可见性和分隔拖拽。 */
void test_navigation_view() {
  std::vector<Event> events;
  // 导航控件会读取所属窗口，InputHost 自带的宿主已经提供了它
  InputHost root("root", events);
  root.set_geometry(0, 0, 360, 220);
  auto *const navigation = new NavigationView(&root);
  navigation->set_min_left_width(100.0f);
  navigation->set_max_left_width(180.0f);
  navigation->set_split_position(140.0f);
  navigation->set_handle_visible(false);
  navigation->set_geometry(0, 0, 360, 220);

  auto &pages = navigation->pages();
  auto *const first = new Probe("first", events, &pages);
  auto *const second = new Probe("second", events, &pages);
  auto *const first_button = new Button("First", &navigation->navigation());
  auto *const second_button = new Button("Second", &navigation->navigation());
  first_button->set_geometry(0, 0, 140, 32);
  second_button->set_geometry(0, 32, 140, 32);
  require(!first->visible() && !second->visible(), "未选中的页面默认隐藏");
  require(navigation->add_page("first", *first, *first_button), "绑定第一个页面");
  require(navigation->add_page("second", *second, *second_button), "绑定第二个页面");
  require(!pages.add_page("duplicate", *first), "同一页面只注册一次");

  std::vector<std::string> selections;
  auto on_page_changed = [&](const std::string_view id) {
    selections.emplace_back(id);
  };
  const Connection page_changed_conn = pages.page_changed.connect(on_page_changed);
  require(pages.show_page("first", false), "初始页面可直接显示");
  root.update_layout();
  require_near(pages.x(), 140, "布局采用设置的初始侧栏宽度");
  require_near(first->width(), 220, "当前页面使用内容面板的宽度");
  require_near(first->height(), 220, "当前页面使用内容面板的高度");

  root.send_mouse_event(MouseEventType::LeftPressed, 130, 48);
  root.send_mouse_event(MouseEventType::LeftReleased, 155, 48);
  require(pages.current_page() == "first", "拖出导航按钮后松开不会切换页面");
  root.send_mouse_event(MouseEventType::LeftPressed, 130, 48);
  root.send_mouse_event(MouseEventType::Move, 160, 48);
  require_near(navigation->split_position(), 140, "普通面板按下后移过分隔条不会调整侧栏宽度");
  root.send_mouse_event(MouseEventType::Move, 130, 48);
  root.send_mouse_event(MouseEventType::LeftReleased, 130, 48);
  require(pages.current_page() == "second", "导航按钮切换到关联页面");
  require(!first->visible() && second->visible(), "切换后仅当前页面可见");
  require(!pages.show_page("missing"), "未知页面不改变选中状态");

  root.send_mouse_event(MouseEventType::LeftPressed, 139, 16);
  root.send_mouse_event(MouseEventType::LeftReleased, 139, 16);
  require(selections == std::vector<std::string> { "first", "second" }, "分隔条优先捕获左键");
  root.send_mouse_event(MouseEventType::LeftPressed, 140, 20);
  root.send_mouse_event(MouseEventType::Move, 195, 20);
  root.update_layout();
  require_near(pages.x(), 180, "拖拽分隔条时遵循最大侧栏宽度");
  require_near(second->width(), 180, "页面随分隔条调整宽度");
  root.send_mouse_event(MouseEventType::LeftReleased, 195, 20);

  root.send_mouse_event(MouseEventType::LeftPressed, 180, 20);
  root.send_mouse_event(MouseEventType::Move, -20, 20);
  root.update_layout();
  require_near(pages.x(), 100, "拖出窗口后仍保持分隔条捕获并遵循最小侧栏宽度");
  root.send_mouse_event(MouseEventType::LeftReleased, -20, 20);
  root.send_mouse_event(MouseEventType::Move, 160, 20);
  require_near(navigation->split_position(), 100, "窗口外松开后停止调整侧栏宽度");
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 16);
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 16);
  require(pages.current_page() == "first", "分隔拖拽结束后导航按钮仍可正常点击");
}

/** 验证滚动列表中的条目随视口拉伸，并保留外边距。 */
void test_scroll_area_stretch_width() {
  ScrollArea area;
  auto *const row = new Widget(&area);
  row->set_preferred_height(68.0f);
  row->set_margin(yuri::ui::layout::Insets(8.0f, 0.0f, 12.0f, 0.0f));
  area.resize(200.0f, 80.0f);
  area.update_layout();
  require_near(row->x(), 8.0f, "列表条目保留左侧外边距");
  require_near(row->width(), 180.0f, "列表条目按视口扣除外边距后的宽度拉伸");
  area.resize(140.0f, 80.0f);
  area.update_layout();
  require_near(row->width(), 120.0f, "视口缩小时同步调整条目宽度");
  require_near(row->height(), 68.0f, "列表条目保留期望高度");
}

/** 验证内边距和间距参与测量，滚动条槽仅在内容溢出时占宽。 */
void test_scroll_area_padding_and_spacing() {
  using yuri::ui::layout::Insets;
  ScrollArea area;
  area.resize(120.0f, 100.0f);
  auto *const first = new Widget(&area);
  first->set_preferred_size(50.0f, 38.0f);
  first->set_margin(Insets(2.0f, 3.0f, 4.0f, 5.0f));
  auto *const hidden = new Widget(&area);
  hidden->set_preferred_height(500.0f);
  hidden->set_visible(false);
  auto *const second = new Widget(&area);
  second->set_preferred_size(70.0f, 45.0f);

  area.update_layout();
  require_near(area.desired_size().height, 91.0f, "默认没有内边距和间距");
  require_near(first->width(), 114.0f, "未溢出时不预留滚动条槽");
  area.set_padding(Insets(6.0f, 8.0f, 10.0f, 12.0f));
  area.set_spacing(7.0f);
  area.update_layout();

  require_near(area.desired_size().width, 86.0f, "期望宽度包含内边距但不包含滚动条槽");
  require_near(area.desired_size().height, 118.0f, "上下内边距和可见条目间距参与测量");
  require_near(first->x(), 2.0f, "第一项在内容层内保留左侧外边距");
  require_near(first->y(), 3.0f, "第一项在内容层内保留顶部外边距");
  require_near(first->width(), 86.0f, "条目宽度扣除内外边距和滚动条槽");
  require_near(second->y(), 53.0f, "跳过隐藏项，只在可见条目之间加一次间距");
  require_near(area.max_scroll(), 18.0f, "滚动范围包含底部内边距");

  area.resize(120.0f, 118.0f);
  area.update_layout();
  require_near(area.max_scroll(), 0.0f, "视口恰好容纳内容时不需要滚动");
  require_near(first->width(), 98.0f, "滚动条消失后恢复条目的可用宽度");
}

/** 验证内边距、滚动条槽和滚动中的鼠标捕获。 */
void test_scroll_area_scrollbar_gutter() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 160, 140);
  auto *const area = new ScrollArea(&root);
  area->set_geometry(10, 10, 100, 80);
  area->set_padding(yuri::ui::layout::Insets(4.0f, 6.0f, 3.0f, 8.0f));
  auto *const row = new Probe("row", events, area);
  row->set_fixed_size(140.0f, 160.0f);
  auto *const background = new Border(row);
  background->set_geometry(0, 0, 140, 160);
  background->set_background(yuri::graphics::from_argb(255, 0, 255, 0));
  root.update_layout();

  constexpr std::uint32_t kSurfaceW = 160;
  constexpr std::uint32_t kSurfaceH = 140;
  auto target =
    yuri::graphics::rhi::default_device().create_offscreen_target(kSurfaceW, kSurfaceH, 1);
  auto *const canvas = target->begin_frame();
  canvas->clear(yuri::graphics::colors::white);
  area->render(canvas);
  target->submit(false);

  std::vector<std::uint32_t> pixels(kSurfaceW * kSurfaceH);
  const auto stride = kSurfaceW * sizeof(std::uint32_t);
  require(target->readback_bgra(pixels.data(), stride), "读取滚动区域像素");
  const auto row_start = 30 * kSurfaceW;
  require(pixels[row_start + 12] == 0xffffffff, "左侧内边距没有被条目绘制覆盖");
  require(pixels[12 * kSurfaceW + 20] == 0xffffffff, "顶部内边距没有被条目绘制覆盖");
  require(pixels[row_start + 94] == 0xff00ff00, "超宽条目在内容视口内正常绘制");
  require(pixels[row_start + 100] == 0xffffffff, "滚动条左侧间隔没有被条目绘制覆盖");
  const auto thumb = pixels[row_start + 104];
  require(
    thumb != 0xffffffff && (thumb & 0x00ffff) == ((thumb >> 8) & 0x00ffff),
    "滑块绘制在空白槽里，而不是叠在彩色条目上"
  );

  root.send_mouse_event(MouseEventType::LeftPressed, 100, 30);
  root.send_mouse_event(MouseEventType::LeftReleased, 100, 30);
  require(event_count(events, "row", "enter") == 0, "槽内鼠标不命中超出视口的条目");
  require(event_count(events, "row", "left_pressed") == 0, "槽内点击不转发给条目");
  root.send_mouse_event(MouseEventType::LeftPressed, 94, 30);
  require(event_count(events, "row", "left_pressed") == 1, "内容视口内的条目仍可点击");
  root.send_mouse_event(MouseEventType::Wheel, 94, 30, 0, -1);
  animation.finish();
  require_near(area->scroll_offset(), 40.0f, "按住条目时仍能滚动");
  root.send_mouse_event(MouseEventType::LeftReleased, 100, 30);
  const auto release = std::ranges::find_if(events, [](const Event &event) {
    return event.name == "row" && event.type == "left_released";
  });
  require(
    release != events.end() && release->position == yuri::graphics::Point::make(86.0f, 54.0f),
    "在槽内松开时，原捕获条目收到按当前滚动位置换算的坐标"
  );
}

/** 验证顶部对齐的布局按尺寸约束排列，即使无需分配多余空间。 */
void test_vbox_constrained_desired_height() {
  using namespace yuri::ui::layout;
  Widget container;
  container.resize(200.0f, 200.0f);
  container.set_layout(new VBoxLayout(VerticalAlignment::Top));
  auto *const profile = new Widget(&container);
  profile->set_min_height(54.0f);
  auto *const button = new Widget(&container);
  button->set_preferred_size(100.0f, 70.0f);
  button->set_max_height(50.0f);

  container.update_layout();
  require_near(profile->height(), 54.0f, "没有固有内容的资料卡仍占用最小高度");
  require_near(button->y(), 54.0f, "第二个控件排在资料卡之后");
  require_near(button->height(), 50.0f, "显式期望高度仍遵循最大高度约束");
}

/** 验证长滚动内容优先让出高度，直到触及视口的最小高度。 */
void test_vbox_stretch_yields_height() {
  using namespace yuri::ui::layout;
  Widget container;
  auto *const layout = new VBoxLayout();
  layout->set_spacing(5.0f);
  container.set_layout(layout);
  auto *const title = new Widget(&container);
  title->set_vertical_alignment(VerticalAlignment::Top);
  title->set_preferred_height(20.0f);
  auto *const subtitle = new Widget(&container);
  subtitle->set_vertical_alignment(VerticalAlignment::Top);
  subtitle->set_preferred_height(30.0f);
  auto *const list = new ScrollArea(&container);
  list->set_margin(Insets(0.0f, 2.0f, 0.0f, 3.0f));
  auto *const row = new Widget(list);
  row->set_fixed_height(300.0f);

  container.resize(200.0f, 100.0f);
  container.update_layout();
  require_near(title->height(), 20.0f, "长滚动内容不压缩标题");
  require_near(subtitle->height(), 30.0f, "长滚动内容不压缩副标题");
  require_near(list->y(), 62.0f, "视口排在标题之后，保留间距和外边距");
  require_near(list->height(), 35.0f, "视口占用标题之后的剩余高度");
  require_near(list->max_scroll(), 265.0f, "超出视口的内容仍可滚动");

  list->set_min_height(45.0f);
  container.update_layout();
  require_near(list->height(), 45.0f, "视口保留显式设置的最小高度");
  require_near(title->height(), 15.0f, "视口触及最小高度后才压缩标题");
  require_near(subtitle->height(), 25.0f, "标题与副标题均摊剩余的压缩量");
}

/** 验证堆叠布局同一时间只显示一个子控件，按位置或指针切换后其余子控件不参与命中。 */
void test_stack_layout_show() {
  using namespace yuri::ui::layout;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const stack = new Widget(&root);
  stack->set_geometry(0, 0, 200, 100);
  auto *const layout = new StackLayout();
  stack->set_layout(layout);
  auto *const first = new Probe("first", events, stack);
  auto *const second = new Probe("second", events, stack);
  auto *const third = new Probe("third", events, stack);
  third->set_margin(Insets(10.0f, 6.0f, 20.0f, 8.0f));
  third->set_min_size(150.0f, 70.0f);

  require(!layout->show(3), "位置越界时不切换子控件");
  require(!layout->show(*stack), "非直接子控件不切换子控件");
  require(
    layout->current_index() == 0 && layout->current_child() == first,
    "尚未布局时默认选中第一个子控件"
  );
  root.update_layout();
  require(first->visible() && !second->visible() && !third->visible(), "默认只显示第一个子控件");
  require_near(first->width(), 200.0f, "当前子控件默认拉伸填满容器宽度");
  require_near(first->height(), 100.0f, "当前子控件默认拉伸填满容器高度");

  require(layout->show(1), "按位置切换子控件");
  root.update_layout();
  require(
    !first->visible() && second->visible() && !third->visible(), "切换后仅新选中的子控件可见"
  );
  require(
    layout->current_index() == 1 && layout->current_child() == second,
    "切换后位置与当前子控件同步更新"
  );
  require(!layout->show(1), "重复显示同一位置返回 false");

  require(layout->show(*third), "按指针切换子控件");
  root.update_layout();
  require(third->visible() && !second->visible(), "按指针切换后仅目标子控件可见");
  require(layout->current_index() == 2, "按指针切换后位置跟随目标子控件");
  require_near(third->x(), 10.0f, "当前子控件保留左侧外边距");
  require_near(third->y(), 6.0f, "当前子控件保留顶部外边距");
  require_near(third->width(), 170.0f, "当前子控件拉伸到扣除左右外边距后的宽度");
  require_near(third->height(), 86.0f, "当前子控件拉伸到扣除上下外边距后的高度");

  require(!layout->show(3), "切换后位置越界仍不改变当前子控件");
  require(!layout->show(*stack), "容器自身不是子控件");
  root.update_layout();
  require(third->visible() && layout->current_index() == 2, "无效的切换不改变当前子控件");

  root.send_mouse_event(MouseEventType::LeftPressed, 100, 50);
  root.send_mouse_event(MouseEventType::LeftReleased, 100, 50);
  require(
    event_count(events, "first", "left_pressed") == 0
      && event_count(events, "second", "left_pressed") == 0,
    "未选中的子控件不接收点击"
  );
  require(event_count(events, "third", "left_pressed") == 1, "点击只到达当前子控件");

  third->set_preferred_size(50.0f, 40.0f);
  third->set_horizontal_alignment(HorizontalAlignment::Center);
  third->set_vertical_alignment(VerticalAlignment::Bottom);
  root.update_layout();
  require_near(third->x(), 20.0f, "居中的当前子控件在外边距内水平居中");
  require_near(third->y(), 22.0f, "底部对齐的当前子控件贴齐底部外边距");
  require_near(third->width(), 150.0f, "当前子控件的宽度仍受最小宽度约束");
  require_near(third->height(), 70.0f, "当前子控件的高度仍受最小高度约束");
}

/** 验证堆叠布局的期望尺寸取所有子控件占用尺寸的最大值，切换子控件后保持不变。 */
void test_stack_layout_measure() {
  using namespace yuri::ui::layout;
  Widget stack;
  auto *const layout = new StackLayout();
  stack.set_layout(layout);
  auto *const first = new Widget(&stack);
  first->set_preferred_size(120.0f, 50.0f);
  auto *const second = new Widget(&stack);
  second->set_preferred_size(80.0f, 90.0f);
  second->set_margin(Insets(2.0f, 3.0f, 4.0f, 5.0f));

  stack.update_layout();
  require_near(stack.desired_size().width, 120.0f, "期望宽度取子控件占用宽度的最大值");
  require_near(stack.desired_size().height, 98.0f, "隐藏子控件的外边距也参与测量");
  require(layout->show(1), "切换到另一个子控件");
  stack.update_layout();
  require_near(stack.desired_size().width, 120.0f, "切换子控件不改变期望宽度");
  require_near(stack.desired_size().height, 98.0f, "切换子控件不改变期望高度");

  Widget empty;
  empty.set_layout(new StackLayout());
  require_near(empty.desired_size().width, 0.0f, "没有子控件时期望宽度为零");
  require_near(empty.desired_size().height, 0.0f, "没有子控件时期望高度为零");
}

/** 验证子控件被移除后保持当前子控件，当前子控件被移除时退回原位置上的控件。 */
void test_stack_layout_remove_child() {
  using namespace yuri::ui::layout;
  Widget stack;
  auto *const layout = new StackLayout();
  stack.set_layout(layout);
  auto *const first = new Widget(&stack);
  auto *const second = new Widget(&stack);
  auto *const third = new Widget(&stack);
  auto *const fourth = new Widget(&stack);
  require(layout->show(*third), "显示中间的子控件");
  stack.update_layout();
  require(layout->current_index() == 2 && third->visible(), "显示指定的子控件");

  delete first;
  stack.update_layout();
  require(
    layout->current_index() == 1 && layout->current_child() == third,
    "移除靠前的子控件后保持当前子控件，位置前移"
  );

  delete third;
  stack.update_layout();
  require(
    layout->current_child() == fourth && fourth->visible() && !second->visible(),
    "移除当前子控件后退回原位置上的控件"
  );

  delete fourth;
  stack.update_layout();
  require(
    layout->current_index() == 0 && layout->current_child() == second && second->visible(),
    "原位置没有控件时退回最后一个"
  );

  delete second;
  stack.update_layout();
  require(layout->current_child() == nullptr && layout->current_index() == 0, "没有子控件时不显示");

  auto *const revived = new Widget(&stack);
  stack.update_layout();
  require(layout->current_child() == revived && revived->visible(), "重新添加子控件后显示第一个");
}

/** 验证堆叠节点按顺序挂载子节点、设置初始子节点，并能配置已有控件。 */
void test_stack_node() {
  namespace dsl = yuri::ui::dsl;
  using yuri::ui::layout::StackLayout;
  Widget root;
  Widget *stack = nullptr;
  Label *second = nullptr;
  dsl::mount_into(
    root,
    dsl::Stack().margin(4, 6).ref(stack)(
      dsl::Label("第一页").hidden(), dsl::Label("第二页").ref(second), dsl::Label("第三页")
    )
  );
  root.update_layout();
  auto *const layout = stack->layout<StackLayout>();
  require(layout != nullptr, "堆叠节点为新建控件设置堆叠布局");
  require(stack->children().size() == 3, "堆叠节点按参数顺序挂载全部子节点");
  require(stack->children().at(1) == second, "子节点的 ref 回写其自身控件");
  require_near(stack->margin().left, 4.0f, "通用属性应用到堆叠容器");
  require(
    layout->current_index() == 0 && stack->children().front()->visible(),
    "默认显示第一个子节点，布局接管其可见性"
  );
  require(!second->visible() && !stack->children().back()->visible(), "其余子节点保持隐藏");
  require(layout->show(*second), "通过回写的子控件切换");
  root.update_layout();
  require(
    second->visible() && !stack->children().front()->visible()
      && !stack->children().back()->visible(),
    "切换后仅目标子节点可见"
  );

  Widget pages;
  std::vector<dsl::Create> items;
  items.push_back(dsl::Label("甲").take());
  items.push_back(dsl::Label("乙").take());
  dsl::Stack().index(1)(std::move(items)).mount(&pages);
  pages.update_layout();
  require(
    pages.layout<StackLayout>() != nullptr && pages.children().size() == 2,
    "堆叠节点为已有控件设置布局并挂载动态子节点"
  );
  require(
    pages.layout<StackLayout>()->current_index() == 1 && pages.children().back()->visible()
      && !pages.children().front()->visible(),
    "初始显示指定位置的子节点"
  );

  Widget empty;
  dsl::Stack().mount(&empty);
  empty.update_layout();
  require(empty.layout<StackLayout>()->current_child() == nullptr, "没有子节点的堆叠不显示内容");

  Widget broken;
  bool thrown = false;
  try {
    dsl::Stack().index(2)(dsl::Label("一"), dsl::Label("二")).mount(&broken);
  } catch (const std::logic_error &) {
    thrown = true;
  }
  require(thrown, "初始子节点越界时抛出异常");
}

/** 验证界面字体与直接按设备像素对齐的参考绘制一致。 */
void test_text_pixel_alignment() {
  constexpr std::string_view kText = "音乐库 Music 123";
  Label label(kText);
  const auto initial = label.desired_size();
  label.set_role(LabelRole::Body);
  require_near(initial.width, label.desired_size().width, "正文标签首次测量的宽度一致");
  require_near(initial.height, label.desired_size().height, "正文标签首次测量的高度一致");
  constexpr std::uint32_t kW = 180;
  constexpr std::uint32_t kH = 40;
  auto actual = yuri::graphics::rhi::default_device().create_offscreen_target(kW, kH, 1);
  auto expected = yuri::graphics::rhi::default_device().create_offscreen_target(kW, kH, 1);

  const auto rect = yuri::graphics::Rect::make_xywh(10.4f, 9.4f, 160.0f, 30.0f);
  auto font = yuri::graphics::font::bold_font();
  font.set_size(13.0f);
  yuri::ui::render::RenderText text(kText);
  text.set_font(font);
  text.update(rect);

  auto *const actual_canvas = actual->begin_frame();
  actual_canvas->clear(yuri::graphics::colors::white);
  actual_canvas->translate(0.4f, 0.4f);
  text.draw(actual_canvas);
  actual->submit(false);

  auto bounds = yuri::graphics::Rect::make_empty();
  static_cast<void>(font.measure_text(kText, &bounds));
  const auto blob = yuri::graphics::TextBlob::make(kText, font);
  yuri::graphics::Paint paint;
  paint.set_anti_alias(true);
  paint.set_color(yuri::graphics::colors::black);
  const auto x = std::round(rect.x() - bounds.x() + 0.4f);
  const auto y = std::round(rect.y() - bounds.y() + 0.4f);

  auto *const expected_canvas = expected->begin_frame();
  expected_canvas->clear(yuri::graphics::colors::white);
  expected_canvas->draw_text_blob(blob, x, y, paint);
  expected->submit(false);

  std::vector<std::uint32_t> actual_pixels(kW * kH);
  auto expected_pixels = actual_pixels;
  const auto row_bytes = kW * sizeof(std::uint32_t);
  require(actual->readback_bgra(actual_pixels.data(), row_bytes), "读取文字的渲染像素");
  require(expected->readback_bgra(expected_pixels.data(), row_bytes), "读取参考文字像素");
  require(
    std::ranges::any_of(
      actual_pixels,
      [](const auto pixel) {
        return pixel != 0xffffffff;
      }
    ),
    "文字实际绘制到表面"
  );
  require(actual_pixels == expected_pixels, "小字号对齐到最终设备像素");
}

/** 验证 SVG 节点解析原始尺寸与对齐更新接口（完整矢量路径解析待后续补齐）。 */
void test_svg_device_rendering() {
  using namespace yuri::ui::render;
  const auto path = std::filesystem::temp_directory_path()
                    / std::format("pixel-journey-{}.svg", yuri::uuid::generate());
  std::ofstream(path) << R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">
    <path d="M2.4 9.2 L14.4 2" stroke="black" stroke-width="1.5"/>
  </svg>)";
  auto svg = RenderSvg(path.string());
  std::filesystem::remove(path);
  require(svg.valid() && svg.width() == 16.0f && svg.height() == 16.0f, "加载测试图标及其原始尺寸");
  svg.move(2.4f, 3.4f);
  svg.update(yuri::graphics::Rect::make_wh(50.0f, 50.0f));
}

/** 验证图片节点设置图片来源、圆角和通用属性，并回写控件指针。 */
void test_image_node() {
  namespace dsl = yuri::ui::dsl;
  // 3x2 像素的不透明 PNG
  constexpr std::string_view kPng {
    "\x89\x50\x4e\x47\x0d\x0a\x1a\x0a\x00\x00\x00\x0d\x49\x48\x44\x52"
    "\x00\x00\x00\x03\x00\x00\x00\x02\x08\x06\x00\x00\x00\x9d\x74\x66"
    "\x1a\x00\x00\x00\x23\x49\x44\x41\x54\x78\xda\x63\x60\xb0\x39\xf1"
    "\x5f\xc4\x66\xcb\x7f\x0d\x9b\x05\xff\x19\xb8\xa2\x4e\xfc\x97\x8b"
    "\xda\xf2\xdf\x28\x6a\xc1\x7f\x00\x96\xbf\x0c\x8b\x3d\xb0\x6a\x5e"
    "\x00\x00\x00\x00\x49\x45\x4e\x44\xae\x42\x60\x82",
    92
  };
  std::vector<std::uint8_t> red_rgba(24 * 16 * 4, 0);
  for (std::size_t i = 0; i < red_rgba.size(); i += 4) {
    red_rgba[i + 0] = 255;
    red_rgba[i + 1] = 0;
    red_rgba[i + 2] = 0;
    red_rgba[i + 3] = 255;
  }
  const auto picture = yuri::graphics::Image::from_rgba(24, 16, red_rgba, true);

  // 读取图片控件在自身坐标系 (x, y) 处渲染后的透明度
  const auto alpha_at = [](Image &image, const int x, const int y) -> std::uint32_t {
    const auto w = static_cast<std::uint32_t>(image.width());
    const auto h = static_cast<std::uint32_t>(image.height());
    auto target = yuri::graphics::rhi::default_device().create_offscreen_target(w, h, 1);
    auto *const canvas = target->begin_frame();
    canvas->clear(yuri::graphics::colors::transparent);
    image.render(canvas);
    target->submit(false);
    std::vector<std::uint32_t> pixels(w * h);
    require(target->readback_bgra(pixels.data(), w * sizeof(std::uint32_t)), "读取图片像素");
    return pixels[static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)] >> 24u;
  };
  const auto expect_size =
    [](const Image &image, const float width, const float height, const std::string_view message) {
      const auto size = image.desired_size();
      require_near(size.width, width, message);
      require_near(size.height, height, message);
    };

  Widget root;
  Widget *box = nullptr;
  Image *from_image = nullptr;
  Image *from_data = nullptr;
  Image *blank = nullptr;
  dsl::mount_into(
    root,
    dsl::VBox().ref(box)(
      dsl::Image().image(picture).ref(from_image),
      dsl::Image().data(kPng).ref(from_data),
      dsl::Image().ref(blank)
    )
  );
  require(from_image && from_data && blank, "图片节点的 ref 回写其自身控件");
  require(
    box->children() == std::vector<Widget *> { from_image, from_data, blank },
    "图片节点按参数顺序挂载为子节点"
  );
  expect_size(*from_image, 24, 16, "image 设置已解码的图片并按原始尺寸测量");
  expect_size(*from_data, 3, 2, "data 解码图片数据并按原始尺寸测量");
  expect_size(*blank, 0, 0, "没有设置图片来源时不占尺寸");

  Widget swapped;
  Image *last = nullptr;
  dsl::mount_into(swapped, dsl::Image().data(kPng).image(picture).ref(last));
  expect_size(*last, 24, 16, "image 替换此前设置的图片数据");
  dsl::mount_into(swapped, dsl::Image().image(picture).data(kPng).ref(last));
  expect_size(*last, 3, 2, "data 替换此前设置的图片");

  Widget props;
  Image *sized = nullptr;
  Image *fixed = nullptr;
  dsl::mount_into(props, dsl::Image().image(picture).width(40).margin(1, 2).hcenter().ref(sized));
  dsl::mount_into(props, dsl::Image().data(kPng).fixed_size(48, 32).ref(fixed));
  expect_size(*sized, 40, 16, "通用属性在设置图片后应用，未指定的高度仍按图片测量");
  require_near(sized->margin().top, 2, "通用属性应用到图片控件");
  require(
    sized->horizontal_alignment() == yuri::ui::layout::HorizontalAlignment::Center,
    "图片节点在父布局中水平居中"
  );
  expect_size(*fixed, 48, 32, "固定尺寸约束图片的期望尺寸");

  // 图片控件在替换图片时清空期望尺寸，固定尺寸是尺寸约束，不受影响
  sized->set_image(picture);
  fixed->set_image(picture);
  expect_size(*sized, 24, 16, "运行时替换图片后期望尺寸跟随新图片");
  expect_size(*fixed, 48, 32, "运行时替换图片后保持固定尺寸");

  Image *rounded = nullptr;
  Image *square = nullptr;
  dsl::mount_into(props, dsl::Image().image(picture).fixed_size(24, 16).radius(6).ref(rounded));
  dsl::mount_into(props, dsl::Image().image(picture).fixed_size(24, 16).ref(square));
  rounded->set_geometry(0, 0, 24, 16);
  square->set_geometry(0, 0, 24, 16);
  require(alpha_at(*rounded, 12, 8) == 255, "图片节点把图片绘制到控件区域");
  require(
    alpha_at(*rounded, 0, 0) == 0 && alpha_at(*square, 0, 0) == 255,
    "radius 裁剪出圆角，未设置时保持直角"
  );
}

/** 验证属性订阅时先回放当前值，值变化时通知，相同值和断开后的连接不再通知。 */
void test_property_notify() {
  Property<int> value(1);
  std::vector<int> seen;
  Connection connection = value.bind([&seen](const int next) {
    seen.push_back(next);
  });
  require(seen == std::vector<int> { 1 }, "订阅时先以当前值回放");
  value = 2;
  require(
    value.get() == 2 && seen == std::vector<int> { 1, 2 }, "UI 线程上的赋值立即生效并同步通知"
  );
  value.set(2);
  require(seen == std::vector<int> { 1, 2 }, "相同值不重复通知");
  value.set(3);
  require(value.get() == 3 && seen == std::vector<int> { 1, 2, 3 }, "set 与赋值运算符等价");
  connection.disconnect();
  value = 4;
  require(seen == std::vector<int> { 1, 2, 3 }, "连接断开后不再通知");

  std::vector<int> second;
  Scope scope;
  scope.store(value.bind([&second](const int next) {
    second.push_back(next);
  }));
  require(second == std::vector<int> { 4 }, "新的订阅方回放的是最新值");
  scope.clear();
  value = 5;
  require(seen.size() == 3 && second.size() == 1, "作用域释放后不再通知");

  // 不支持比较的值每次赋值都通知
  struct Opaque {
    int id;
  };

  Property<Opaque> opaque;
  int opaque_changes = 0;
  Scope opaque_scope;
  opaque_scope.store(opaque.bind([&opaque_changes](const Opaque &) {
    ++opaque_changes;
  }));
  opaque = Opaque { 1 };
  opaque = Opaque { 1 };
  require(opaque_changes == 3, "不可比较的值每次赋值都通知");
}

/** 验证其他线程上的赋值在 UI 任务处理后生效，并在 UI 线程通知订阅方。 */
void test_property_thread_hop() {
  require(yuri::ui::dispatcher.on_ui_thread(), "测试主线程即 UI 线程");
  Property<int> value;
  int notified = -1;
  Scope scope;
  scope.store(value.bind([&notified](const int next) {
    notified = next;
  }));
  std::jthread worker([&value] {
    value = 7;
  });
  worker.join();
  require(value.get() == 0 && notified == 0, "其他线程上的赋值在 UI 任务处理前不生效");
  yuri::ui::dispatcher.process_pending();
  require(value.get() == 7 && notified == 7, "UI 任务处理后生效并在 UI 线程通知");

  // 投递中的赋值持有属性状态，属性销毁后才到达时被丢弃，不会访问已释放的内存
  int late_changes = 0;
  Scope late_scope;
  auto doomed = std::make_unique<Property<int>>(1);
  late_scope.store(doomed->bind([&late_changes](const int) {
    ++late_changes;
  }));
  std::jthread late([&doomed] {
    *doomed = 2;
  });
  late.join();
  doomed.reset();
  yuri::ui::dispatcher.process_pending();
  require(late_changes == 1, "属性销毁后到达的赋值被丢弃");
}

/** 验证节点把文字、图片和自定义行为绑定到属性，绑定覆盖静态属性并在控件销毁后自动断开。 */
void test_dsl_property_binding() {
  namespace dsl = yuri::ui::dsl;
  using yuri::ui::layout::StackLayout;
  Property<bool> checked(true);
  Property<std::string> text("甲");
  Property<int> page(0);
  Property<yuri::graphics::ImagePtr> picture;
  auto root = std::make_unique<Widget>();
  Label *label = nullptr;
  Button *logout = nullptr;
  Button *login = nullptr;
  Widget *pages = nullptr;
  Avatar *avatar = nullptr;
  dsl::mount_into(
    *root,
    dsl::VBox()(
      dsl::Label("占位").hidden().ref(label).text(text),
      dsl::Button("退出").ref(logout).hidden().bind([&checked](Widget &widget) {
        auto *const target = &widget;
        return checked.bind([target](const bool visible) {
          target->set_visible(visible);
        });
      }),
      dsl::Button("登录").ref(login).hidden().bind([&checked](Widget &widget) {
        auto *const target = &widget;
        return checked.bind([target](const bool visible) {
          target->set_visible(!visible);
        });
      }),
      dsl::Stack().ref(pages).bind([&page](Widget &widget) {
        auto *const stack = &widget;
        return page.bind([stack](const int index) {
          void(stack->layout<StackLayout>()->show(static_cast<std::size_t>(index)));
        });
      })(dsl::Label("零"), dsl::Label("一")),
      dsl::Avatar(20, 2).ref(avatar).image(picture)
    )
  );
  require(label && logout && login && pages && avatar, "绑定不影响 ref 回写");
  const auto narrow = label->desired_size().width;
  require(!label->visible() && narrow > 0, "text 绑定立即以当前值设置文字，不改变此前的 hidden");
  require(
    logout->visible() && !login->visible(), "自定义可见性绑定立即应用当前值并覆盖此前的 hidden"
  );
  require(pages->layout<StackLayout>()->current_index() == 0, "堆叠节点初始显示第一个子节点");
  require(!avatar->children().back()->visible(), "image 以空图片初始化时显示占位文字");

  text = "甲乙丙丁戊";
  checked = false;
  page = 1;
  require(label->desired_size().width > narrow, "文字属性变化时更新文字");
  require(!logout->visible() && login->visible(), "可见性随布尔属性变化");
  root->update_layout();
  require(
    pages->children().back()->visible() && !pages->children().front()->visible(),
    "自定义绑定在属性变化时重新应用"
  );

  // 控件销毁后绑定自动断开，仍存活的订阅方照常收到通知
  int surviving = 0;
  Scope scope;
  scope.store(text.bind([&surviving](const std::string &) {
    ++surviving;
  }));
  root.reset();
  text = "之后";
  require(surviving == 2, "控件销毁后属性仍可正常通知其他订阅方");
}

// ============================================================================================
// 鼠标分发的按需参与、传播中止与生命周期
// ============================================================================================

/** 验证纯 Widget 不参与鼠标分发：事件穿过它们到达可交互控件，它们不产生任何回调。 */
void test_plain_widgets_skip_mouse() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const outer = new Widget(&root);
  outer->set_geometry(10, 10, 180, 180);
  auto *const middle = new Widget(outer);
  middle->set_geometry(5, 5, 100, 100);
  auto *const leaf = new Probe("leaf", events, middle);
  leaf->set_geometry(0, 0, 50, 50);

  root.send_mouse_event(MouseEventType::Move, 20, 25);
  // 中间两层是纯容器：没有进入和离开，事件直接穿过它们，坐标按整条链累计
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 25) },
      { "leaf", "enter", yuri::graphics::Point::make(5, 10) },
      { "leaf", "move", yuri::graphics::Point::make(5, 10) },
      { "root", "move", yuri::graphics::Point::make(20, 25) },
    }
  );
  // 可交互控件只在 Widget 之上多出几个状态位，悬停路径和按键捕获都不在控件里
  require(sizeof(MouseWidget) - sizeof(Widget) <= 16, "可交互控件只比纯控件多几个状态位");
}

/** 按下和松开被处理的探针，用来验证“已处理”会停止向外传播。 */
class Greedy final : public Probe {
public:
  using Probe::Probe;

protected:
  bool on_mouse_press(const platform::MouseButton button, const float x, const float y) override {
    static_cast<void>(Probe::on_mouse_press(button, x, y));
    return true;
  }

  bool on_mouse_release(const platform::MouseButton button, const float x, const float y) override {
    static_cast<void>(Probe::on_mouse_release(button, x, y));
    return true;
  }
};

/** 只记录事件、不对悬停状态做断言的控件，用于指针捕获期间悬停不成立的场景。 */
class Recorder final : public MouseWidget {
public:
  /**
   * 创建记录控件。
   * @param name 控件名称
   * @param events 共享事件记录
   * @param parent 父控件
   */
  Recorder(std::string name, std::vector<Event> &events, Widget *parent = nullptr) :
    MouseWidget(parent), name_(std::move(name)), events_(events) {
  }

protected:
  void on_mouse_enter(const float x, const float y) override {
    record("enter", x, y);
  }

  void on_mouse_leave(const float x, const float y) override {
    record("leave", x, y);
  }

  bool on_mouse_move(const float x, const float y) override {
    record("move", x, y);
    return false;
  }

  bool on_mouse_press(const platform::MouseButton button, const float x, const float y) override {
    record(std::format("{}_pressed", button_prefix(button)), x, y);
    return false;
  }

  bool on_mouse_release(const platform::MouseButton button, const float x, const float y) override {
    record(std::format("{}_released", button_prefix(button)), x, y);
    return false;
  }

  bool on_mouse_wheel(const float delta_x, const float delta_y) override {
    record("wheel", delta_x, delta_y);
    return false;
  }

private:
  /**
   * 记录一个事件。
   * @param type 事件类型
   * @param x 控件本地横坐标
   * @param y 控件本地纵坐标
   */
  void record(const std::string_view type, const float x, const float y) {
    events_.push_back({ name_, std::string(type), yuri::graphics::Point::make(x, y) });
  }

  std::string name_;           // 控件名称
  std::vector<Event> &events_; // 共享事件记录
};

/** 验证内层控件处理了按下后，外层控件既收不到按下也收不到配对的松开。 */
void test_handled_press_stops_propagation() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const outer = new Probe("outer", events, &root);
  outer->set_geometry(0, 0, 100, 100);
  auto *const inner = new Greedy("inner", events, outer);
  inner->set_geometry(10, 10, 50, 50);

  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);
  require_events(
    events,
    {
      { "root", "enter", yuri::graphics::Point::make(20, 20) },
      { "outer", "enter", yuri::graphics::Point::make(20, 20) },
      { "inner", "enter", yuri::graphics::Point::make(10, 10) },
      { "inner", "left_pressed", yuri::graphics::Point::make(10, 10) },
    }
  );
  require(!outer->pressed() && !root.pressed(), "外层没有收到按下，不处于按下状态");

  events.clear();
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require_events(events, { { "inner", "left_released", yuri::graphics::Point::make(10, 10) } });
  require(!inner->pressed(), "处理了按下的控件在松开后退出按下状态");
}

/** 验证中键和侧键与左右键走同一条分发路径，各自的按下状态相互独立。 */
void test_extra_buttons() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  root.send_mouse_event(MouseEventType::Move, 20, 20);

  events.clear();
  root.host().handle_event(platform::PointerButton { 20, 20, platform::MouseButton::Middle, true });
  require_events(
    events,
    { { "child", "middle_pressed", yuri::graphics::Point::make(10, 10) },
      { "root", "middle_pressed", yuri::graphics::Point::make(20, 20) } }
  );
  require(
    child->is_pressed(platform::MouseButton::Middle) && !child->pressed(),
    "中键不影响左键的按下状态"
  );

  events.clear();
  root.host().handle_event(platform::PointerButton { 20, 20, platform::MouseButton::Extra1, true });
  require_events(
    events,
    { { "child", "extra1_pressed", yuri::graphics::Point::make(10, 10) },
      { "root", "extra1_pressed", yuri::graphics::Point::make(20, 20) } }
  );

  events.clear();
  // 没有配对按下的松开被忽略
  root.host().handle_event(platform::PointerButton { 20, 20, platform::MouseButton::Right, false });
  require_events(events, {});
}

/** 验证显式捕获：捕获期间的移动和按键只发给捕获控件及其外层，悬停暂停更新。 */
void test_grab_mouse() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Recorder("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  root.send_mouse_event(MouseEventType::Move, 20, 20);

  events.clear();
  child->grab_mouse();
  require(child->has_mouse_grab(), "grab_mouse() 之后控件持有指针捕获");
  require_events(
    events,
    { { "child", "leave", yuri::graphics::Point::make(10, 10) },
      { "root", "leave", yuri::graphics::Point::make(20, 20) } }
  );

  events.clear();
  // 指针在捕获控件之外：事件仍然到达，坐标为负
  root.send_mouse_event(MouseEventType::Move, 5, 5);
  require_events(
    events,
    { { "child", "move", yuri::graphics::Point::make(-5, -5) },
      { "root", "move", yuri::graphics::Point::make(5, 5) } }
  );
  require(!child->is_hovered(), "捕获期间不更新悬停");

  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 5, 5);
  require_events(
    events,
    { { "child", "left_pressed", yuri::graphics::Point::make(-5, -5) },
      { "root", "left_pressed", yuri::graphics::Point::make(5, 5) } }
  );

  events.clear();
  child->release_mouse();
  require(!child->has_mouse_grab(), "release_mouse() 之后不再持有捕获");
  // 悬停从下一次移动起恢复：指针在捕获控件之外，只有入口被悬停；
  // 捕获期间按下的左键还没有松开，捕获控件继续收到移动
  root.send_mouse_event(MouseEventType::Move, 6, 6);
  require_events(
    events,
    { { "root", "enter", yuri::graphics::Point::make(6, 6) },
      { "root", "move", yuri::graphics::Point::make(6, 6) },
      { "child", "move", yuri::graphics::Point::make(-4, -4) } }
  );
  require(!child->is_hovered() && child->is_pressed(), "悬停恢复后按键捕获仍然有效");
}

/** 验证拖柄按下后独占指针：拖动途中忽略其它控件的悬停、滚轮和按键，松开后恢复。 */
void test_drag_handle_capture() {
  std::vector<Event> events;
  Widget root;
  TestHost host(root);
  host.on_resize(400, 200);
  auto *const handle = new DragHandle(10.f, &root);
  handle->set_geometry(0, 0, 100, 100);
  auto *const sibling = new Probe("sibling", events, &root);
  sibling->set_geometry(150, 0, 250, 100);
  float distance = 0;
  int finished = 0;
  bool cancelled = false;
  int clicks = 0;
  const auto dragged = handle->dragged.connect([&](const float offset) {
    distance = offset;
  });
  const auto done = handle->finished.connect([&](const bool cancel) {
    ++finished;
    cancelled = cancel;
  });
  const auto clicked = handle->clicked.connect([&] {
    ++clicks;
  });

  host.handle_event(platform::PointerMotion { 20, 20 });
  require(handle->active.get(), "悬停时显示拖柄反馈");
  events.clear();
  host.handle_event(platform::PointerButton { 20, 20, platform::MouseButton::Left, true });
  require(handle->has_mouse_grab() && host.pointer_captured(), "按下拖柄后独占指针并同步平台");
  require(handle->active.get(), "按下期间保持反馈");
  host.handle_event(platform::PointerMotion { 300, 20 });
  require(distance == 280, "拖柄在指针移出自身范围后仍跟踪同一手势");
  require(events.empty(), "手势期间其它控件不收到悬停");
  host.handle_event(platform::PointerAxis { 300, 20, 0, 1 });
  host.handle_event(platform::PointerButton { 300, 20, platform::MouseButton::Right, true });
  host.handle_event(platform::PointerButton { 300, 20, platform::MouseButton::Right, false });
  require(events.empty(), "手势期间忽略滚轮和其他按键");
  host.handle_event(platform::PointerButton { 300, 20, platform::MouseButton::Left, false });
  require(finished == 1 && !cancelled, "松开左键提交一次拖动");
  require(!handle->has_mouse_grab() && !host.pointer_captured(), "松开后释放捕获");
  require(!handle->active.get(), "松开后清除反馈");
  host.handle_event(platform::PointerMotion { 300, 21 });
  require(sibling->hovered() && !events.empty(), "松开后悬停恢复");

  events.clear();
  host.handle_event(platform::PointerMotion { 20, 20 });
  host.handle_event(platform::PointerButton { 20, 20, platform::MouseButton::Left, true });
  host.handle_event(platform::PointerButton { 22, 22, platform::MouseButton::Left, false });
  require(clicks == 1 && finished == 1, "未超过阈值的按压仍触发单击");
}

/** 验证嵌套滚动区域的滚轮衔接：内层消费不了的滚动交给外层。 */
void test_wheel_chains_to_outer_scroll_area() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 300);
  auto *const outer = new ScrollArea(&root);
  outer->set_geometry(0, 0, 200, 200);
  auto *const inner = new ScrollArea(outer);
  inner->set_fixed_size(200.f, 400.f);
  auto *const filler = new Widget(outer); // 外层在其后补一段可滚动的内容
  filler->set_preferred_height(100.f);
  auto *const row = new Probe("row", events, inner);
  row->set_fixed_size(180.f, 600.f);
  root.update_layout();
  const auto inner_limit = inner->max_scroll();
  const auto outer_limit = outer->max_scroll();
  require(inner_limit > 0.f && outer_limit > 0.f, "两层滚动区域都有可滚动的内容");

  // 把内层滚到底：这段时间里外层不滚动
  const auto steps = static_cast<int>(std::ceil(inner_limit / 40.f));
  for (int step = 0; step < steps; ++step) {
    root.send_mouse_event(MouseEventType::Wheel, 100, 100, 0, -1);
    animation.finish();
  }
  require_near(inner->scroll_offset(), inner_limit, "内层滚动到底");
  require_near(outer->scroll_offset(), 0, "内层消费的滚动不会交给外层");

  root.send_mouse_event(MouseEventType::Wheel, 100, 100, 0, -1);
  animation.finish();
  require_near(inner->scroll_offset(), inner_limit, "内层停在底部");
  require_near(outer->scroll_offset(), 40, "内层到达边界后把滚动交给外层");

  root.send_mouse_event(MouseEventType::Wheel, 100, 100, 0, 1);
  animation.finish();
  require_near(inner->scroll_offset(), inner_limit - 40, "向上滚动时内层可以滚动");
  require_near(outer->scroll_offset(), 40, "内层能够消费时外层不动");

  root.send_mouse_event(MouseEventType::Wheel, 250, 250, 0, -1);
  animation.finish();
  require_near(outer->scroll_offset(), 40, "指针不在滚动区域上时谁都不滚动");
}

/** 验证指针形状由悬停路径决定，由内向外第一个显式设置的形状生效。 */
void test_cursor_follows_hover() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  auto *const inner = new Probe("inner", events, child);
  inner->set_geometry(0, 0, 20, 20);
  auto &host = root.host();
  using platform::CursorShape;
  require(host.cursor() == CursorShape::Arrow && host.cursor_history().empty(), "初始为默认箭头");

  child->set_cursor(CursorShape::Hand);
  root.send_mouse_event(MouseEventType::Move, 30, 30);
  require(host.cursor() == CursorShape::Hand, "悬停控件设置的形状生效");

  inner->set_cursor(CursorShape::IBeam);
  root.send_mouse_event(MouseEventType::Move, 15, 15);
  require(host.cursor() == CursorShape::IBeam, "由内向外第一个显式设置的形状生效");
  root.send_mouse_event(MouseEventType::Move, 30, 30);
  require(host.cursor() == CursorShape::Hand, "离开内层后恢复外层的形状");
  root.send_mouse_event(MouseEventType::Move, 80, 80);
  require(host.cursor() == CursorShape::Arrow, "离开设置过形状的控件后恢复默认指针");
  require(
    host.cursor_history()
      == std::vector<CursorShape> { CursorShape::Hand,
                                    CursorShape::IBeam,
                                    CursorShape::Hand,
                                    CursorShape::Arrow },
    "形状只在实际变化时提交"
  );

  host.set_cursor(CursorShape::Move);
  root.send_mouse_event(MouseEventType::Move, 30, 30);
  require(host.cursor() == CursorShape::Move, "显式设置的形状优先于悬停");
  host.reset_cursor();
  require(host.cursor() == CursorShape::Hand, "取消显式设置后立即回到悬停决定的形状");
}

/** 验证悬停路径不变时 set_cursor() 也立即生效：控件可以在移动回调里随位置切换指针形状。 */
void test_cursor_updates_without_path_change() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);

  // 铺满入口的可交互控件：左半部分用手形，右半部分沿用外层
  struct Zoned final : Probe {
    Zoned(std::vector<Event> &log, Widget *parent) : Probe("zoned", log, parent) {
    }

    bool on_mouse_move(const float x, const float y) override {
      static_cast<void>(y);
      set_cursor(x < 50.f ? std::optional(platform::CursorShape::Hand) : std::nullopt);
      return false;
    }
  };

  auto *const zoned = new Zoned(events, &root);
  zoned->set_geometry(0, 0, 100, 100);
  auto &host = root.host();
  using platform::CursorShape;

  root.send_mouse_event(MouseEventType::Move, 80, 50);
  require(host.cursor() == CursorShape::Arrow, "右半部分沿用默认指针");
  root.send_mouse_event(MouseEventType::Move, 20, 50);
  require(host.cursor() == CursorShape::Hand, "悬停路径不变时 set_cursor 立即生效");
  root.send_mouse_event(MouseEventType::Move, 80, 50);
  require(host.cursor() == CursorShape::Arrow, "离开左半部分立即恢复默认指针");
  require(
    host.cursor_history() == std::vector<CursorShape> { CursorShape::Hand, CursorShape::Arrow },
    "形状只在实际变化时提交"
  );
}

/** 验证分隔条只在指针靠近它或拖动期间使用水平调整指针，在两侧面板上恢复默认指针。 */
void test_splitter_cursor_only_near_handle() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 400, 200);
  auto *const splitter = new Splitter(&root);
  splitter->set_geometry(0, 0, 400, 200);
  static_cast<void>(new Probe("left", events, splitter));
  static_cast<void>(new Probe("right", events, splitter));
  root.update_layout();
  auto &host = root.host();
  using platform::CursorShape;

  root.send_mouse_event(MouseEventType::Move, 100, 100);
  require(host.cursor() == CursorShape::Arrow, "面板上远离分隔条时保持默认指针");
  root.send_mouse_event(MouseEventType::Move, 221, 100);
  require(host.cursor() == CursorShape::HResize, "靠近分隔条时是水平调整指针");
  root.send_mouse_event(MouseEventType::Move, 300, 100);
  require(host.cursor() == CursorShape::Arrow, "离开分隔条后恢复默认指针");

  root.send_mouse_event(MouseEventType::LeftPressed, 221, 100);
  root.send_mouse_event(MouseEventType::Move, 320, 100);
  require_near(splitter->split_position(), 320, "拖动时分隔位置跟随指针");
  require(host.cursor() == CursorShape::HResize, "拖动期间指针远离分隔条仍然是水平调整");

  // 左侧宽度有上限时分隔条停在 260，指针在 330 处松开
  splitter->set_max_left_width(260);
  root.send_mouse_event(MouseEventType::Move, 330, 100);
  require_near(splitter->split_position(), 260, "拖动遵循左侧最大宽度");
  root.send_mouse_event(MouseEventType::LeftReleased, 330, 100);
  require(host.cursor() == CursorShape::Arrow, "松开时指针不在分隔条上，恢复默认指针");
  root.send_mouse_event(MouseEventType::Move, 262, 100);
  require(host.cursor() == CursorShape::HResize, "再次靠近分隔条时是水平调整指针");
  root.send_mouse_event(MouseEventType::Move, 20, 100);
  require(host.cursor() == CursorShape::Arrow, "回到面板上是默认指针");
}

/** 验证按需重绘：悬停或按下状态变化才请求重绘，指针移动本身不请求。 */
void test_mouse_state_changes_request_redraw() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  auto &host = root.host();
  require(host.needs_redraw(), "首帧总是绘制");
  host.present();

  root.send_mouse_event(MouseEventType::Move, 20, 20);
  require(host.needs_redraw(), "悬停变化请求一帧重绘");
  host.present();
  root.send_mouse_event(MouseEventType::Move, 21, 21);
  require(!host.needs_redraw(), "悬停不变时移动不请求重绘");

  root.send_mouse_event(MouseEventType::LeftPressed, 21, 21);
  require(host.needs_redraw(), "按下状态变化请求一帧重绘");
  host.present();
  root.send_mouse_event(MouseEventType::Move, 22, 22);
  require(!host.needs_redraw(), "按住移动但状态不变时不请求重绘");

  root.send_mouse_event(MouseEventType::LeftReleased, 22, 22);
  require(host.needs_redraw(), "松开请求一帧重绘");
  host.present();
  root.send_mouse_event(MouseEventType::Leave, 22, 22);
  require(host.needs_redraw(), "离开请求一帧重绘");
  host.present();
  root.send_mouse_event(MouseEventType::Leave, 22, 22);
  require(!host.needs_redraw(), "重复离开不请求重绘");
}

/** 验证控件在自己的回调里销毁或脱离控件树后，路由器不再访问它。 */
void test_destroy_inside_own_callback() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *suicidal = new Probe("suicidal", events, &root);
  suicidal->set_geometry(0, 0, 100, 100);
  auto *sibling = new Probe("sibling", events, &root);
  sibling->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::Move, 20, 20);

  // 在自己的离开回调里同步销毁自己
  suicidal->leave_action = [suicidal] {
    delete suicidal;
  };
  events.clear();
  root.send_mouse_event(MouseEventType::Move, 150, 20);
  require_events(
    events,
    {
      { "suicidal", "leave", yuri::graphics::Point::make(150, 20) },
      { "sibling", "enter", yuri::graphics::Point::make(50, 20) },
      { "sibling", "move", yuri::graphics::Point::make(50, 20) },
      { "root", "move", yuri::graphics::Point::make(150, 20) },
    }
  );
  require(root.children().size() == 1, "同步销毁的控件离开了控件树");

  // 在自己的按下回调里把自己移出控件树，对象延迟到任务队列销毁
  sibling->press_action = [sibling] {
    sibling->remove_this();
  };
  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 150, 20);
  yuri::ui::dispatcher.process_pending();
  require(root.children().empty(), "延迟删除的控件被销毁");
  const auto path = root.host().mouse_router().hover_path();
  require(path.size() == 1 && path.front().widget == &root, "脱离宿主的子树不再留在悬停路径上");

  events.clear();
  root.send_mouse_event(MouseEventType::LeftReleased, 150, 20);
  root.send_mouse_event(MouseEventType::Move, 150, 20);
  require_events(
    events,
    { { "root", "left_released", yuri::graphics::Point::make(150, 20) },
      { "root", "move", yuri::graphics::Point::make(150, 20) } }
  );
}

/** 验证移出控件树的子树立即停止接收事件，延迟销毁期间不再被访问。 */
void test_detached_subtree_leaves_router() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto *const panel = new Probe("panel", events, &root);
  panel->set_geometry(0, 0, 100, 100);
  static_cast<void>(new Probe("leaf", events, panel));
  auto *const sibling = new Probe("sibling", events, &root);
  sibling->set_geometry(100, 0, 100, 100);
  root.send_mouse_event(MouseEventType::LeftPressed, 20, 20);

  root.remove_widget(panel);
  const auto path = root.host().mouse_router().hover_path();
  require(path.size() == 1 && path.front().widget == &root, "摘除子树后悬停路径只剩入口");
  yuri::ui::dispatcher.process_pending();

  events.clear();
  root.send_mouse_event(MouseEventType::LeftReleased, 20, 20);
  require_events(events, { { "root", "left_released", yuri::graphics::Point::make(20, 20) } });
  root.send_mouse_event(MouseEventType::Move, 150, 20);
  require_events(
    events,
    { { "root", "left_released", yuri::graphics::Point::make(20, 20) },
      { "sibling", "enter", yuri::graphics::Point::make(50, 20) },
      { "sibling", "move", yuri::graphics::Point::make(50, 20) },
      { "root", "move", yuri::graphics::Point::make(150, 20) } }
  );
}

// ============================================================================================
// 宿主对平台事件的映射、调度器与动画
// ============================================================================================

/** 验证宿主把平台事件映射到控件树和宿主状态：焦点、缩放、尺寸、进入、离开与窗口外松开。 */
void test_platform_event_mapping() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *const child = new Probe("child", events, &root);
  child->set_geometry(10, 10, 50, 50);
  auto &host = root.host();
  namespace input = yuri::platform;

  host.handle_event(input::FocusChanged { true });
  require(host.is_focused(), "焦点变化更新宿主的焦点状态");
  host.handle_event(input::FocusChanged { false });
  require(!host.is_focused(), "失去焦点后不再拥有焦点");

  host.handle_event(input::ScaleChanged { 1.5f });
  require_near(host.scale(), 1.5f, "缩放变化更新宿主的缩放");

  host.handle_event(input::Resize { 320, 240 });
  require_near(root.width(), 320.f, "尺寸变化后根控件铺满内容区");
  require_near(root.height(), 240.f, "尺寸变化后根控件铺满内容区");
  require(host.content_width() == 320 && host.content_height() == 240, "宿主记录内容尺寸");
  require(host.needs_redraw(), "尺寸变化请求重绘");

  // 指针进入只同步悬停，不产生移动回调
  host.handle_event(input::PointerEnter { 20, 20 });
  require_events(
    events,
    { { "root", "enter", yuri::graphics::Point::make(20, 20) },
      { "child", "enter", yuri::graphics::Point::make(10, 10) } }
  );
  require(host.is_pointer_inside(), "指针进入后位于内容区内");
  require(
    host.cursor_position() == yuri::graphics::Point::make(20, 20), "宿主记录最近一次指针位置"
  );

  events.clear();
  host.handle_event(input::PointerButton { 20, 20, input::MouseButton::Left, true });
  require_events(
    events,
    { { "child", "left_pressed", yuri::graphics::Point::make(10, 10) },
      { "root", "left_pressed", yuri::graphics::Point::make(20, 20) } }
  );

  events.clear();
  // 指针离开内容区：清除悬停，按键捕获保留
  host.handle_event(input::PointerLeave {});
  require(!host.is_pointer_inside(), "离开后指针不在内容区内");
  require(child->pressed(), "离开内容区不取消按键捕获");
  require_events(
    events,
    { { "child", "leave", yuri::graphics::Point::make(10, 10) },
      { "root", "leave", yuri::graphics::Point::make(20, 20) } }
  );

  events.clear();
  // 按住期间在内容区外松开：松开回到捕获链
  host.handle_event(input::PointerButton { 300, 300, input::MouseButton::Left, false });
  require_events(
    events,
    { { "child", "left_released", yuri::graphics::Point::make(290, 290) },
      { "root", "left_released", yuri::graphics::Point::make(300, 300) } }
  );
  require(!child->pressed(), "松开后退出按下状态");

  // 键盘与文本事件经过宿主的事件入口，没有控件消费时平安无事
  host.handle_event(input::KeyPress { input::Key::A, input::Modifiers::Shift });
  host.handle_event(input::KeyRelease { input::Key::A, input::Modifiers::None });
  host.handle_event(input::TextInput { "a" });
  host.handle_event(input::FramePresented {});
}

/** 记录唤醒次数的假事件循环。 */
class FakeWake final : public platform::WakeTarget {
public:
  int count = 0; // 被唤醒的次数

  /** 记一次唤醒。 */
  void wake() noexcept override {
    ++count;
  }
};

/** 用例结束时取消唤醒登记，避免影响其他用例。 */
struct WakeScope {
  /** 登记假的唤醒目标。 */
  explicit WakeScope(FakeWake &wake) {
    yuri::ui::dispatcher.set_wake(&wake);
  }

  /** 取消登记。 */
  ~WakeScope() {
    yuri::ui::dispatcher.set_wake(nullptr);
  }
};

/** 验证其他线程投递任务会唤醒事件循环，任务在 UI 线程执行。 */
void test_dispatcher_wakes_from_other_thread() {
  FakeWake wake;
  WakeScope scope(wake);
  bool ran = false;
  std::thread::id thread {};
  std::jthread worker([&] {
    yuri::ui::dispatcher.post([&] {
      ran = true;
      thread = std::this_thread::get_id();
    });
  });
  worker.join();

  require(wake.count == 1, "其他线程投递任务会唤醒事件循环");
  require(!ran, "任务在 UI 线程处理之前不执行");
  require(yuri::ui::dispatcher.process_pending(), "执行了任务时返回真");
  require(ran && thread == std::this_thread::get_id(), "任务在 UI 线程执行");
  require(!yuri::ui::dispatcher.process_pending(), "没有任务时返回假");
}

/** 验证无返回值投递、只能移动的参数和已排队回调的生命周期。 */
void test_async_lifetime() {
  struct Row final : Widget, ui::runtime::AsyncLifetime {};

  auto row = std::make_unique<Row>();
  int result = 0;
  row
    ->run_async(
      [&](std::unique_ptr<int> value, const int delta) {
        if (dispatcher.on_ui_thread()) {
          throw std::runtime_error("后台工作在 UI 线程执行");
        }
        result = *value + delta;
      },
      std::make_unique<int>(40),
      2
    )
    .get();
  require(result == 42, "后台支持多个参数和只能移动的对象");
  row->post_ui([&] {
    ++result;
  });
  row.reset();
  dispatcher.process_pending();
  require(result == 42, "行销毁后跳过排队中的 UI 回调");

  std::promise<int> done;
  auto value = done.get_future();
  thread_manager->post([signal = std::move(done)]() mutable {
    signal.set_value(dispatcher.on_ui_thread() ? 0 : 42);
  });
  require(value.get() == 42, "post 在后台执行只能移动的闭包");
}

/** 用控件成员协程验证调度和销毁时的行为。 */
struct CoroutineRow final : Widget, ui::runtime::AsyncLifetime {
  int value = 0; // 仅在 UI 线程更新

  /**
   * 连续切换线程并传递只能移动的结果。
   * @param input 独立于控件的输入
   */
  ui::runtime::Task<int> load(const int input) {
    co_await ui::runtime::background();
    if (dispatcher.on_ui_thread()) {
      throw std::runtime_error("未切换到后台");
    }
    const int next = input + 1;
    co_await ui::runtime::ui_thread();
    if (!dispatcher.on_ui_thread()) {
      throw std::runtime_error("未回到 UI 线程");
    }
    co_await ui::runtime::background();
    auto result = std::make_unique<int>(next + 1);
    co_await ui::runtime::ui_thread();
    value = *result;
    co_return value;
  }

  /**
   * 丢弃返回对象后仍能回到 UI 线程，取消时释放独占资源。
   * @param token 协程帧持有的资源
   */
  ui::runtime::DetachedTask update(std::shared_ptr<int> token) {
    co_await ui::runtime::ui_thread();
    ++*token;
  }

  /** 通过 co_await 传递无返回值任务的异常。 */
  ui::runtime::Task<> fail() {
    co_await ui::runtime::background();
    throw std::runtime_error("后台异常");
  }

  /**
   * 让协程在控件销毁时持有一个可观察的资源。
   * @param token 用来检查帧是否释放的标记
   * @param resumed 记录是否错误地恢复了已取消的协程
   */
  ui::runtime::Task<> wait_for_ui(std::shared_ptr<int> token, bool &resumed) {
    co_await ui::runtime::ui_thread();
    resumed = *token != 0;
  }

  /**
   * 模拟下载进行中时用户滚走当前行。
   * @param started 通知测试线程后台工作已经开始
   * @param finish 允许后台工作结束
   */
  ui::runtime::Task<> download(std::latch &started, std::latch &finish) {
    co_await ui::runtime::background();
    started.count_down();
    finish.wait();
    co_await ui::runtime::ui_thread();
  }
};

/** 等待协程完成时持续处理 UI 队列，避免在 UI 线程阻塞等待自身。 */
void test_coroutine_task() {
  using namespace std::chrono_literals;
  auto row = std::make_unique<CoroutineRow>();
  auto loaded = row->load(40);
  auto failed = row->fail();
  require(row->value == 0, "挂起后等待 UI 事件循环恢复");
  const auto deadline = std::chrono::steady_clock::now() + 5s;
  while (loaded.result.wait_for(0s) != std::future_status::ready
         || failed.result.wait_for(0s) != std::future_status::ready) {
    if (std::chrono::steady_clock::now() >= deadline) {
      throw std::runtime_error("协程调度超时");
    }
    if (!dispatcher.process_pending()) {
      std::this_thread::yield();
    }
  }
  require(loaded.result.get() == 42 && row->value == 42, "线程切换、自动返回及 co_return");
  bool propagated = false;
  try {
    failed.result.get();
  } catch (const std::runtime_error &error) {
    propagated = std::string_view(error.what()) == "后台异常";
  }
  require(propagated, "后台异常随任务结果返回");

  bool resumed = false;
  auto token = std::make_shared<int>(1);
  static_assert(std::is_empty_v<ui::runtime::DetachedTask>);
  static_assert(!std::copy_constructible<ui::runtime::PendingTask>);
  row->update(token);
  dispatcher.process_pending();
  require(*token == 2 && token.use_count() == 1, "无返回值协程正常恢复并释放帧");
  row->update(token);
  auto cancelled = row->wait_for_ui(token, resumed);
  row.reset();
  require(token.use_count() == 3, "两个挂起的协程各持有一份参数副本");
  dispatcher.process_pending();
  require(!resumed && *token == 2 && token.use_count() == 1, "控件销毁后跳过恢复并释放协程帧");
  require(cancelled.result.wait_for(0s) == std::future_status::ready, "取消后结果不再等待");
  bool broken = false;
  try {
    cancelled.result.get();
  } catch (const std::future_error &error) {
    broken = error.code() == std::future_errc::broken_promise;
  }
  require(broken, "结果接收方能区分取消与正常完成");

  std::latch started(1);
  std::latch finish(1);
  row = std::make_unique<CoroutineRow>();
  auto download = row->download(started, finish);
  started.wait();
  row.reset();
  finish.count_down();
  require(
    download.result.wait_for(5s) == std::future_status::ready,
    "控件在后台工作期间销毁时，无需等待 UI 队列即可释放帧"
  );
}

/** 验证控件发起的动画每推进一帧都向所属宿主请求重绘，结束后不再请求。 */
void test_animation_requests_redraw_for_host() {
  float value = 0.f; // 先于动画作用域构造，晚于它销毁
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 100, 100);
  auto *const animated = new Probe("animated", events, &root);
  animated->set_geometry(0, 0, 50, 50);
  animated->start_animation(0.f, 1.f, 100.f, &value);
  auto &host = root.host();
  host.present();
  require(!host.needs_redraw(), "开始动画本身不请求重绘");

  animation.advance(16);
  require(host.needs_redraw(), "动画每推进一帧都向所属宿主请求重绘");
  require(value > 0.f && value < 1.f, "动画推进了属性");
  host.present();
  animation.advance(16);
  require(host.needs_redraw(), "动画进行中持续请求重绘");

  animation.finish();
  require(host.needs_redraw(), "结束帧写入终值后请求最后一帧");
  require_near(value, 1.f, "动画结束时属性到达终值");
  host.present();
  animation.advance(16);
  require(!host.needs_redraw(), "动画结束后不再请求重绘");
}

/** 验证宿主销毁时取消它发起的动画，之后推进动画不会访问已释放的控件。 */
void test_animation_cancelled_with_host() {
  AnimationScope animation;
  float value = 0.f;
  {
    std::vector<Event> events;
    InputHost root("root", events);
    auto *const animated = new Probe("animated", events, &root);
    animated->start_animation(0.f, 1.f, 1000.f, &value);
    require(animation.has_animations(), "动画开始后处于活动状态");
  }
  require(!animation.has_animations(), "宿主销毁时取消它发起的动画");
  animation.finish();
  require_near(value, 0.f, "被取消的动画不再写入属性");
}

/** 路由回调内移除下一命中项及捕获拥有者。 */
void test_live_path_invalidation() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto &host = root.host();
  auto *a = new Probe("a", events, &root);
  auto *b = new Probe("b", events, &root);
  a->set_geometry(0, 0, 100, 100);
  b->set_geometry(100, 0, 100, 100);
  host.on_pointer_motion(10, 10);
  a->leave_action = [b] {
    b->remove_this();
  };
  host.on_pointer_motion(110, 10);
  require(!b->hovered() && !b->attached_window(), "离开回调摘除下一目标后不再进入");
  require(host.mouse_router().hover_path().size() == 1, "新路径不含已移除项");
  dispatcher.process_pending();
  a->leave_action = {};
  a->grab_mouse();
  delete a;
  require(!host.mouse_router().has_grab(), "捕获拥有者销毁后不会把捕获留给入口");
  auto *c = new Probe("c", events, &root);
  c->set_geometry(100, 0, 100, 100);
  host.arrange_overlays();
  require(c->hovered(), "清除捕获后静止指针命中新控件");
  host.on_pointer_button(MouseButton::Left, true, 110, 10);
  host.handle_event(platform::PointerCancel {});
  require(!c->pressed() && event_count(events, "c", "left_released") == 0, "捕获取消不模拟松开");
}

/** 控件移动、浮层穿透和空白区域回退都不依赖鼠标移动。 */
void test_stationary_overlay_hit() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto &host = root.host();
  auto *base = new Probe("base", events, &root);
  base->set_geometry(0, 0, 200, 100);
  host.on_pointer_motion(40, 30);
  auto *panel = new Probe("panel", events);
  panel->set_geometry(0, 0, 200, 100);
  auto *inner = new Probe("inner", events, panel);
  inner->set_geometry(0, 0, 20, 20);
  panel->set_hit_test_mode(HitTestMode::ChildrenOnly);
  host.add_overlay(panel);
  host.arrange_overlays();
  require(base->is_mouse_target(), "穿透空白区域");
  inner->move(30, 20);
  host.arrange_overlays();
  require(inner->is_mouse_target() && !base->hovered(), "静止时控件移入指针");
  require(event_count(events, "inner", "move") == 0, "重新命中不伪造移动");
  panel->set_hit_test_mode(HitTestMode::SelfOnly);
  host.arrange_overlays();
  require(panel->is_mouse_target() && !inner->hovered(), "仅命中自身");
  panel->set_hit_test_mode(HitTestMode::Ignore);
  host.arrange_overlays();
  require(base->is_mouse_target(), "忽略整棵子树");
  base->set_visible(false);
  host.arrange_overlays();
  require(!base->hovered() && root.is_mouse_target(), "隐藏后恢复入口命中");
}

/** 验证分层、锚点跟随、自动翻转和各类关闭策略。 */
void test_overlay_policy() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 100);
  auto &host = root.host();
  auto *anchor = new Probe("anchor", events, &root);
  anchor->set_geometry(0, 0, 20, 20);
  auto *popup = new Probe("popup", events);
  popup->set_fixed_size(60, 30);
  int dismissed = 0;
  host.add_overlay(
    popup,
    { .anchor = anchor,
      .placement = Placement::Top,
      .gap = 4,
      .dismiss_on_outside_press = true,
      .dismiss_on_escape = true,
      .dismiss_on_focus_lost = true,
      .consume_outside_press = true,
      .on_dismiss = [&] {
        ++dismissed;
      } }
  );
  auto *lower = new Widget;
  host.add_overlay(lower, { .layer = OverlayLayer::Notification });
  host.arrange_overlays();
  require(
    host.overlays().back() == popup && popup->x() == 0 && popup->y() == 24, "自动翻转并限制在窗口内"
  );
  anchor->move(80, 70);
  host.arrange_overlays();
  require(popup->x() == 60 && popup->y() == 36, "浮层跟随锚点");
  host.on_pointer_button(MouseButton::Left, true, 85, 75);
  host.on_pointer_button(MouseButton::Left, false, 85, 75);
  require(popup->visible(), "点击锚点不提前关闭");
  host.on_pointer_button(MouseButton::Left, true, 150, 75);
  require(!popup->visible() && !root.pressed() && dismissed == 1, "外部按下关闭并阻止点击穿透");
  host.show_overlay(popup);
  host.on_key_press(platform::Key::Escape, {});
  host.show_overlay(popup);
  host.on_focus_changed(false);
  require(!popup->visible() && dismissed == 3, "Esc 和失焦各关闭一次");
  host.show_overlay(popup);
  delete anchor;
  require(!popup->visible(), "锚点销毁后关闭浮层");
  auto *modal = new Probe("modal", events);
  modal->set_geometry(10, 10, 30, 30);
  host.on_pointer_button(MouseButton::Left, true, 120, 80);
  root.grab_mouse();
  host.add_overlay(modal, { .modal = true });
  require(!root.pressed() && !root.has_mouse_grab(), "模态层出现时取消下层捕获");
  host.on_pointer_motion(120, 80);
  require(!root.hovered(), "模态层外部隔离底层");
  host.on_pointer_button(MouseButton::Left, true, 20, 20);
  require(modal->pressed() && !root.pressed(), "模态层内部不向底层冒泡");
}

/** 每个窗口只保留自己的顶层菜单，阴影不占用外部点击区域。 */
void test_context_menu_windows() {
  std::vector<Event> events;
  InputHost first("first", events), second("second", events);
  first.host().on_resize(400, 250);
  second.host().on_resize(400, 250);
  auto *a = new ContextMenu({ ContextMenuItem("A") }, &first);
  auto *b = new ContextMenu({ ContextMenuItem("B") }, &second);
  auto *c = new ContextMenu({ ContextMenuItem("C") }, &first);
  a->popup(40, 40);
  b->popup(40, 40);
  require(a->visible() && b->visible(), "不同窗口的菜单互不关闭");
  c->popup(40, 40);
  require(!a->visible() && c->visible() && b->visible(), "同一窗口的菜单互斥");
  first.host().on_pointer_motion(60, 60);
  first.host().on_pointer_motion(39, 60);
  require(c->visible(), "仅移出菜单不会关闭");
  first.host().on_pointer_button(MouseButton::Left, true, 39, 60);
  require(!c->visible() && !first.pressed() && b->visible(), "菜单阴影区域按下即关闭且不穿透");
}

/** 验证嵌套变换、裁剪范围和画布恢复，变换只影响绘制。 */
void test_transform_widget() {
  struct MatrixProbe final : Widget {
    using Widget::Widget;
    graphics::Matrix matrix; // 绘制时的累计变换

    /**
     * 记录子树实际使用的坐标系。
     * @param canvas 当前画布
     */
    void paint(graphics::Canvas *const canvas) override {
      matrix = canvas->total_matrix();
    }
  };

  Widget root;
  TestHost host(root);
  host.on_resize(400, 300);
  auto *const card = new Border(&root);
  card->set_geometry(20, 30, 100, 60);
  card->set_background(graphics::colors::red);
  card->set_clip_content(true);
  card->set_radius(8);
  auto *const inner = new TransformWidget<>(card);
  auto *const probe = new MatrixProbe(inner);
  probe->set_geometry(10, 5, 10, 10);
  auto *const sibling = new MatrixProbe(&root);
  sibling->set_geometry(2, 3, 10, 10);
  root.update_layout();
  host.present();
  card->set_visual_offset(10, -5);
  card->set_visual_scale(0.5f);
  inner->set_visual_rotation(90);
  require(host.needs_redraw() && !root.is_layout_dirty(), "变换只请求重绘");
  host.present();
  card->set_visual_scale(0.5f);
  card->set_visual_offset(10, -5);
  inner->set_visual_rotation(90);
  require(!host.needs_redraw(), "重复设置变换不请求重绘");

  graphics::Canvas canvas;
  canvas.begin(400, 300);
  root.render(&canvas);
  // 卡片中心平移到 (80, 55)，子项原点相对中心 (-40, -25)，顺时针旋转后缩小一半。
  require_near(probe->matrix.trans_x, 92.5f, "子项继承父级缩放和偏移");
  require_near(probe->matrix.trans_y, 35.f, "子项绕容器中心旋转");
  require_near(probe->matrix.skew_y, 0.5f, "子项坐标轴随变换旋转和缩放");
  require_near(sibling->matrix.trans_x, 2.f, "变换不影响后续兄弟控件");
  require_near(sibling->matrix.trans_y, 3.f, "兄弟控件使用原始坐标系");
  const auto quads = canvas.draw_list().quads();
  require(!quads.empty(), "卡片绘制背景");
  require_near(quads.front().clip_rect[0], 55.f, "裁剪左边界随卡片变换");
  require_near(quads.front().clip_rect[1], 40.f, "裁剪上边界随卡片变换");
}

/** 验证按钮切换状态时缩放可中断，命中仍使用原始布局。 */
void test_button_transform() {
  AnimationScope scope;
  Widget root;
  TestHost host(root);
  host.on_resize(400, 200);
  auto *const button = new Button("", &root);
  button->set_geometry(20, 20, 100, 60);
  const auto initial = button->style().normal;
  button->set_variant(ButtonVariant::Default);
  require(initial == button->style().normal, "新按钮与显式默认变体使用相同的主题样式");
  auto styles = button->style();
  styles.hovered.scale = 0.8f;
  styles.hovered.scale_duration = 100.f;
  styles.pressed.scale = 0.6f;
  button->set_style(styles);
  root.update_layout();
  host.on_pointer_motion(21, 21);
  scope.advance(50);
  require(button->visual_scale() > 0.8f && button->visual_scale() < 1.f, "悬停触发缩放过渡");
  host.on_pointer_button(MouseButton::Left, true, 21, 21);
  require(button->is_pressed(), "缩小后仍可按下原始边缘");
  require_near(button->visual_scale(), 0.6f, "按下立即应用新比例");
  require(!scope.has_animations(), "即时缩放取消悬停动画");
  host.on_pointer_button(MouseButton::Left, false, 21, 21);
  scope.finish();
  require_near(button->visual_scale(), 0.8f, "松开回到悬停比例");
  host.on_pointer_motion(200, 100);
  require_near(button->visual_scale(), 1.f, "移出恢复原始尺寸");
  require(!root.is_layout_dirty(), "按钮缩放不重新布局");
}

/** 不同宿主各自采样，监控窗口不会跟随滚动高频重绘。 */
void test_animation_per_window() {
  AnimationScope scope;
  std::vector<Event> events;
  InputHost a("a", events), b("b", events);
  float first = 0, second = 0;
  a.start_animation(0.f, 1.f, 100.f, &first);
  require(a.host().animating() && !b.host().animating(), "动画只唤醒所属窗口");
  b.start_animation(0.f, 1.f, 100.f, &second);
  profiling::frame_clock.now += 50000;
  animation_manager->update_for(&a.host());
  require(first > 0 && second == 0, "一轮采样不推进其他窗口");
  animation_manager->update_for(&b.host());
  require_near(first, second, "相同时间独立采样结果相同");
  scope.finish();
  require(!a.host().animating() && !b.host().animating(), "收尾后恢复按需绘制");
}

/** 采样回调中替换自身并移除其他动画，下一轮只执行新动画。 */
void test_animation_lifetime() {
  AnimationScope scope;
  std::vector<Event> events;
  InputHost root("root", events);
  auto *child = new Probe("child", events);
  float value = 0;
  child->start_animation(0.f, 1.f, 100.f, &value);
  root.add_widget(child);
  require(root.host().animating(), "挂载控件时接管构造期动画");
  child->remove_this();
  require(!scope.has_animations(), "移除控件时立即停止成员动画");
  dispatcher.process_pending();

  struct Replacement {
    int calls = 0;
    float *other = nullptr;

    void apply(float v) {
      if (++calls != 1) {
        return;
      }
      animation_manager->cancel(other);
      animation_manager->start<&Replacement::apply>(v, 2.f, 100.f, this);
    }
  } replacement { 0, &value };

  animation_manager->start<&Replacement::apply>(0.f, 1.f, 100.f, &replacement);
  animation_manager->start(0.f, 1.f, 100.f, &value);
  scope.advance(50);
  require(
    replacement.calls == 1 && value == 0 && scope.has_animations(),
    "回调替换与取消不会执行过期的动画"
  );
  scope.finish();
  require(replacement.calls == 2 && !scope.has_animations(), "下一帧完成替换后的动画");
}

/** 静止指针在滚动结束后切换到新的行，未产生额外移动事件。 */
void test_scroll_stationary_hover() {
  AnimationScope scope;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 160, 80);
  auto *area = new ScrollArea(&root);
  area->set_geometry(0, 0, 160, 80);
  for (int i = 0; i < 5; ++i) {
    (new Probe(std::to_string(i), events, area))->set_fixed_height(40);
  }
  root.update_layout();
  auto &host = root.host();
  host.on_pointer_motion(10, 10);
  host.on_pointer_axis(10, 10, 0, -1);
  scope.finish();
  host.arrange_overlays();
  require(
    event_count(events, "0", "leave") == 1 && event_count(events, "1", "enter") == 1
      && !event_count(events, "1", "move"),
    "滚动后的悬停跟随当前歌曲行"
  );
}

static_assert(std::invocable<dsl::BorderNode, dsl::TextNode>);
static_assert(!std::invocable<dsl::BorderNode, dsl::TextNode, dsl::TextNode>);
static_assert(!std::invocable<dsl::BorderNode, std::vector<dsl::Create>>);

/** 多源表达式、静态覆盖、临时表达式的生命周期。 */
void test_dark_scheme() {
  const auto saved = theme::theme();
  theme::set_theme(theme::light_theme());
  int changes = 0;
  bool dark = false;
  auto observer = views::dark_scheme().bind([&](bool value) {
    dark = value;
    ++changes;
  });
  require(!dark && changes == 1, "默认浅色模式");
  theme::set_theme(theme::dark_theme());
  require(dark && changes == 2, "跟随应用主题");
  auto adjusted = theme::dark_theme();
  adjusted.colors.page = 0xff223344;
  theme::set_theme(adjusted);
  require(changes == 2, "重复配色不会重复触发主题变体");
  theme::set_theme(theme::light_theme());
  require(!dark && changes == 3, "回到浅色");
  theme::set_theme(saved);
}

void test_record_expression() {
  struct Row {
    int id;
    std::string title;
    bool operator==(const Row &) const = default;
  };

  const auto fixed = views::record_expression<Row>(Row { 1, "第一首" });
  const auto forwarded = views::record_expression<Row>(fixed);
  require(&fixed.get() == &forwarded.get() && fixed.dependencies().empty(), "固定结构体只保留一份");

  Property<Row> row(Row { 2, "第二首" });
  const auto direct = views::record_expression<Row>(row.expression());
  require(&direct.get() == &row.get(), "原生属性不复制内容");
  Property<int> version(0);
  int evaluations = 0;
  {
    const auto computed = views::record_expression<Row>(version.map([&](int n) {
      ++evaluations;
      return Row { n, std::to_string(n) };
    }));
    int id = -1;
    std::string name;
    auto first = computed.bind([&](const Row &item) {
      id = item.id;
    });
    auto second = computed.bind([&](const Row &item) {
      name = item.title;
    });
    require(id == 0 && name == "0" && evaluations == 1, "多个字段共用一次计算");
    version = 3;
    require(id == 3 && name == "3" && evaluations == 2, "更新时先替换数据，后通知字段");
  }
  version = 4;
  require(evaluations == 2, "组件卸载后停止计算");
}

void test_dsl_expressions() {
  Property<bool> logged_in, loading;
  Property<int> count;
  Property<std::string> nickname("甲");
  Property<graphics::Color> color(0xff102030);
  Property<graphics::ImagePtr> picture;
  Widget root;
  Button *play = nullptr;
  Image *image = nullptr;
  Label *name = nullptr;
  int evaluations = 0;
  auto *box = dsl::mount_into(
    root,
    dsl::VBox(8)(
      dsl::Button("播放").enabled(logged_in && !loading && count > 0).ref(play),
      dsl::Label(nickname).visible(logged_in).color(color).ref(name),
      dsl::Label(count.map([&](const int value) {
        ++evaluations;
        return std::format("共 {} 首歌曲", value);
      })),
      dsl::Image().source(picture).ref(image),
      dsl::Label().visible(!logged_in).enabled(loading).enabled(true)
    )
  );
  require(!play->enabled() && !name->visible() && evaluations == 1, "初值回放一次");
  logged_in = true;
  require(name->visible() && !play->enabled() && !box->children().back()->visible(), "登录联动");
  count = 7;
  require(play->enabled() && evaluations == 2, "更新最右侧依赖");
  loading = true;
  require(!play->enabled(), "更新中间依赖");
  loading = false;
  require(play->enabled() && box->children().back()->enabled(), "固定值覆盖订阅");
  const auto width = name->desired_size().width;
  nickname = "更长的昵称";
  color = 0xff334455;
  require(name->desired_size().width > width, "标签订阅文本");
  picture = graphics::Image::from_rgba(3, 2, std::vector<std::uint8_t>(24, 255), true);
  require(image->desired_size().width == 3, "图片绑定更新");
  picture = nullptr;
  require(image->desired_size().width == 0, "清空图片");
  delete box;
  count = 8;
  require(evaluations == 2, "销毁后断开表达式");
  int notifications = 0;
  auto connection = ((count > 0) && (count < 10)).bind([&](bool) {
    ++notifications;
  });
  count = 11;
  require(notifications == 2, "同一输入只通知一次");

  Widget page;
  page.resize(120, 100);
  ScrollArea *area = nullptr;
  dsl::ScrollArea().ref(area)(dsl::VBox(6).padding(10)(dsl::Label("内容").ref(name))).mount(&page);
  page.update_layout();
  require(area->height() == 100 && name->x() == 10 && name->y() == 10, "滚动页面与内边距");
  Connection self;
  Signal<> nested;
  int calls = 0;
  self = nested.connect([&] {
    self.disconnect();
    if (++calls == 1) {
      nested.emit();
    }
  });
  nested.emit();
  require(calls == 1, "重入发射时忽略已断开的当前槽");
}

/** 验证重复挂载时成员槽按信号签名转发参数，双击快捷接口忽略参数。 */
void test_dsl_member_slots() {
  struct Item : Widget {
    using Widget::Widget;
    Signal<int> doubleClicked; // 双击时携带行号
    Signal<> finished;         // 无参事件
  };

  struct Receiver {
    int row = 0;   // 最近一次双击的行号
    int calls = 0; // 无参槽调用次数

    /**
     * 记录双击的行号。
     * @param index 行号
     */
    void select(const int index) {
      row = index;
    }

    /** 记录一次无参调用。 */
    void count() {
      ++calls;
    }
  };

  Receiver receiver;
  Widget root;
  auto create =
    dsl::Component<Item>()
      .on<&Item::doubleClicked, &Receiver::select>(&receiver)
      .on_double_click<&Receiver::count>(&receiver)
      .on<&Item::finished, &Receiver::count>(&receiver)
      .take();
  for (int i = 1; i <= 2; ++i) {
    auto *item = static_cast<Item *>(create(root));
    item->doubleClicked.emit(i);
    require(receiver.row == i && receiver.calls == 2 * i - 1, "双击分别转发行号和调用无参槽");
    item->finished.emit();
    require(receiver.calls == 2 * i, "每次挂载只连接一次无参槽");
  }
}

/** 验证嵌套分支工厂可重用，以及回调触发自身销毁。 */
void test_dsl_branches() {
  Property<bool> active;
  int created = 0;
  Widget root;
  Button *button = nullptr;
  auto *branch = dsl::mount_into(
    root,
    dsl::When(active)
      .then(
        dsl::VBox()(dsl::Component<Button>("关闭")
                      .ref(button)
                      .configure([&](Button &) {
                        ++created;
                      })
                      .on<&Button::clicked>([&] {
                        active = false;
                      }))
      )
      .otherwise(dsl::Label("等待"))
  );
  require(!created && branch->children().size() == 1, "只创建当前分支");
  for (int round = 1; round <= 3; ++round) {
    active = true;
    require(created == round && button->text() == "关闭", "重建嵌套组件与连接");
    button->clicked.emit();
    require(!active.get() && dynamic_cast<Label *>(branch->children().front()), "回调关闭自身分支");
  }
  Property<int> key;
  int mounts = 0;
  auto *keyed = dsl::mount_into(root, dsl::Keyed(key, [&] {
                                  ++mounts;
                                  return dsl::Label(std::to_string(key.get())).take();
                                }));
  key = 0;
  require(mounts == 1, "相同键保留组件状态");
  key = 1;
  require(
    mounts == 2 && keyed->children().size() == 1
      && static_cast<Label *>(keyed->children().front())->text() == "1",
    "键变化重新创建组件"
  );
  dispatcher.process_pending();
  Property<int> page;
  auto *pages = dsl::mount_into(
    root,
    dsl::Switch(page).keep_alive()(
      dsl::Case(0, dsl::Button("首页")), dsl::Case(1, dsl::Label("详情"))
    )
  );
  auto *home = pages->children().front();
  page = 1;
  require(!home->visible() && pages->children().size() == 2, "保留隐藏页面");
  page = 0;
  require(home == pages->children().front() && home->visible(), "返回时复用页面");
  page = 2;
  require(
    !pages->visible() && !home->visible() && !pages->children().back()->visible(), "无匹配页面"
  );
}

/** 横向滚动保留内容自然宽度，两个滚动条互相预留空间。 */
void test_scroll_axes() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 200);
  auto *area = new ScrollArea(&root);
  area->set_geometry(0, 0, 100, 100);
  auto *content = new Probe("content", events, area);
  content->set_min_size(240, 95);
  area->set_axes(ScrollAxes::Horizontal);
  area->set_reset_key("one.vue");
  area->layout_children();
  require_near(area->max_scroll_x(), 140, "水平滚动范围");
  require_near(area->max_scroll(), 0, "仅水平滚动");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  animation.finish();
  require_near(area->scroll_offset_x(), 40, "普通滚轮浏览长行");
  area->set_axes(ScrollAxes::Both);
  area->layout_children();
  require_near(area->max_scroll_x(), 152, "纵向滚动条占用宽度");
  require_near(area->max_scroll(), 7, "横向滚动条占用高度");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, -1, -1);
  animation.finish();
  require_near(area->scroll_offset_x(), 80, "水平滚轮累积");
  require_near(area->scroll_offset(), 7, "双向滚动限制垂直偏移");
  root.send_mouse_event(MouseEventType::LeftPressed, 40, 94);
  require(area->is_thumb_dragging(), "双向滚动时命中水平滑块");
  root.send_mouse_event(MouseEventType::Move, 180, 120);
  require_near(area->scroll_offset_x(), area->max_scroll_x(), "拖出右边界后停在行尾");
  require_near(area->scroll_offset(), 7, "水平拖动保持垂直偏移");
  root.send_mouse_event(MouseEventType::LeftReleased, 180, 120);
  require(!area->is_thumb_dragging(), "视口外松手结束水平拖动");
  events.clear();
  root.send_mouse_event(MouseEventType::LeftPressed, 10, 10);
  const auto press = std::ranges::find_if(events, [](const Event &event) {
    return event.name == "content" && event.type == "left_pressed";
  });
  require(press != events.end(), "双向滚动后可以点击内容");
  require(press->position == yuri::graphics::Point::make(162, 17), "命中坐标同时包含两个轴的偏移");
  root.send_mouse_event(MouseEventType::LeftReleased, 10, 10);
  area->set_reset_key("one.vue");
  require_near(area->scroll_offset_x(), 152, "文档未切换时保留水平偏移");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 1, 1);
  area->set_reset_key("two.vue");
  animation.finish();
  require_near(area->scroll_offset_x(), 0, "切换文档取消滚动动画并回到行首");
  require_near(area->scroll_offset(), 0, "切换文档回到第一行");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, -1, -1);
  animation.finish();
  require_near(area->scroll_offset_x(), 40, "切换文档后从零开始滚动");
  area->resize(300, 200);
  area->layout_children();
  require_near(area->scroll_offset_x(), 0, "窗口增大后复位水平偏移");
  require_near(area->scroll_offset(), 0, "窗口增大后复位垂直偏移");
}

/** 共用输入的动态按钮样式只刷新一次，未命中的字段应当回退到当前主题。 */
void test_button_appearance_binding() {
  Property<int> page(0);
  Property<bool> highlighted(false);
  Button button("目录");
  int calls = 0;
  auto binding = views::bind_button_appearance(
    button,
    std::array { page == 1, page == 2, views::value_expression(highlighted.expression()) },
    [&calls](const auto &active) {
      ++calls;
      views::ButtonAppearance result;
      if (active[0]) {
        result.background = 0xff001122u;
        result.padding = layout::Insets(12.f);
      }
      if (active[1]) {
        result.font_size = 24.f;
      }
      if (active[2]) {
        result.background = 0xff334455u;
      }
      return result;
    }
  );
  require(calls == 1, "挂载只回放一次");
  button.update_layout();
  page.set(3);
  require(calls == 2 && !button.is_layout_dirty(), "相同外观跳过布局");
  page.set(1);
  require(calls == 3 && button.style().disabled.background == 0xff001122u, "共享输入只刷新一次");
  highlighted.set(true);
  require(button.style().hovered.background == 0xff334455u, "后匹配的规则覆盖前面的背景");
  button.set_variant(ButtonVariant::Primary);
  require(button.style().pressed.background == 0xff334455u, "切换变体保留覆盖值");
  page.set(2);
  highlighted.set(false);
  const auto expected = make_button_styles(ButtonVariant::Primary, theme::theme());
  require(button.style().normal.padding == expected.normal.padding, "撤销内边距覆盖");
  require(button.style().hovered.background == expected.hovered.background, "恢复悬停背景");
  require_near(button.style().pressed.font_size, 24.f, "保留生效的字号");
  binding = Scope {};
  page.set(1);
  require(calls == 6, "释放绑定后断开全部订阅");
}

/** 下标主键允许原文重复，保留空行与末尾的换行。 */
void test_indexed_lines() {
  Widget root;
  auto lines = views::split_text("同一行\n\n同一行\n", "\n");
  require(lines.size() == 4 && lines[1].empty() && lines[3].empty(), "空行保持原位");
  auto *list = dsl::mount_into(
    root,
    dsl::ForEach(std::move(lines))
      .key([](const std::string &, const std::size_t index) {
        return index;
      })
      .item([](const std::string &text, const std::size_t index) {
        return dsl::Label(std::format("{} {}", index + 1, text));
      })
  );
  require(list->children().size() == 4, "重复的行不能合并");
  require(static_cast<Label *>(list->children()[2])->text() == "3 同一行", "行号和文本分开计算");
}

/** 重排时按键复用已有控件，更新同键内容。 */
void test_dsl_lists() {
  KeyedRepeater list([](Widget &parent) {
    return new Widget(&parent);
  });
  list.set_keys({ 1, 2, 3 });
  auto *three = list.item(3);
  auto *one = list.item(1);
  list.set_keys({ 3, 1, 2 });
  require(list.children()[0] == three && list.children()[1] == one, "重排保留控件身份");
  list.set_keys({ 3, 3, 4 });
  require(list.size() == 2 && !list.item(1) && list.children()[0] == three, "主键去重与删除");

  struct Record {
    std::string id; // 主键
    int value;      // 行数据
    bool operator==(const Record &) const = default;
  };

  Property<std::vector<Record>> rows({ { "A", 1 }, { "B", 2 } });
  Widget root;
  auto *items =
    dsl::mount_into(root, dsl::ForEach(rows).key(&Record::id).item([](const Record &row) {
      return dsl::Button(std::to_string(row.value));
    }));
  auto *b = items->children()[1];
  rows = { { "B", 2 }, { "A", 3 } };
  require(
    items->children()[0] == b && static_cast<Button *>(items->children()[1])->text() == "3",
    "字符串键重排并刷新变更行"
  );
  rows.update([](auto &data) {
    data.push_back({ "C", 4 });
  });
  require(items->children().size() == 3 && items->children().front() == b, "追加时复用已有行");
  rows = std::vector<Record> {};
  require(items->children().empty(), "清空列表");
}

/** 一万条记录只挂载视口和预加载范围内的行。 */
void test_dsl_lazy_column() {
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 300);
  std::vector<int> data(10000);
  std::iota(data.begin(), data.end(), 0);
  Property<std::vector<int>> rows(std::move(data));
  int created = 0;
  int requests = 0;
  ScrollArea *area = nullptr;
  dsl::mount_into(
    root,
    dsl::LazyColumn(rows)
      .ref(area)
      .item_height(20)
      .overscan(4)
      .key(std::identity {})
      .item([&](const int value) {
        ++created;
        return dsl::Button(std::to_string(value));
      })
      .on_reach_end([&] {
        ++requests;
      })
  );
  area->set_geometry(0, 0, 200, 200);
  area->update_layout();
  auto &visible = area->children().front()->children().front()->children().front()->children();
  require(created == 14 && visible.size() == 14, "首屏十行和四行预加载");
  require(area->max_scroll() == 199800 && visible[1]->y() == 20, "总滚动范围和固定行高");
  root.send_mouse_event(MouseEventType::LeftPressed, 194, 10);
  root.send_mouse_event(MouseEventType::Move, 194, 98);
  require(visible.size() == 18 && created == 32, "中间视口上下各四行");
  root.send_mouse_event(MouseEventType::Move, 194, 500);
  root.send_mouse_event(MouseEventType::LeftReleased, 194, 500);
  require(
    visible.size() == 14 && static_cast<Button *>(visible.back())->text() == "9999", "拖至末尾"
  );
  area->layout_children();
  dispatcher.process_pending();
  require(requests == 1, "同次触底只请求一页");
  rows = { 0, 1, 2 };
  area->update_layout();
  require(area->scroll_offset() == 0 && visible.size() == 3, "缩短数据后夹紧偏移并重新布局");
  delete area;
  dispatcher.process_pending();
  require(requests == 1, "销毁列表后取消待处理请求");
}

/** 分页按即将到达的视口预取，追加内容不能改变滚动位置或重复挂载现有行。 */
void test_lazy_column_prefetch() {
  AnimationScope animation;
  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 300, 300);
  Property<std::vector<int>> rows;
  const auto append = [&](int count) {
    rows.update([&](auto &values) {
      const auto start = values.size();
      values.resize(start + count);
      std::iota(values.begin() + start, values.end(), static_cast<int>(start));
    });
  };
  append(30);
  int created = 0;
  int requests = 0;
  ScrollArea *area = nullptr;
  dsl::mount_into(
    root,
    dsl::LazyColumn(rows)
      .ref(area)
      .item_height(20)
      .overscan(2)
      .prefetch(6)
      .key(std::identity {})
      .item([&](const int value) {
        ++created;
        return dsl::Button(std::to_string(value));
      })
      .on_reach_end([&] {
        ++requests;
      })
  );
  area->set_geometry(0, 0, 200, 200);
  area->update_layout();
  dispatcher.process_pending();
  require(created == 12 && !requests, "预取行不进入首屏挂载范围");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -6);
  animation.finish();
  dispatcher.process_pending();
  require(requests == 0 && area->scroll_offset() == 240.f, "阈值外不请求下一页");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -1);
  animation.advance(16);
  dispatcher.process_pending();
  require(requests == 1 && area->scroll_offset() < 260.f, "按滚轮目标在视口到达前发出一次预取");
  area->layout_children();
  dispatcher.process_pending();
  require(requests == 1, "连续布局不重复请求");
  const auto before = area->scroll_offset();
  const auto old_rows = created;
  append(20);
  area->update_layout();
  require(area->scroll_offset() == before && area->max_scroll() == 800.f, "新页仅扩展滚动范围");
  require(old_rows == created, "追加视口外数据复用所有挂载行");
  animation.finish();
  require_near(area->scroll_offset(), 280.f, "预取返回不打断滚轮动画");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -4);
  animation.finish();
  require_near(area->scroll_offset(), 440.f, "跨过上一页末尾无需再次触发滚动");

  area->set_reset_key("drag");
  root.send_mouse_event(MouseEventType::LeftPressed, 194, 10);
  root.send_mouse_event(MouseEventType::Move, 194, 88);
  const float held = area->scroll_offset();
  require(held > 0.f && held < area->max_scroll(), "滚动条在拖动中");
  append(50);
  area->update_layout();
  root.send_mouse_event(MouseEventType::Move, 194, 88);
  require_near(area->scroll_offset(), held, "拖动中追加一页，指针不动时保持当前行");
  root.send_mouse_event(MouseEventType::Move, 194, 89);
  require(area->scroll_offset() > held && area->scroll_offset() < held + 15.f, "拖动延续当前行");
  root.send_mouse_event(MouseEventType::Move, 194, 198);
  root.send_mouse_event(MouseEventType::Move, 194, 45);
  root.send_mouse_event(MouseEventType::LeftReleased, 194, 45);
  dispatcher.process_pending();
  require(requests == 1, "拖到末尾后立即回拉，取消尚未分发的预取");

  area->set_reset_key("short");
  rows = { 0, 1, 2, 3, 4 };
  area->update_layout();
  dispatcher.process_pending();
  require(requests == 2, "不足一屏时自动补页");
  append(5);
  area->update_layout();
  dispatcher.process_pending();
  require(requests == 3, "短页追加后仍在预取范围，继续请求");
  append(8);
  area->update_layout();
  dispatcher.process_pending();
  require(requests == 3 && area->scroll_offset() == 0.f, "余量足够时停止补页");
  root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -3);
  animation.finish();
  area->set_reset_key("cancel");
  dispatcher.process_pending();
  require(requests == 3, "离开阈值时取消尚未分发的预取");
}

/** 相同滚轮输入下，分页到达不能改变任何一帧的滚动轨迹。 */
void test_lazy_column_continuous() {
  const auto trace = [](const bool paged) {
    AnimationScope animation;
    std::vector<Event> events;
    InputHost root("root", events);
    root.set_geometry(0, 0, 300, 550);
    Property<std::vector<int>> rows;
    const auto append = [&](int count) {
      rows.update([&](auto &values) {
        const auto start = values.size();
        values.resize(start + count);
        std::iota(values.begin() + start, values.end(), static_cast<int>(start));
      });
    };
    append(paged ? 25 : 75);
    int frame = 0;
    int response = -1;
    int requests = 0;
    ScrollArea *area = nullptr;
    dsl::mount_into(
      root,
      dsl::LazyColumn(rows)
        .ref(area)
        .item_height(64)
        .overscan(3)
        .prefetch(12)
        .key(std::identity {})
        .item([](const int value) {
          return dsl::Label(std::to_string(value));
        })
        .on_reach_end([&] {
          require(response == -1, "同页只能有一个请求在途");
          response = frame + 12; // 延迟 192 毫秒，期间继续滚动。
          ++requests;
        })
    );
    area->set_geometry(0, 0, 260, 516);
    area->update_layout();
    std::array<float, 176> offsets {};
    for (auto &offset : offsets) {
      if (frame < 160 && frame % 4 == 0) {
        root.send_mouse_event(MouseEventType::Wheel, 20, 20, 0, -2);
      }
      if (response == frame) {
        response = -1;
        append(5);
        area->update_layout();
      }
      animation.advance(16);
      dispatcher.process_pending();
      offset = area->scroll_offset();
      ++frame;
    }
    require(requests == (paged ? 10 : 0) && rows.get().size() == 75, "按需连续追加十个短页");
    require_near(offsets.back(), 3200.f, "连续滚轮输入无丢失");
    return offsets;
  };
  const auto baseline = trace(false);
  const auto paged = trace(true);
  require(baseline == paged, "跨页时每帧的滚动位置与一次加载全部数据相同");
}

/** 验证嵌套视口的裁剪、命中、捕获及锚点坐标。 */
void test_view_box() {
  std::vector<Event> events;
  Widget root;
  TestHost host(root);
  host.on_resize(400, 250);
  host.on_scale_changed(1.5f);
  auto *outer = new ViewBox(&root);
  outer->set_geometry(20, 10, 300, 200);
  outer->set_design_size(100, 100);
  auto *inner = new ViewBox(outer);
  inner->set_design_size(50, 25);
  inner->set_stretch(Stretch::Fill);
  auto *probe = new Probe("content", events, inner);
  root.update_layout();
  require(outer->desired_size() == graphics::Size { 100, 100 }, "设计尺寸参与测量");
  require(probe->width() == 50 && probe->height() == 25, "嵌套子树使用独立设计尺寸");
  host.on_pointer_motion(40, 50);
  require(events.empty(), "居中留白不命中内容");
  host.on_pointer_motion(110, 50);
  host.on_pointer_axis(110, 50, 1, -2);
  host.on_pointer_button(MouseButton::Left, true, 110, 50);
  host.on_pointer_motion(310, 50);
  host.on_pointer_button(MouseButton::Left, false, 310, 50);
  require_events(
    events,
    {
      { "content", "enter", { 10, 5 } },
      { "content", "move", { 10, 5 } },
      { "content", "wheel", { 1, -2 } },
      { "content", "left_pressed", { 10, 5 } },
      { "content", "leave", { 60, 5 } },
      { "content", "move", { 60, 5 } },
      { "content", "left_released", { 60, 5 } },
    }
  );
  require(host.cursor_position() == graphics::Point { 310, 50 }, "窗口始终记录逻辑坐标");

  auto *overlay = new Widget;
  host.add_overlay(overlay, { .anchor = probe, .placement = Placement::Cover });
  host.arrange_overlays();
  require(
    overlay->hit_test_bounds() == graphics::Rect::make_xywh(70, 10, 200, 200),
    "浮层跟随嵌套变换后的锚点"
  );
  host.hide_overlay(overlay);
  outer->set_stretch(Stretch::UniformToFill);
  root.update_layout();
  host.arrange_overlays();
  require(probe->hovered(), "调整适配方式后重新命中静止指针");
  host.on_pointer_motion(330, 50);
  require(!probe->hovered(), "超出容器的部分不能命中");
  outer->set_stretch(Stretch::FitHeight);
  root.update_layout();
  require(inner->width() == 150 && inner->height() == 100, "固定高度时宽度按比例变化");
  outer->set_geometry(20, 10, 0, 0);
  root.update_layout();
  require(inner->local_bounds().is_empty(), "零尺寸视口清空子布局");
  outer->set_design_size(0, 0);
  require(outer->desired_size() == graphics::Size { 50, 25 }, "重置后按子控件测量");
  bool rejected = false;
  try {
    outer->set_design_size(100, 0);
  } catch (const std::invalid_argument &) {
    rejected = true;
  }
  require(rejected, "拒绝不完整的设计尺寸");

  delete outer;
  ViewBox *box = nullptr;
  dsl::Layers()(
    dsl::ViewBox().design_size(100, 60).stretch(Stretch::None).ref(box)(dsl::Button("原尺寸")),
    dsl::Label("窗口坐标").fixed_size(50, 20).align(layout::Alignment::TopRight)
  )
    .mount(&root);
  root.update_layout();
  require(
    box->content_transform().map_point(0, 0) == graphics::Point { 150, 95 }, "原尺寸模式居中显示"
  );
  host.on_resize(200, 100);
  root.update_layout();
  require(
    box->content_transform().map_point(0, 0) == graphics::Point { 50, 20 }, "窗口尺寸变化后重新居中"
  );
  require(root.children().back()->x() == 150, "兄弟控件不受设计坐标影响");
}

/** 同时验证按宽度缩放、图层布局、嵌套按钮、滑杆、拖柄和模态浮层。 */
void test_dsl_touch_controls() {
  Widget root;
  TestHost host(root);
  host.on_resize(400, 200);
  Widget *design = nullptr;
  Property<float> value { .25f };
  Property<bool> open;
  int clicks = 0;
  bool cancelled = false;
  float distance = 0;
  dsl::ViewBox()
    .design_size(800, 300)
    .stretch(Stretch::FitWidth)(dsl::Layers().ref(design)(
      dsl::Border()
        .clip_content()
        .radius(20)
        .background(0xff123456)
        .padding(12)(dsl::Image()
                       .image(vertical_gradient(0xff123456, 0xff654321))
                       .opacity(.34f)
                       .fixed_size(40, 60)
                       .center()),
      dsl::Button("")
        .content(dsl::Label("点击").center())
        .fixed_size(120, 80)
        .align(layout::Alignment::TopRight)
        .on_click([&] {
          ++clicks;
        }),
      dsl::Slider(
        value,
        [&](const float next) {
          value = next;
        }
      )
        .fixed_size(400, 60)
        .center(),
      dsl::Component<DragHandle>(10.f)
        .fixed_size(100, 100)
        .configure([](DragHandle &handle) {
          handle.set_activation_height(50);
        })
        .on<&DragHandle::dragged>([&](const float offset) {
          distance = offset;
        })
        .on<&DragHandle::finished>([&](const bool cancel) {
          cancelled = cancel;
        })
    ))
    .mount(&root);
  root.update_layout();
  require(root.width() == 400 && root.height() == 200, "窗口根控件保持逻辑尺寸");
  require(design->width() == 800 && design->height() == 400, "设计宽度按纵横比换算高度");
  require(design->children()[1]->x() == 680, "上层按钮按设计坐标居右");
  const auto *const picture = design->children()[0]->children().front();
  require(picture->x() == 380 && picture->y() == 170, "图片在卡片内边距区域居中");
  const auto button = [&](const float left, const float top, const bool pressed) {
    host.handle_event(platform::PointerButton { left, top, platform::MouseButton::Left, pressed });
  };
  button(365, 20, true);
  button(365, 20, false);
  require(clicks == 1, "缩放后的复合按钮只触发一次");
  button(200, 100, true);
  host.handle_event(platform::PointerMotion { 250, 100 });
  require(value.get() == .75f, "滑杆按本地坐标更新");
  host.handle_event(platform::PointerCancel {});
  require(value.get() == .25f, "取消后滑杆回滚到初始值");
  button(10, 10, true);
  host.handle_event(platform::PointerMotion { 13, 10 });
  require(distance == 0, "小于拖柄阈值的位移不产生拖动");
  host.handle_event(platform::PointerMotion { 90, 10 });
  host.handle_event(platform::PointerCancel {});
  require(distance == 160 && cancelled, "拖柄跨越边界仍能跟踪与取消");
  distance = 0;
  cancelled = false;
  button(10, 40, true);
  host.handle_event(platform::PointerMotion { 90, 10 });
  button(90, 10, false);
  require(distance == 0, "从拖柄指定区域外开始的移动不激活拖动");
  button(10, 10, true);
  host.handle_event(platform::PointerMotion { 90, 10 });
  host.on_focus_changed(false);
  require(distance == 160 && cancelled, "窗口失焦时取消正在进行的拖动");
  host.on_focus_changed(true);
  const auto amount = combine(value, open, [](const float progress, const bool active) {
    return active ? 0.f : progress * 100.f;
  });
  require(amount.get() == 25.f, "组合表达式保留非布尔返回值");
  dsl::Popup(open)
    .placement(Placement::Cover)
    .modal()
    .dismiss_on_escape()
    .content(dsl::Label("浮层"))
    .install(root);
  open = true;
  auto *const dialog = host.overlay_for(root, OverlayLayer::Modal);
  require(dialog && dialog->width() == 400 && dialog->height() == 200, "模态浮层覆盖窗口内容区");
  open = false;
  require(!dialog->visible(), "属性可关闭模态浮层");
  open = true;
  host.on_key_press(platform::Key::Escape, {});
  require(host.overlays().size() == 1 && !open.get(), "复用弹层并响应 Esc");
}

/** 通过窗口实际路由验证浮层的打开、关闭与销毁。 */
void test_dsl_overlays() {
  std::vector<Event> events;
  InputHost root("root", events);
  auto &host = root.host();
  host.on_resize(400, 250);
  root.set_geometry(0, 0, 400, 250);
  Property<bool> open;
  int chosen = 0;
  auto *anchor = dsl::mount_into(
    root,
    dsl::IconButton("")
      .tooltip("下一首")
      .popup(
        dsl::Popup(open)
          .placement(Placement::Top)
          .gap(8)
          .dismiss_on_escape()
          .dismiss_on_outside_press()
          .content(dsl::Label("音量").fixed_size(60, 30))
      )
      .context_menu(
        dsl::Menu(
          dsl::MenuItem("播放").on_click([&] {
            ++chosen;
          }),
          dsl::MenuSeparator(),
          dsl::MenuItem("评论")
        )
      )
  );
  anchor->set_geometry(80, 90, 60, 32);
  host.on_pointer_motion(90, 100);
  auto *tip = host.overlay_for(*anchor, OverlayLayer::Tooltip);
  require(tip && tip->visible(), "悬停显示提示");
  host.on_pointer_motion(300, 180);
  require(!tip->visible(), "离开隐藏提示");
  open = true;
  auto *popup = host.overlay_for(*anchor, OverlayLayer::Popup);
  require(popup && popup->visible() && popup->y() == 52, "弹窗按锚点定位");
  host.on_key_press(platform::Key::Escape, {});
  require(!open.get() && !popup->visible(), "Esc 回写开关");
  open = true;
  host.on_pointer_button(MouseButton::Left, true, 300, 180);
  host.on_pointer_button(MouseButton::Left, false, 300, 180);
  require(!open.get() && !popup->visible(), "外部按下回写开关");
  host.on_pointer_button(MouseButton::Right, true, 90, 100);
  host.on_pointer_button(MouseButton::Right, false, 90, 100);
  auto *menu = host.overlay_for(*anchor, OverlayLayer::Menu);
  require(menu && menu->visible(), "右键创建菜单");
  host.on_pointer_button(MouseButton::Left, true, 110, 120);
  host.on_pointer_button(MouseButton::Left, false, 110, 120);
  require(chosen == 1 && !menu->visible(), "选择菜单项");
  host.on_pointer_button(MouseButton::Right, true, 90, 100);
  host.on_pointer_button(MouseButton::Right, false, 90, 100);
  host.on_pointer_button(MouseButton::Left, true, 110, 146);
  host.on_pointer_button(MouseButton::Left, false, 110, 146);
  require(chosen == 1, "分隔线不执行菜单动作");
  delete anchor;
  require(host.overlays().empty(), "锚点回收后同步摘除全部浮层");
  dispatcher.process_pending();
}

/** 菜单与布局分离，打开时才生成条目并读取这一次的回调。 */
void test_lazy_context_menu() {
  std::vector<Event> events;
  InputHost root("root", events);
  auto &host = root.host();
  host.on_resize(400, 250);
  root.set_geometry(0, 0, 400, 250);
  int builds = 0;
  int selected = 0;
  auto *anchor = dsl::mount_into(root, dsl::HBox().context_menu(dsl::LazyMenu { [&] {
    const int version = ++builds;
    return dsl::Menu(
      dsl::MenuItem("下一首播放").on_click([&, version] {
        selected = version;
      }),
      dsl::MenuSeparator(),
      dsl::MenuItem(version < 3 ? "添加到喜欢" : "移出喜欢").on_click([&, version] {
        selected = -version;
      })
    );
  } }));
  anchor->set_geometry(0, 0, 400, 250);
  const auto open = [&] {
    host.on_pointer_button(MouseButton::Right, true, 391, 245);
    host.on_pointer_button(MouseButton::Right, false, 391, 245);
    return host.overlay_for(*anchor, OverlayLayer::Menu);
  };
  const auto choose = [&](Widget &menu, float offset) {
    host.on_pointer_button(MouseButton::Left, true, menu.x() + 20, menu.y() + offset);
    host.on_pointer_button(MouseButton::Left, false, menu.x() + 20, menu.y() + offset);
  };
  require(!builds && host.overlays().empty(), "挂载时不分配菜单");
  auto *menu = open();
  require(menu && menu->visible() && builds == 1 && !selected, "无左键回调的普通容器可以打开菜单");
  require(
    menu->x() + menu->width() <= 392 && menu->y() + menu->height() <= 246, "右下角菜单向左上翻转"
  );
  host.on_pointer_axis(menu->x() + 20, menu->y() + 24, 0, -2);
  require(menu->visible(), "菜单内滚动保持菜单打开");
  host.on_focus_changed(false);
  require(!menu->visible() && !selected, "失焦只关闭菜单");
  host.on_focus_changed(true);
  require(open() == menu && builds == 2, "重复打开时复用浮层");
  choose(*menu, 24);
  require(!menu->visible() && selected == 2, "即使标题未变也执行本次的回调");
  require(open() == menu && builds == 3, "标题变化时更新同一浮层");
  choose(*menu, 65);
  require(!menu->visible() && selected == -3, "分隔线后的操作使用当前行状态");
  for (int i = 0; i < 64; ++i) {
    open();
    host.handle_event(platform::KeyPress { platform::Key::Escape });
    host.handle_event(platform::KeyRelease { platform::Key::Escape });
  }
  require(host.overlays().size() == 1 && !menu->visible() && selected == -3, "反复开关不堆积菜单");
  delete anchor;
  require(host.overlays().empty(), "锚点回收时释放菜单");
  dispatcher.process_pending();
}

/** 读取 StyleBox 渲染出的首个图元颜色。 */
std::uint32_t style_first_color(ui::style::StyleBox &box) {
  graphics::Canvas canvas;
  canvas.begin(200.f, 80.f);
  box.render(&canvas);
  const auto quads = canvas.draw_list().quads();
  require(!quads.empty(), "样式背景没有产生图元");
  return quads.front().color;
}

/** 样式状态、过渡与关键帧动画离开 GPU 也能通过绘制列表验证。 */
void test_style_runtime() {
  const auto previous_now = profiling::frame_clock.now;

  struct Restore {
    std::uint64_t now;

    ~Restore() {
      profiling::frame_clock.now = now;
    }
  } restore { previous_now };

  struct MotionRestore {
    ~MotionRestore() {
      ui::style::set_prefers_reduced_motion(std::nullopt);
    }
  } motion_restore;

  std::vector<Event> events;
  InputHost root("root", events);
  root.set_geometry(0, 0, 200, 80);
  profiling::frame_clock.now = 1'000'000;

  auto *const box = new ui::style::StyleBox(&root);
  box->set_style(ui::style::build_style([](ui::style::Style &style) {
    style.normal().background(0xffff0000u).radius(10.0f);
    style.hover().background(0xff0000ffu).translate_y(-6.0f);
    style.active().background(0xff00ff00u);
    style.transition_background(
      ui::style::Transition {
        .duration_ms = 100.0f, .easing = ui::animation::CubicBezier::Linear() }
    );
  }));
  box->set_geometry(0, 0, 200, 80);

  require(style_first_color(*box) == 0xffff0000u, "默认状态背景为红色");

  root.send_mouse_event(MouseEventType::Move, 100, 40);
  require(style_first_color(*box) == 0xffff0000u, "过渡起始帧保持原背景");
  profiling::frame_clock.now += 50'000;
  animation_manager->update_for(frame_sink(*box));
  const auto mid = style_first_color(*box);
  require(
    graphics::color_alpha(mid) == 255 && graphics::color_red(mid) > 110
      && graphics::color_red(mid) < 145 && graphics::color_blue(mid) > 110
      && graphics::color_blue(mid) < 145 && graphics::color_green(mid) < 5,
    "背景过渡中途为红蓝混合"
  );
  profiling::frame_clock.now += 60'000;
  animation_manager->update_for(frame_sink(*box));
  require(style_first_color(*box) == 0xff0000ffu, "过渡完成后为悬停蓝色");

  root.send_mouse_event(MouseEventType::LeftPressed, 100, 40);
  profiling::frame_clock.now += 120'000;
  animation_manager->update_for(frame_sink(*box));
  require(style_first_color(*box) == 0xff00ff00u, "按下状态背景为绿色");
  root.send_mouse_event(MouseEventType::LeftReleased, 100, 40);
  root.send_mouse_event(MouseEventType::Leave, -2, -2);

  // 关键帧动画驱动变换；悬停暂停关键帧后由状态样式接管。
  profiling::frame_clock.now = 2'000'000;
  auto *const animated = new ui::style::StyleBox(&root);
  animated->set_style(ui::style::build_style([](ui::style::Style &style) {
    style.normal().background(0xff223344u);
    style.hover().translate_y(-6.0f).animation_paused(true);
    ui::style::Animation animation;
    animation.active = true;
    animation.duration_ms = 1000.0f;
    animation.iterations = -1;
    animation.easing = ui::animation::CubicBezier::Linear();
    animation.frames.push_back(
      ui::style::Keyframe {
        .offset = 0.0f, .transform = ui::style::Transform { .translate_y = 0.0f } }
    );
    animation.frames.push_back(
      ui::style::Keyframe {
        .offset = 0.5f, .transform = ui::style::Transform { .translate_y = -10.0f } }
    );
    animation.frames.push_back(
      ui::style::Keyframe {
        .offset = 1.0f, .transform = ui::style::Transform { .translate_y = 0.0f } }
    );
    style.add_animation(std::move(animation));
  }));
  animated->set_geometry(100, 0, 80, 40);

  auto animated_top = [&]() {
    graphics::Canvas canvas;
    canvas.begin(200.f, 80.f);
    animated->render(&canvas);
    const auto quads = canvas.draw_list().quads();
    require(!quads.empty(), "动画背景缺少图元");
    return quads.front().bounds[1];
  };
  require(animated_top() > -0.5f, "关键帧起始位移为零");
  profiling::frame_clock.now += 250'000;
  animation_manager->update_for(frame_sink(*animated));
  const float quarter = animated_top();
  require(quarter < -4.0f && quarter > -6.5f, "关键帧四分之一周期接近 -5");

  root.send_mouse_event(MouseEventType::Move, 120, 20);
  const float hovered = animated_top();
  require(hovered < -5.5f && hovered > -6.5f, "悬停后由状态样式位移 -6");
  profiling::frame_clock.now += 200'000;
  animation_manager->update_for(frame_sink(*animated));
  const float still_hovered = animated_top();
  require(std::abs(still_hovered - hovered) < 0.05f, "暂停期间关键帧不再推进");
  root.send_mouse_event(MouseEventType::Leave, -2, -2);

  // 减少动态效果时，过渡与关键帧都直接禁用。
  ui::style::set_prefers_reduced_motion(true);
  profiling::frame_clock.now = 3'000'000;
  auto *const calm = new ui::style::StyleBox(&root);
  calm->set_style(ui::style::build_style([](ui::style::Style &style) {
    style.normal().background(0xffff0000u);
    style.hover().background(0xff0000ffu).translate_y(-6.0f);
    style.transition_background(
      ui::style::Transition {
        .duration_ms = 500.0f, .easing = ui::animation::CubicBezier::Linear() }
    );
    style.disable_transition_on_reduced_motion(true);
    style.disable_animation_on_reduced_motion(true);
    ui::style::Animation animation;
    animation.active = true;
    animation.duration_ms = 1000.0f;
    animation.iterations = -1;
    animation.frames.push_back(
      ui::style::Keyframe {
        .offset = 0.0f, .transform = ui::style::Transform { .translate_y = 0.0f } }
    );
    animation.frames.push_back(
      ui::style::Keyframe {
        .offset = 0.5f, .transform = ui::style::Transform { .translate_y = -10.0f } }
    );
    style.add_animation(std::move(animation));
  }));
  calm->set_geometry(0, 0, 80, 40);
  root.send_mouse_event(MouseEventType::Move, 20, 20);
  require(style_first_color(*calm) == 0xff0000ffu, "减少动态效果时过渡立即到位");
}

struct TestCase {
public:
  std::string_view id;   // 命令行选择用例时使用的稳定标识
  std::string_view name; // 日志中显示的测试目的
  void (*run)();         // 用例入口
};

constexpr std::array kTestCases {
  TestCase { "view_box", "嵌套缩放与浮层坐标", test_view_box },
  TestCase { "dsl_touch_controls", "设计坐标与触摸组件", test_dsl_touch_controls },
  TestCase { "dark_scheme", "明暗主题变体", test_dark_scheme },
  TestCase { "record_expression", "结构体属性", test_record_expression },
  TestCase { "dsl_expressions", "属性表达式", test_dsl_expressions },
  TestCase { "dsl_member_slots", "组件成员槽", test_dsl_member_slots },
  TestCase { "dsl_branches", "条件分支", test_dsl_branches },
  TestCase { "button_appearance_binding", "动态按钮样式", test_button_appearance_binding },
  TestCase { "dsl_lists", "列表同步", test_dsl_lists },
  TestCase { "dsl_lazy_column", "虚拟列表", test_dsl_lazy_column },
  TestCase { "lazy_column_prefetch", "虚拟列表分页预取", test_lazy_column_prefetch },
  TestCase { "lazy_column_continuous", "虚拟列表连续滚动", test_lazy_column_continuous },
  TestCase { "dsl_overlays", "声明式浮层", test_dsl_overlays },
  TestCase { "lazy_context_menu", "延迟右键菜单", test_lazy_context_menu },
  TestCase { "live_path_invalidation", "分发中摘除和显式捕获取消", test_live_path_invalidation },
  TestCase { "stationary_overlay_hit", "静止指针与穿透", test_stationary_overlay_hit },
  TestCase { "context_menu_windows", "多窗口菜单互斥和外部关闭", test_context_menu_windows },
  TestCase { "overlay_policy", "浮层定位和关闭策略", test_overlay_policy },
  TestCase { "animation_lifetime", "回调内取消、替换和控件析构", test_animation_lifetime },
  TestCase { "scroll_stationary_hover", "滚动中的静止悬停", test_scroll_stationary_hover },
  TestCase { "transform_widget", "控件子树视觉变换", test_transform_widget },
  TestCase { "button_transform", "按钮状态缩放", test_button_transform },
  TestCase { "animation_per_window", "动画按窗口采样", test_animation_per_window },
  TestCase { "press_without_move", "无移动直接按下及嵌套坐标", test_press_without_move },
  TestCase { "overlap_and_visibility", "重叠层级与隐藏后的命中", test_overlap_and_visibility },
  TestCase { "independent_capture", "不同目标的左右键独立捕获", test_independent_capture },
  TestCase { "unmatched_and_outside", "未配对松开及入口边界", test_unmatched_and_outside_events },
  TestCase { "content_coordinates", "内容偏移与视口裁剪", test_content_coordinates },
  TestCase { "clear_hover_tree", "清理隐藏后代及重新进入", test_clear_hover_tree },
  TestCase { "destroyed_capture", "销毁单个捕获目标", test_destroyed_capture },
  TestCase { "scroll_area_drag", "滑块拖动、上下限和移出后松开", test_scroll_area_drag },
  TestCase { "scroll_axes", "横向和双向滚动", test_scroll_axes },
  TestCase { "indexed_lines", "源码分行与下标主键", test_indexed_lines },
  TestCase { "covered_button_release", "按钮按下后被覆盖时取消点击", test_covered_button_release },
  TestCase { "window_overlay", "窗口覆盖层的持有、命中与移除", test_window_overlay },
  TestCase { "input_entry_with_parent",
             "有父节点的控件作为输入入口",
             test_input_entry_with_parent },
  TestCase { "hover_lifecycle", "进入、移动、离开及重复通知", test_hover_lifecycle },
  TestCase { "nested_branch_transition", "嵌套兄弟分支的切换顺序", test_nested_branch_transition },
  TestCase { "hit_boundaries", "矩形边界、小数坐标、外边距和零尺寸", test_hit_boundaries },
  TestCase { "hidden_branch_and_host", "隐藏父分支和隐藏入口的过滤", test_hidden_branch_and_host },
  TestCase { "geometry_and_stacking",
             "静止鼠标下几何与绘制顺序变化",
             test_geometry_and_stacking_changes },
  TestCase { "button_lifecycles", "左右键配对、重复按下和窗口外松开", test_button_lifecycles },
  TestCase { "shared_capture_orders",
             "同目标捕获去重及两种松开顺序",
             test_shared_capture_release_orders },
  TestCase { "window_leave_capture",
             "窗口离开和重新进入时保持捕获",
             test_window_leave_preserves_capture },
  TestCase { "hidden_capture_release", "隐藏捕获分支仍能配对松开", test_hidden_capture_release },
  TestCase { "capture_coordinate_changes",
             "捕获后的几何及内容坐标变化",
             test_capture_coordinate_changes },
  TestCase { "destroyed_capture_subtree",
             "销毁整段捕获子树后继续交互",
             test_destroyed_capture_subtree },
  TestCase { "wheel_deltas_and_order",
             "滚轮双轴、符号、小数及回调顺序",
             test_wheel_deltas_and_order },
  TestCase { "wheel_during_capture", "按键捕获期间按 hover 路由滚轮", test_wheel_during_capture },
  TestCase { "wheel_gaps_and_outside", "空白区域和窗口外的滚轮", test_wheel_gaps_and_outside },
  TestCase { "nested_content_wheel", "多层内容偏移下的滚轮分发", test_nested_content_wheel },
  TestCase { "scroll_area_wheel_limits",
             "真实滚动方向、边界与连续输入",
             test_scroll_area_wheel_limits },
  TestCase { "scroll_area_wheel_animation",
             "滚轮滚动的逐帧过渡、反向与拖动终止",
             test_scroll_area_wheel_animation },
  TestCase { "scroll_area_without_overflow",
             "无溢出内容的滚轮处理",
             test_scroll_area_without_overflow },
  TestCase { "button_click_lifecycle",
             "真实按钮点击、移回和禁用行为",
             test_button_click_lifecycle },
  TestCase { "navigation_view", "侧栏导航、页面切换和分隔条捕获", test_navigation_view },
  TestCase { "text_pixel_alignment", "界面字体 hinting 和设备像素对齐", test_text_pixel_alignment },
  TestCase { "svg_device_rendering", "SVG 设备像素对齐和矢量缩放", test_svg_device_rendering },
  TestCase { "image_node", "图片节点的来源、圆角与通用属性", test_image_node },
  TestCase { "scroll_area_stretch_width", "滚动内容随视口拉伸", test_scroll_area_stretch_width },
  TestCase { "scroll_area_padding_and_spacing",
             "滚动区域的内边距、间距和宽度分配",
             test_scroll_area_padding_and_spacing },
  TestCase { "scroll_area_scrollbar_gutter",
             "滚动条槽与内容绘制和命中隔离",
             test_scroll_area_scrollbar_gutter },
  TestCase { "vbox_constrained_desired_height",
             "顶部对齐布局的尺寸约束",
             test_vbox_constrained_desired_height },
  TestCase { "vbox_stretch_yields_height",
             "滚动视口优先让出高度",
             test_vbox_stretch_yields_height },
  TestCase { "stack_layout_show", "堆叠布局按位置和指针切换子控件", test_stack_layout_show },
  TestCase { "stack_layout_measure", "堆叠布局的期望尺寸", test_stack_layout_measure },
  TestCase { "stack_layout_remove_child",
             "移除子控件后的当前子控件",
             test_stack_layout_remove_child },
  TestCase { "stack_node", "堆叠节点的挂载与初始子节点", test_stack_node },
  TestCase { "property_notify", "属性的订阅、通知与去重", test_property_notify },
  TestCase { "property_thread_hop", "非 UI 线程赋值投递到 UI 线程", test_property_thread_hop },
  TestCase { "dsl_property_binding", "节点的属性绑定与自动断开", test_dsl_property_binding },
  TestCase { "plain_widgets_skip_mouse",
             "纯 Widget 不参与鼠标分发",
             test_plain_widgets_skip_mouse },
  TestCase { "handled_press_stops",
             "已处理的按下不再向外传播",
             test_handled_press_stops_propagation },
  TestCase { "extra_buttons", "中键与侧键的独立按下状态", test_extra_buttons },
  TestCase { "grab_mouse", "显式捕获指针", test_grab_mouse },
  TestCase { "drag_handle_capture", "拖柄按下后独占指针直到松开", test_drag_handle_capture },
  TestCase { "wheel_chains", "嵌套滚动区域的滚轮衔接", test_wheel_chains_to_outer_scroll_area },
  TestCase { "cursor_follows_hover", "指针形状由悬停路径决定", test_cursor_follows_hover },
  TestCase { "cursor_updates_without_path_change",
             "悬停路径不变时 set_cursor 立即生效",
             test_cursor_updates_without_path_change },
  TestCase { "splitter_cursor_only_near_handle",
             "分隔条只在靠近或拖动时使用调整指针",
             test_splitter_cursor_only_near_handle },
  TestCase { "state_changes_request_redraw",
             "只有鼠标状态变化才请求重绘",
             test_mouse_state_changes_request_redraw },
  TestCase { "destroy_inside_callback",
             "控件在自己的回调里销毁或脱离",
             test_destroy_inside_own_callback },
  TestCase { "detached_subtree", "摘除子树后不再接收事件", test_detached_subtree_leaves_router },
  TestCase { "platform_event_mapping", "宿主对平台事件的映射", test_platform_event_mapping },
  TestCase { "dispatcher_wakes",
             "其他线程投递任务唤醒事件循环",
             test_dispatcher_wakes_from_other_thread },
  TestCase { "async_lifetime", "控件异步任务的生命周期", test_async_lifetime },
  TestCase { "coroutine_task", "控件协程调度和取消", test_coroutine_task },
  TestCase { "animation_redraw",
             "动画向所属宿主请求重绘",
             test_animation_requests_redraw_for_host },
  TestCase { "animation_cancelled", "宿主销毁时取消动画", test_animation_cancelled_with_host },
  TestCase { "style_runtime", "样式状态、过渡与关键帧动画", test_style_runtime },
}; // 不依赖窗口或 GPU 的鼠标与滚轮回归用例

} // namespace

/**
 * 运行测试并打印逐项结果；单项失败后继续，最终返回非零状态。
 * @param argc 命令行参数数量
 * @param argv 支持 --list 列举用例及 --case 标识 单独运行一个用例
 * @return 全部通过时为 0，用例失败为 1，参数错误为 2
 */
extern "C++" int main(const int argc, char **argv) {
  yuri::Log::useStdError().store(true);
  if (argc == 2 && std::string_view(argv[1]) == "--list") {
    for (const auto &test : kTestCases) {
      yuri::info("{}：{}", test.id, test.name);
    }
    return 0;
  }
  std::string_view selected;
  if (argc != 1) {
    if (argc != 3 || std::string_view(argv[1]) != "--case") {
      yuri::error("参数错误");
      yuri::warn("用法：mouse_dispatch_test [--list | --case 用例标识]");
      return 2;
    }
    selected = argv[2];
    const bool exists = std::ranges::any_of(kTestCases, [&](const TestCase &test) {
      return test.id == selected;
    });
    if (!exists) {
      yuri::error("未找到用例：{}，使用 --list 查看可用用例", selected);
      return 2;
    }
  }

  const auto suite_start = std::chrono::steady_clock::now();
  const auto total = selected.empty() ? kTestCases.size() : std::size_t { 1 };
  std::size_t completed = 0;
  TestContext totals;
  std::vector<std::string_view> failures;
  yuri::info("========== 鼠标与滚轮测试开始：共 {} 项 ==========", total);
  for (const auto &test : kTestCases) {
    if (!selected.empty() && test.id != selected) {
      continue;
    }
    context = {};
    const auto start = std::chrono::steady_clock::now();
    yuri::info("[开始 {}/{}] {}：{}", ++completed, total, test.id, test.name);
    try {
      test.run();
    } catch (const std::exception &error) {
      failures.push_back(test.id);
      yuri::error("[失败] {}：{}", test.id, error.what());
    } catch (...) {
      failures.push_back(test.id);
      yuri::error("[失败] {}：未知异常", test.id);
    }
    const double elapsed =
      std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    const bool passed = failures.empty() || failures.back() != test.id;
    yuri::info(
      "[{}] {}：{} 个断言，{} 次输入，{} 次探针回调，耗时 {:.3f} ms",
      passed ? "通过" : "未通过",
      test.id,
      context.checks,
      context.inputs,
      context.events,
      elapsed
    );
    totals.checks += context.checks;
    totals.inputs += context.inputs;
    totals.events += context.events;
  }
  const double elapsed =
    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - suite_start)
      .count();
  yuri::info(
    "========== 测试结束：通过 {}，失败 {}，总计 {}，耗时 {:.3f} ms ==========",
    completed - failures.size(),
    failures.size(),
    completed,
    elapsed
  );
  yuri::info(
    "累计：{} 个断言，{} 次输入，{} 次探针回调", totals.checks, totals.inputs, totals.events
  );
  for (const auto id : failures) {
    yuri::error("失败用例可单独重跑：mouse_dispatch_test --case {}", id);
  }
  return failures.empty() ? 0 : 1;
}
