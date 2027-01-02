//
// Wayland 平台后端（waylandpp 实现）。
// 本模块是第三方屏障：waylandpp 与 xkbcommon 只出现在全局模块片段里，对外只导出 connect()。
// 全部类都不导出，上层通过 yuri.platform 的抽象接口使用后端。
//
module;
#include <poll.h>
#include <sys/eventfd.h>
#include <unistd.h>
#include <wayland-client.hpp>
#include <wayland-cursor.hpp>
#include <xkbcommon/xkbcommon.h>
#include <yuri_wayland_protocols.hpp>

export module yuri.platform.wayland;

import std;
import yuri.platform;
import yuri.utils;

namespace yuri::platform::wayland {

using ::wayland::array_t;
using ::wayland::buffer_t;
using ::wayland::callback_t;
using ::wayland::compositor_t;
using ::wayland::cursor_image_t;
using ::wayland::cursor_shape_device_v1_shape;
using ::wayland::cursor_shape_device_v1_t;
using ::wayland::cursor_shape_manager_v1_t;
using ::wayland::cursor_t;
using ::wayland::cursor_theme_t;
using ::wayland::display_t;
using ::wayland::fractional_scale_manager_v1_t;
using ::wayland::fractional_scale_v1_t;
using ::wayland::keyboard_key_state;
using ::wayland::keyboard_keymap_format;
using ::wayland::keyboard_t;
using ::wayland::output_transform;
using ::wayland::output_t;
using ::wayland::pointer_axis;
using ::wayland::pointer_button_state;
using ::wayland::pointer_t;
using ::wayland::read_intent;
using ::wayland::region_t;
using ::wayland::registry_t;
using ::wayland::seat_capability;
using ::wayland::seat_t;
using ::wayland::shm_t;
using ::wayland::surface_t;
using ::wayland::viewport_t;
using ::wayland::viewporter_t;
using ::wayland::xdg_surface_t;
using ::wayland::xdg_toplevel_resize_edge;
using ::wayland::xdg_toplevel_state;
using ::wayland::xdg_toplevel_t;
using ::wayland::xdg_wm_base_t;
using ::wayland::zxdg_decoration_manager_v1_t;
using ::wayland::zxdg_toplevel_decoration_v1_mode;
using ::wayland::zxdg_toplevel_decoration_v1_t;

constexpr std::uint32_t kCompositorVersion =
  5; // waylandpp 自带的 wl_surface 绑定止于 v5，更高版本的事件它无法派发
constexpr std::uint32_t kShellVersion = 6;  // xdg_wm_base 绑定上限
constexpr std::uint32_t kSeatVersion = 8;   // wl_seat 绑定上限，v8 起指针滚轮带 value120 事件
constexpr std::uint32_t kOutputVersion = 4; // wl_output 绑定上限
constexpr double kAxisStep = 120.0;         // 滚轮一档对应的离散刻度
constexpr float kScaleStep = 120.f;         // 分数缩放的首选比例以 120 分之一为单位
constexpr int kCursorSize = 24;             // 光标主题的基准尺寸（逻辑像素）
constexpr auto kAppId = "yuri";             // 窗口的应用标识，合成器用它匹配窗口规则

class WaylandDisplay;
class WaylandWindow;
class WaylandSeat;

/** 按 xkbcommon 的引用计数释放对象的删除器。 */
template <typename T, void (*Destroy)(T *)>
struct XkbDelete {
  /**
   * 释放对象，空指针不做任何事。
   * @param object 待释放的对象
   */
  void operator()(T *object) const noexcept {
    if (object != nullptr) {
      Destroy(object);
    }
  }
};

using XkbContextPtr =
  std::unique_ptr<xkb_context, XkbDelete<xkb_context, xkb_context_unref>>; // 键盘上下文
using XkbKeymapPtr =
  std::unique_ptr<xkb_keymap, XkbDelete<xkb_keymap, xkb_keymap_unref>>; // 键盘映射
using XkbStatePtr =
  std::unique_ptr<xkb_state, XkbDelete<xkb_state, xkb_state_unref>>; // 修饰键与布局状态

/**
 * 把 Linux 输入协议里的按键码转换为鼠标按键。
 * @param button wl_pointer.button 携带的按键码
 * @return 对应的鼠标按键，不认识的按键返回空
 */
constexpr std::optional<MouseButton> mouse_button_from_linux(const std::uint32_t button) noexcept {
  switch (button) {
    case 0x110: return MouseButton::Left;
    case 0x111: return MouseButton::Right;
    case 0x112: return MouseButton::Middle;
    case 0x113: return MouseButton::Extra1;
    case 0x114: return MouseButton::Extra2;
    default: return std::nullopt;
  }
}

/**
 * 把框架的指针形状转换为 cursor-shape 协议的形状。
 * @param shape 框架的指针形状
 * @return cursor-shape 协议的形状
 */
constexpr cursor_shape_device_v1_shape to_cursor_shape(const CursorShape shape) noexcept {
  switch (shape) {
    case CursorShape::IBeam: return cursor_shape_device_v1_shape::text;
    case CursorShape::Crosshair: return cursor_shape_device_v1_shape::crosshair;
    case CursorShape::Hand: return cursor_shape_device_v1_shape::pointer;
    case CursorShape::HResize: return cursor_shape_device_v1_shape::ew_resize;
    case CursorShape::VResize: return cursor_shape_device_v1_shape::ns_resize;
    case CursorShape::ResizeNWSE: return cursor_shape_device_v1_shape::nwse_resize;
    case CursorShape::ResizeNESW: return cursor_shape_device_v1_shape::nesw_resize;
    case CursorShape::Move: return cursor_shape_device_v1_shape::move;
    case CursorShape::NotAllowed: return cursor_shape_device_v1_shape::not_allowed;
    case CursorShape::Arrow: break;
  }
  return cursor_shape_device_v1_shape::_default;
}

/**
 * 返回指针形状在光标主题里的名称，与 CSS cursor 的取值一致。
 * @param shape 框架的指针形状
 * @return 光标主题里的名称
 */
constexpr std::string_view cursor_theme_name(const CursorShape shape) noexcept {
  switch (shape) {
    case CursorShape::IBeam: return "text";
    case CursorShape::Crosshair: return "crosshair";
    case CursorShape::Hand: return "pointer";
    case CursorShape::HResize: return "ew-resize";
    case CursorShape::VResize: return "ns-resize";
    case CursorShape::ResizeNWSE: return "nwse-resize";
    case CursorShape::ResizeNESW: return "nesw-resize";
    case CursorShape::Move: return "move";
    case CursorShape::NotAllowed: return "not-allowed";
    case CursorShape::Arrow: break;
  }
  return "default";
}

/**
 * 把框架的窗口边缘转换为 xdg-shell 的缩放边缘。
 * @param edge 框架的窗口边缘
 * @return xdg-shell 的缩放边缘
 */
constexpr xdg_toplevel_resize_edge to_resize_edge(const ResizeEdge edge) noexcept {
  switch (edge) {
    case ResizeEdge::Top: return xdg_toplevel_resize_edge::top;
    case ResizeEdge::Bottom: return xdg_toplevel_resize_edge::bottom;
    case ResizeEdge::Left: return xdg_toplevel_resize_edge::left;
    case ResizeEdge::TopLeft: return xdg_toplevel_resize_edge::top_left;
    case ResizeEdge::BottomLeft: return xdg_toplevel_resize_edge::bottom_left;
    case ResizeEdge::Right: return xdg_toplevel_resize_edge::right;
    case ResizeEdge::TopRight: return xdg_toplevel_resize_edge::top_right;
    case ResizeEdge::BottomRight: return xdg_toplevel_resize_edge::bottom_right;
    case ResizeEdge::None: break;
  }
  return xdg_toplevel_resize_edge::none;
}

/**
 * 把逻辑尺寸换算为帧缓冲像素数，避免浮点误差使结果少一个像素。
 * @param size 逻辑尺寸
 * @param scale 内容缩放
 * @return 帧缓冲像素数，至少为 1
 */
constexpr std::uint32_t scaled_size(const std::uint32_t size, const float scale) noexcept {
  return std::max(
    1u, static_cast<std::uint32_t>(std::ceil(static_cast<float>(size) * scale - 1e-3f))
  );
}

/**
 * 从文件描述符读出全部内容，读完或出错后关闭描述符。
 * @param fd 文件描述符
 * @param size 内容长度
 * @return 读到的内容
 */
std::string read_fd(const int fd, const std::size_t size) {
  // 发送方共享同一个文件偏移，它读回校验后偏移可能停在末尾，先回到开头
  ::lseek(fd, 0, SEEK_SET);
  std::string content(size, '\0');
  std::size_t offset = 0;
  while (offset < content.size()) {
    const auto received = ::read(fd, content.data() + offset, content.size() - offset);
    if (received <= 0) {
      break;
    }
    offset += static_cast<std::size_t>(received);
  }
  ::close(fd);
  content.resize(offset);
  return content;
}

/**
 * xdg-shell 顶层窗口。合成器的首次配置到达之前不允许提交帧缓冲，
 * 所以 show() 之后要等 configure 事件被处理，is_ready() 才为真。
 */
class WaylandWindow final : public NativeWindow {
public:
  /**
   * 创建未显示的顶层窗口。
   * @param display 所属连接
   * @param desc 窗口描述
   * @param handler 事件接收者，必须比窗口活得久
   */
  WaylandWindow(WaylandDisplay &display, const WindowDesc &desc, WindowHandler &handler);

  /** 从连接注销并销毁协议对象，顺序为装饰、分数缩放、视口、顶层窗口、表面。 */
  ~WaylandWindow() override;

  void show() override;
  void hide() override;
  void close() override;
  void set_title(std::string_view title) override;
  void set_size_limits(std::uint32_t min_width, std::uint32_t min_height) override;
  void set_content_size(std::uint32_t width, std::uint32_t height) override;
  [[nodiscard]] std::tuple<int, int, int, int> native_bounds() const override;
  void set_input_region(std::span<const InputRect> rects) override;
  [[nodiscard]] bool is_visible() const noexcept override;
  [[nodiscard]] bool is_focused() const noexcept override;
  [[nodiscard]] bool is_ready() const noexcept override;
  [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> content_size() const noexcept override;
  [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> pixel_size() const noexcept override;
  [[nodiscard]] float scale() const noexcept override;
  void set_cursor(CursorShape shape) override;
  void request_frame() override;
  void begin_move(std::uint32_t serial) override;
  void begin_resize(ResizeEdge edge, std::uint32_t serial) override;
  [[nodiscard]] NativeWindowHandle native_handle() const noexcept override;

  /**
   * 向宿主投递一个窗口事件。
   * @param event 窗口事件
   */
  void dispatch(const WindowEvent &event) {
    handler_.handle_event(event);
  }

  /**
   * 指针进入窗口：记下座席，开始拖动或缩放窗口时需要用到它。
   * @param seat 指针所在的座席
   */
  void pointer_entered(const WaylandSeat &seat);

  /**
   * 座席被移除后不再用它拖动或缩放窗口。
   * @param seat 被移除的座席
   */
  void forget_seat(const WaylandSeat &seat) noexcept;

private:
  friend class WaylandDisplay; // 连接按表面查找窗口，并在缩放变化时刷新光标
  friend class WaylandSeat;    // 座席投递事件并读取窗口想要的指针形状

  /**
   * 处理 xdg_surface 的配置：确认后应用待定的尺寸与状态。
   * @param serial 配置序号
   */
  void handle_configure(std::uint32_t serial);

  /** 重新计算缩放，并把它写入表面（视口或整数缓冲缩放）。 */
  void apply_scale();

  /** 在合成器上撤下帧缓冲；再次显示前必须等新的配置。 */
  void unmap();

  WaylandDisplay &display_;                  // 所属连接
  WindowHandler &handler_;                   // 事件接收者
  surface_t surface_;                        // 窗口表面
  xdg_surface_t xdg_surface_;                // 表面的 xdg-shell 角色
  xdg_toplevel_t toplevel_;                  // 顶层窗口
  viewport_t viewport_;                      // 分数缩放使用的视口
  fractional_scale_v1_t fractional_scale_;   // 分数缩放协商
  zxdg_toplevel_decoration_v1_t decoration_; // 窗口装饰协商
  callback_t frame_callback_;                // 帧回调，帧显示后回传 FramePresented
  WaylandSeat *last_seat_ = nullptr;         // 最近一次进入窗口的指针所属座席
  std::vector<output_t> entered_outputs_;    // 窗口所在的输出，整数缩放的回退来源
  std::uint32_t width_ = 0;                  // 内容宽度（逻辑像素）
  std::uint32_t height_ = 0;                 // 内容高度（逻辑像素）
  std::uint32_t pixel_width_ = 0;            // 帧缓冲宽度（像素）
  std::uint32_t pixel_height_ = 0;           // 帧缓冲高度（像素）
  std::uint32_t min_width_ = 0;              // 最小内容宽度
  std::uint32_t min_height_ = 0;             // 最小内容高度
  std::uint32_t pending_width_ = 0;          // 合成器给出的内容宽度，0 表示由客户端决定
  std::uint32_t pending_height_ = 0;         // 合成器给出的内容高度
  float scale_ = 1.f;                        // 内容缩放
  float preferred_scale_ = 0.f;              // 合成器给出的首选缩放，0 表示尚未告知
  CursorShape cursor_ = CursorShape::Arrow;  // 窗口想要的指针形状
  bool resizable_ = true;                    // 是否允许调整大小
  bool visible_ = false;                     // 是否请求显示
  bool configured_ = false;                  // 是否已确认合成器的配置，可以提交帧缓冲
  bool focused_ = false;                     // 是否处于激活状态
  bool pending_focused_ = false;             // 配置里给出的激活状态
};

/**
 * 一个指针设备的光标。合成器支持 cursor-shape 协议时直接请求形状，
 * 否则从光标主题加载位图，用单独的表面显示。
 */
class WaylandCursor final {
public:
  /**
   * 为指针设备创建光标。
   * @param display 所属连接
   * @param pointer 指针设备
   */
  WaylandCursor(WaylandDisplay &display, const pointer_t &pointer);

  /**
   * 记录想要的指针形状；指针停在本连接的窗口上时立即生效。
   * @param shape 指针形状
   */
  void set_shape(CursorShape shape);

  /**
   * 指针进入窗口，随后可以提交光标。
   * @param serial 进入事件的序号
   */
  void enter(std::uint32_t serial);

  /** 指针离开窗口，之后不再提交光标。 */
  void leave() noexcept;

  /**
   * 记录按键事件的序号；它比进入序号新，提交光标时使用。
   * @param serial 按键事件的序号
   */
  void button(std::uint32_t serial) noexcept;

  /**
   * 内容缩放变化后按新尺寸重新加载主题位图。
   * @param scale 新的缩放
   */
  void set_scale(float scale);

  /** 把当前形状提交给合成器；指针不在窗口上或形状未变时不做任何事。 */
  void apply();

private:
  WaylandDisplay &display_;                // 所属连接
  pointer_t pointer_;                      // 指针设备
  cursor_shape_device_v1_t shape_device_;  // cursor-shape 协议的光标设备
  surface_t surface_;                      // 主题位图所在的光标表面
  std::optional<cursor_theme_t> theme_;    // 光标主题，首次需要位图时加载
  CursorShape shape_ = CursorShape::Arrow; // 想要的指针形状
  std::uint32_t serial_ = 0;               // 最近一次进入或按键事件的序号
  int scale_ = 1;                          // 加载主题时使用的整数缩放
  bool hovered_ = false;                   // 指针是否停在本连接的窗口上
};

/**
 * 一个座席的指针和键盘。指针事件按帧缓冲：同一帧内的多次移动只保留最后的位置，
 * 交付顺序固定为位置、按键、滚轮。指针离开窗口后，按住按键期间事件继续发给原窗口。
 */
class WaylandSeat final {
public:
  /**
   * 绑定座席并创建它具备的输入设备。
   * @param display 所属连接
   * @param seat 座席对象
   * @param name 注册表里的全局名
   */
  WaylandSeat(WaylandDisplay &display, seat_t seat, std::uint32_t name);

  /** 释放指针、键盘和 xkbcommon 状态。 */
  ~WaylandSeat();

  /**
   * 指针所在窗口的形状变化后重新提交光标。
   * @param window 形状变化的窗口
   */
  void refresh_cursor(const WaylandWindow &window);

  /**
   * 内容缩放变化后重新加载光标主题。
   * @param scale 新的缩放
   */
  void cursor_scale_changed(float scale);

private:
  friend class WaylandDisplay; // 连接创建座席
  friend class WaylandWindow;  // 窗口开始拖动或缩放时使用座席

  /** 同一帧内缓冲的一个按键事件。 */
  struct ButtonEvent {
    std::uint32_t serial;       // 事件序号
    std::uint32_t button;       // Linux 输入协议里的按键码
    pointer_button_state state; // 按下或松开
  };

  /**
   * 按座席能力创建或释放指针设备和光标。
   * @param capabilities 座席当前的能力
   */
  void update_pointer(const seat_capability &capabilities);

  /**
   * 按座席能力创建或释放键盘设备。
   * @param capabilities 座席当前的能力
   */
  void update_keyboard(const seat_capability &capabilities);

  /** 把这一帧缓冲的指针事件按固定顺序交给窗口。 */
  void flush_frame();

  /**
   * 读取合成器下发的键盘映射并重建 xkbcommon 状态。
   * @param format 映射格式
   * @param fd 存放映射的文件描述符，读完后关闭
   * @param size 映射长度
   */
  void handle_keymap(keyboard_keymap_format format, int fd, std::uint32_t size);

  /**
   * 翻译并投递一次按键。
   * @param key Linux 键码
   * @param state 按下或松开
   */
  void handle_key(std::uint32_t key, keyboard_key_state state);

  /** 读取当前生效的修饰键。 */
  [[nodiscard]] Modifiers modifiers() const noexcept;

  WaylandDisplay &display_;                 // 所属连接
  seat_t seat_;                             // 座席对象
  pointer_t pointer_;                       // 指针设备
  std::unique_ptr<WaylandCursor> cursor_;   // 指针的光标
  WaylandWindow *pointer_focus_ = nullptr;  // 指针所在的窗口，空指针表示不在任何窗口上
  double x_ = 0.0;                          // 指针在窗口内的横坐标（逻辑像素）
  double y_ = 0.0;                          // 指针在窗口内的纵坐标
  bool moved_ = false;                      // 这一帧内是否有移动
  std::array<ButtonEvent, 4> buttons_ {};   // 这一帧内缓冲的按键事件
  std::size_t button_count_ = 0;            // 已缓冲的按键事件数量
  double axis_x_ = 0.0;                     // 这一帧内的水平滚动量（协议原值）
  double axis_y_ = 0.0;                     // 这一帧内的垂直滚动量（协议原值）
  double steps_x_ = 0.0;                    // 这一帧内的水平滚动刻度
  double steps_y_ = 0.0;                    // 这一帧内的垂直滚动刻度
  bool scrolled_ = false;                   // 这一帧内是否有滚轮事件
  bool discrete_ = false;                   // 合成器是否给出了离散刻度
  keyboard_t keyboard_;                     // 键盘设备
  WaylandWindow *keyboard_focus_ = nullptr; // 键盘焦点所在的窗口
  XkbContextPtr xkb_context_;               // 键盘上下文
  XkbKeymapPtr xkb_keymap_;                 // 当前键盘映射
  XkbStatePtr xkb_state_;                   // 修饰键与布局状态
  std::uint32_t name_;                      // 注册表里的全局名
};

/**
 * Wayland 连接：事件循环与原生窗口的来源。
 * 事件循环只轮询两个描述符：合成器连接和唤醒事件。读连接之前先声明读取意图，
 * 这样呈现帧时驱动在内部读取连接不会与本循环冲突。
 */
class WaylandDisplay final : public Display {
public:
  /** 连接合成器并绑定全局对象。 */
  WaylandDisplay();

  /** 关闭唤醒描述符并断开连接；全部窗口必须在此之前销毁。 */
  ~WaylandDisplay() override;

  bool poll() override;
  bool wait(std::optional<std::chrono::milliseconds> timeout) override;
  void wake() noexcept override;
  [[nodiscard]] bool is_alive() const noexcept override;
  [[nodiscard]] std::unique_ptr<NativeWindow>
  create_window(const WindowDesc &desc, WindowHandler &handler) override;

private:
  friend class WaylandWindow; // 窗口使用全局对象并回收帧回调
  friend class WaylandSeat;   // 座席按表面查找窗口
  friend class WaylandCursor; // 光标使用表面工厂、共享内存和光标形状管理器

  /** 注册表里的一个输出，整数缩放的回退来源。 */
  struct Output {
    output_t proxy;         // 输出对象
    std::uint32_t name = 0; // 注册表里的全局名
    std::int32_t scale = 1; // 输出的整数缩放
  };

  /**
   * 派发主队列里已排队的事件，并销毁派发期间作废的协议对象。
   * @return 是否处理了事件
   */
  bool dispatch_queued();

  /**
   * 发出连接上缓冲的全部请求。
   * @return 连接是否仍然可用
   */
  bool flush();

  /** 读空唤醒事件。 */
  void drain_wake() noexcept;

  /**
   * 处理一次读取：先派发已排队的事件，再按超时等待并读取新事件。
   * @param timeout_ms 最长等待的毫秒数，负值表示一直等待
   * @return 是否处理了事件
   */
  bool pump(int timeout_ms);

  /**
   * 读取输出当前的整数缩放。
   * @param output 目标输出
   * @return 整数缩放，输出已被移除时为 1
   */
  [[nodiscard]] std::int32_t output_scale(const output_t &output) const noexcept;

  /**
   * 按表面查找窗口。
   * @param surface 目标表面
   * @return 表面所属的窗口，不是本连接的表面时返回空指针
   */
  [[nodiscard]] WaylandWindow *window_for(const surface_t &surface) const noexcept;

  /**
   * 暂存一个已完成的帧回调，派发结束后再销毁。
   * @param callback 已完成的帧回调
   */
  void retire(callback_t callback);

  display_t display_;                               // 合成器连接
  registry_t registry_;                             // 全局对象注册表
  compositor_t compositor_;                         // 表面工厂
  xdg_wm_base_t wm_base_;                           // 顶层窗口协议
  shm_t shm_;                                       // 共享内存，光标主题位图使用
  viewporter_t viewporter_;                         // 视口，分数缩放时把帧缓冲映射到逻辑尺寸
  fractional_scale_manager_v1_t fractional_;        // 分数缩放协商
  cursor_shape_manager_v1_t cursor_shapes_;         // 合成器端光标形状
  zxdg_decoration_manager_v1_t decoration_;         // 窗口装饰协商
  std::vector<Output> outputs_;                     // 已绑定的输出
  std::vector<std::unique_ptr<WaylandSeat>> seats_; // 已绑定的座席
  std::vector<WaylandWindow *> windows_;            // 存活着的窗口
  std::vector<callback_t> retired_;                 // 派发期间作废的帧回调，派发结束后销毁
  int wake_fd_ = -1;                                // 唤醒事件描述符
  bool alive_ = true;                               // 连接是否仍然可用
};

} // namespace yuri::platform::wayland

export namespace yuri::platform::wayland {

/**
 * 连接 Wayland 合成器。
 * @return 平台连接
 * @throws std::runtime_error 无法连接合成器，或合成器缺少创建窗口所必需的协议
 */
[[nodiscard]] std::unique_ptr<Display> connect();

} // namespace yuri::platform::wayland

namespace yuri::platform::wayland {

// ---------------------------------------------------------------------------------------------
// WaylandWindow
// ---------------------------------------------------------------------------------------------

WaylandWindow::WaylandWindow(
  WaylandDisplay &display,
  const WindowDesc &desc,
  WindowHandler &handler
) :
  display_(display), handler_(handler), surface_(display.compositor_.create_surface()),
  xdg_surface_(display.wm_base_.get_xdg_surface(surface_)), toplevel_(xdg_surface_.get_toplevel()),
  width_(desc.width), height_(desc.height), resizable_(desc.hints.resizable) {
  pixel_width_ = scaled_size(width_, scale_);
  pixel_height_ = scaled_size(height_, scale_);

  xdg_surface_.on_configure() = [this](const std::uint32_t serial) {
    handle_configure(serial);
  };
  toplevel_.on_configure() =
    [this](const std::int32_t width, const std::int32_t height, const array_t states) {
      // 合成器给出的尺寸为 0 表示由客户端自己决定
      if (width > 0 && height > 0) {
        pending_width_ = static_cast<std::uint32_t>(width);
        pending_height_ = static_cast<std::uint32_t>(height);
      }
      pending_focused_ = false;
      for (const auto state : static_cast<std::vector<xdg_toplevel_state>>(states)) {
        pending_focused_ = pending_focused_ || state == xdg_toplevel_state::activated;
      }
    };
  toplevel_.on_close() = [this] {
    dispatch(CloseRequested {});
  };
  surface_.on_enter() = [this](output_t output) {
    entered_outputs_.push_back(std::move(output));
    apply_scale();
  };
  surface_.on_leave() = [this](const output_t &output) {
    std::erase_if(entered_outputs_, [&output](const output_t &entered) {
      return entered == output;
    });
    apply_scale();
  };

  if (display.viewporter_) {
    viewport_ = display.viewporter_.get_viewport(surface_);
  }
  if (display.fractional_) {
    fractional_scale_ = display.fractional_.get_fractional_scale(surface_);
    fractional_scale_.on_preferred_scale() = [this](const std::uint32_t scale) {
      preferred_scale_ = static_cast<float>(scale) / kScaleStep;
      apply_scale();
    };
  }
  if (display.decoration_) {
    decoration_ = display.decoration_.get_toplevel_decoration(toplevel_);
    // 没有装饰的窗口由应用自己绘制标题栏，向合成器声明由客户端负责装饰
    decoration_.set_mode(
      desc.hints.decorated ? zxdg_toplevel_decoration_v1_mode::server_side :
                             zxdg_toplevel_decoration_v1_mode::client_side
    );
  }
  if (!desc.hints.transparent) {
    // 不透明的窗口声明不透明区域，合成器可以跳过其下方的重绘
    region_t region = display.compositor_.create_region();
    region.add(
      0, 0, std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::max()
    );
    surface_.set_opaque_region(region);
  }

  toplevel_.set_title(std::string(desc.title));
  toplevel_.set_app_id(kAppId);
  set_size_limits(min_width_, min_height_);
  display.windows_.push_back(this);
}

WaylandWindow::~WaylandWindow() {
  std::erase(display_.windows_, this);
}

void WaylandWindow::show() {
  if (visible_) {
    return;
  }
  visible_ = true;
  configured_ = false;
  // 空提交请求合成器配置；首次配置到达后窗口才被映射，之后才能提交帧缓冲
  surface_.commit();
}

void WaylandWindow::hide() {
  if (!visible_) {
    return;
  }
  visible_ = false;
  unmap();
  if (focused_) {
    focused_ = false;
    dispatch(FocusChanged { false });
  }
}

void WaylandWindow::close() {
  // Wayland 没有关闭窗口的请求，由宿主收到 CloseRequested 后决定是否销毁窗口
  dispatch(CloseRequested {});
}

void WaylandWindow::set_title(const std::string_view title) {
  toplevel_.set_title(std::string(title));
}

void WaylandWindow::set_size_limits(const std::uint32_t min_width, const std::uint32_t min_height) {
  min_width_ = min_width;
  min_height_ = min_height;
  toplevel_.set_min_size(
    static_cast<std::int32_t>(min_width), static_cast<std::int32_t>(min_height)
  );
  // 上限为零表示不限制；不允许调整大小的窗口把上下限设成一样
  toplevel_.set_max_size(
    resizable_ ? 0 : static_cast<std::int32_t>(width_),
    resizable_ ? 0 : static_cast<std::int32_t>(height_)
  );
}

void WaylandWindow::set_content_size(const std::uint32_t width, const std::uint32_t height) {
  if (width == 0 || height == 0 || width == width_ && height == height_) {
    return;
  }
  // 浮动窗口按新的帧缓冲尺寸显示；由合成器决定尺寸的窗口会再用配置事件改回来
  width_ = width;
  height_ = height;
  pixel_width_ = scaled_size(width_, scale_);
  pixel_height_ = scaled_size(height_, scale_);
  // 不允许调整大小的窗口把上限跟着挪到新的尺寸
  if (!resizable_) {
    toplevel_.set_max_size(static_cast<std::int32_t>(width), static_cast<std::int32_t>(height));
  }
  dispatch(Resize { width_, height_ });
}

std::tuple<int, int, int, int> WaylandWindow::native_bounds() const {
  // Wayland 不向客户端透露窗口在屏幕上的位置
  return { 0, 0, static_cast<int>(width_), static_cast<int>(height_) };
}

void WaylandWindow::set_input_region(const std::span<const InputRect> rects) {
  // 区域使用表面的逻辑坐标；空列表恢复为整个表面
  region_t region = display_.compositor_.create_region();
  if (rects.empty()) {
    region.add(
      0, 0, std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::max()
    );
  }
  for (const auto &rect : rects) {
    // 向外取整，边缘的抗锯齿像素也能点到
    const auto left = static_cast<std::int32_t>(std::floor(rect.x));
    const auto top = static_cast<std::int32_t>(std::floor(rect.y));
    const auto width = static_cast<std::int32_t>(std::ceil(rect.x + rect.width)) - left;
    const auto height = static_cast<std::int32_t>(std::ceil(rect.y + rect.height)) - top;
    if (width > 0 && height > 0) {
      region.add(left, top, width, height);
    }
  }
  surface_.set_input_region(region);
  // 区域随提交生效，立即提交，不必等到下一帧
  surface_.commit();
}

bool WaylandWindow::is_visible() const noexcept {
  return visible_;
}

bool WaylandWindow::is_focused() const noexcept {
  return focused_;
}

bool WaylandWindow::is_ready() const noexcept {
  return visible_ && configured_;
}

std::pair<std::uint32_t, std::uint32_t> WaylandWindow::content_size() const noexcept {
  return { width_, height_ };
}

std::pair<std::uint32_t, std::uint32_t> WaylandWindow::pixel_size() const noexcept {
  return { pixel_width_, pixel_height_ };
}

float WaylandWindow::scale() const noexcept {
  return scale_;
}

void WaylandWindow::set_cursor(const CursorShape shape) {
  if (cursor_ == shape) {
    return;
  }
  cursor_ = shape;
  for (auto &seat : display_.seats_) {
    seat->refresh_cursor(*this);
  }
}

void WaylandWindow::request_frame() {
  if (frame_callback_) {
    return;
  }
  // 帧回调随下一次提交生效，所以只在即将呈现新帧之前请求
  frame_callback_ = surface_.frame();
  frame_callback_.on_done() = [this](std::uint32_t) {
    // 协议对象不能在自己的事件派发期间销毁，交给连接在派发结束后处理
    display_.retire(std::move(frame_callback_));
    dispatch(FramePresented {});
  };
}

void WaylandWindow::begin_move(const std::uint32_t serial) {
  if (last_seat_ != nullptr) {
    toplevel_.move(last_seat_->seat_, serial);
  }
}

void WaylandWindow::begin_resize(const ResizeEdge edge, const std::uint32_t serial) {
  if (last_seat_ != nullptr) {
    toplevel_.resize(last_seat_->seat_, serial, to_resize_edge(edge));
  }
}

NativeWindowHandle WaylandWindow::native_handle() const noexcept {
  return {
    NativeWindowHandle::Kind::Wayland,            // kind
    static_cast<wl_display *>(display_.display_), // display
    static_cast<wl_surface *>(surface_),          // surface
    nullptr,                                      // instance
    nullptr                                       // window
  };
}

void WaylandWindow::pointer_entered(const WaylandSeat &seat) {
  last_seat_ = const_cast<WaylandSeat *>(&seat);
}

void WaylandWindow::forget_seat(const WaylandSeat &seat) noexcept {
  if (last_seat_ == &seat) {
    last_seat_ = nullptr;
  }
}

void WaylandWindow::handle_configure(const std::uint32_t serial) {
  // 必须在下一次提交之前确认配置
  xdg_surface_.ack_configure(serial);
  configured_ = true;
  if (!visible_) {
    return;
  }
  if (
    pending_width_ != 0 && pending_height_ != 0
    && (pending_width_ != width_ || pending_height_ != height_)
  ) {
    width_ = pending_width_;
    height_ = pending_height_;
    pixel_width_ = scaled_size(width_, scale_);
    pixel_height_ = scaled_size(height_, scale_);
    dispatch(Resize { width_, height_ });
  }
  if (pending_focused_ != focused_) {
    focused_ = pending_focused_;
    dispatch(FocusChanged { focused_ });
  }
}

void WaylandWindow::apply_scale() {
  float next = preferred_scale_;
  if (next <= 0.f) {
    // 没有分数缩放协议时，取窗口所在输出的最大整数缩放
    std::int32_t largest = 1;
    for (const auto &output : entered_outputs_) {
      largest = std::max(largest, display_.output_scale(output));
    }
    next = static_cast<float>(largest);
  }
  // 没有视口协议时表面只支持整数缩放
  if (!viewport_) {
    next = static_cast<float>(std::max(1L, std::lround(next)));
  }
  if (next == scale_) {
    return;
  }
  scale_ = next;
  pixel_width_ = scaled_size(width_, scale_);
  pixel_height_ = scaled_size(height_, scale_);
  if (viewport_) {
    // 视口把整个帧缓冲铺满逻辑尺寸的内容区
    viewport_.set_source(0, 0, pixel_width_, pixel_height_);
    viewport_.set_destination(
      static_cast<std::int32_t>(width_), static_cast<std::int32_t>(height_)
    );
  } else {
    surface_.set_buffer_scale(static_cast<std::int32_t>(scale_));
  }
  for (auto &seat : display_.seats_) {
    seat->cursor_scale_changed(scale_);
  }
  dispatch(ScaleChanged { scale_ });
}

void WaylandWindow::unmap() {
  display_.retire(std::move(frame_callback_));
  configured_ = false;
  pending_width_ = pending_height_ = 0;
  // 撤下帧缓冲并提交，合成器随即取消映射
  surface_.attach(buffer_t(), 0, 0);
  surface_.commit();
}

// ---------------------------------------------------------------------------------------------
// WaylandCursor
// ---------------------------------------------------------------------------------------------

WaylandCursor::WaylandCursor(WaylandDisplay &display, const pointer_t &pointer) :
  display_(display), pointer_(pointer) {
  if (display_.cursor_shapes_) {
    shape_device_ = display_.cursor_shapes_.get_pointer(pointer_);
  }
}

void WaylandCursor::set_shape(const CursorShape shape) {
  if (shape_ == shape) {
    return;
  }
  shape_ = shape;
  apply();
}

void WaylandCursor::enter(const std::uint32_t serial) {
  serial_ = serial;
  hovered_ = true;
  apply();
}

void WaylandCursor::leave() noexcept {
  hovered_ = false;
}

void WaylandCursor::button(const std::uint32_t serial) noexcept {
  serial_ = serial;
}

void WaylandCursor::set_scale(const float scale) {
  const auto next = std::max(1, static_cast<int>(std::ceil(scale)));
  if (next == scale_) {
    return;
  }
  scale_ = next;
  theme_.reset();
  apply();
}

void WaylandCursor::apply() {
  if (!hovered_ || serial_ == 0) {
    return;
  }
  if (shape_device_) {
    shape_device_.set_shape(serial_, to_cursor_shape(shape_));
    return;
  }
  if (!theme_) {
    const auto name = yuri::env::get("XCURSOR_THEME");
    theme_.emplace(name ? *name : "default", kCursorSize * scale_, display_.shm_);
  }
  cursor_t cursor = theme_->get_cursor(std::string(cursor_theme_name(shape_)));
  if (!cursor.has_object()) {
    cursor = theme_->get_cursor("default");
  }
  if (!cursor.has_object() || cursor.image_count() == 0) {
    return;
  }
  const cursor_image_t image = cursor.image(0);
  if (!surface_) {
    surface_ = display_.compositor_.create_surface();
  }
  // 主题按缩放后的尺寸加载，位图本身不需要再缩放
  surface_.attach(image.get_buffer(), 0, 0);
  surface_.set_buffer_scale(1);
  surface_.set_buffer_transform(output_transform::normal);
  surface_.commit();
  pointer_.set_cursor(serial_, surface_, image.hotspot_x(), image.hotspot_y());
}

// ---------------------------------------------------------------------------------------------
// WaylandSeat
// ---------------------------------------------------------------------------------------------

WaylandSeat::WaylandSeat(WaylandDisplay &display, seat_t seat, const std::uint32_t name) :
  display_(display), seat_(std::move(seat)), name_(name) {
  seat_.on_capabilities() = [this](const seat_capability capabilities) {
    update_pointer(capabilities);
    update_keyboard(capabilities);
  };
}

WaylandSeat::~WaylandSeat() {
  for (auto *const window : display_.windows_) {
    window->forget_seat(*this);
  }
}

void WaylandSeat::refresh_cursor(const WaylandWindow &window) {
  if (pointer_focus_ == &window && cursor_) {
    cursor_->set_shape(window.cursor_);
  }
}

void WaylandSeat::cursor_scale_changed(const float scale) {
  if (cursor_) {
    cursor_->set_scale(scale);
  }
}

void WaylandSeat::update_pointer(const seat_capability &capabilities) {
  if (!(capabilities & seat_capability::pointer)) {
    pointer_focus_ = nullptr;
    cursor_.reset();
    pointer_ = pointer_t {};
    return;
  }
  if (pointer_) {
    return;
  }

  pointer_ = seat_.get_pointer();
  pointer_.on_enter() =
    [this](const std::uint32_t serial, surface_t surface, const double x, const double y) {
      x_ = x;
      y_ = y;
      pointer_focus_ = display_.window_for(surface);
      if (pointer_focus_ == nullptr) {
        return;
      }
      pointer_focus_->pointer_entered(*this);
      if (cursor_) {
        cursor_->enter(serial);
      }
      pointer_focus_->dispatch(PointerEnter { static_cast<float>(x_), static_cast<float>(y_) });
    };
  pointer_.on_leave() = [this](std::uint32_t, surface_t) {
    if (cursor_) {
      cursor_->leave();
    }
    if (auto *const window = std::exchange(pointer_focus_, nullptr)) {
      window->dispatch(PointerLeave {});
    }
  };
  pointer_.on_motion() = [this](std::uint32_t, const double x, const double y) {
    // 同一帧内的多次移动只保留最后的位置
    x_ = x;
    y_ = y;
    moved_ = true;
  };
  pointer_.on_button() =
    [this](
      const std::uint32_t serial,
      std::uint32_t,
      const std::uint32_t button,
      const pointer_button_state state
    ) {
      if (cursor_) {
        cursor_->button(serial);
      }
      // 缓冲已满时先交付已有事件，保持按下和松开的先后顺序
      if (button_count_ == buttons_.size()) {
        flush_frame();
      }
      buttons_[button_count_++] = ButtonEvent { serial, button, state };
    };
  pointer_.on_axis() = [this](std::uint32_t, const pointer_axis axis, const double value) {
    scrolled_ = true;
    // Wayland 的正值表示向下、向右滚动，窗口事件约定正值向上、向右，所以取反
    (axis == pointer_axis::vertical_scroll ? axis_y_ : axis_x_) -= value;
  };
  pointer_.on_axis_discrete() = [this](const pointer_axis axis, const std::int32_t discrete) {
    scrolled_ = discrete_ = true;
    (axis == pointer_axis::vertical_scroll ? steps_y_ : steps_x_) -=
      static_cast<double>(discrete) * kAxisStep;
  };
  pointer_.on_axis_value120() = [this](const pointer_axis axis, const std::int32_t value) {
    scrolled_ = discrete_ = true;
    (axis == pointer_axis::vertical_scroll ? steps_y_ : steps_x_) -= static_cast<double>(value);
  };
  pointer_.on_frame() = [this] {
    flush_frame();
  };
  cursor_ = std::make_unique<WaylandCursor>(display_, pointer_);
}

void WaylandSeat::update_keyboard(const seat_capability &capabilities) {
  if (!(capabilities & seat_capability::keyboard)) {
    keyboard_focus_ = nullptr;
    xkb_state_.reset();
    xkb_keymap_.reset();
    keyboard_ = keyboard_t {};
    return;
  }
  if (keyboard_) {
    return;
  }

  keyboard_ = seat_.get_keyboard();
  keyboard_.on_keymap() =
    [this](const keyboard_keymap_format format, const int fd, const std::uint32_t size) {
      handle_keymap(format, fd, size);
    };
  keyboard_.on_enter() = [this](std::uint32_t, surface_t surface, array_t) {
    keyboard_focus_ = display_.window_for(surface);
  };
  keyboard_.on_leave() = [this](std::uint32_t, surface_t) {
    keyboard_focus_ = nullptr;
  };
  keyboard_.on_key() =
    [this](std::uint32_t, std::uint32_t, const std::uint32_t key, const keyboard_key_state state) {
      handle_key(key, state);
    };
  keyboard_.on_modifiers() =
    [this](
      std::uint32_t,
      const std::uint32_t depressed,
      const std::uint32_t latched,
      const std::uint32_t locked,
      const std::uint32_t group
    ) {
      if (xkb_state_) {
        xkb_state_update_mask(xkb_state_.get(), depressed, latched, locked, 0, 0, group);
      }
    };
}

void WaylandSeat::flush_frame() {
  auto *const window = pointer_focus_;
  const float x = static_cast<float>(x_);
  const float y = static_cast<float>(y_);
  if (std::exchange(moved_, false) && window != nullptr) {
    window->dispatch(PointerMotion { x, y });
  }
  const auto count = std::exchange(button_count_, std::size_t { 0 });
  for (std::size_t index = 0; index < count; ++index) {
    const auto &event = buttons_[index];
    const auto button = mouse_button_from_linux(event.button);
    if (window == nullptr || !button.has_value()) {
      continue;
    }
    window->dispatch(
      PointerButton { x, y, *button, event.state == pointer_button_state::pressed, event.serial }
    );
  }
  if (!std::exchange(scrolled_, false) || window == nullptr) {
    return;
  }
  const bool discrete = std::exchange(discrete_, false);
  const double x_rolled = std::exchange(steps_x_, 0.0);
  const double y_rolled = std::exchange(steps_y_, 0.0);
  const double x_axis = std::exchange(axis_x_, 0.0);
  const double y_axis = std::exchange(axis_y_, 0.0);
  // 有离散刻度时每 120 刻度为一档；旧合成器只给连续值，按原值当作档数
  const auto delta_x = static_cast<float>(discrete ? x_rolled / kAxisStep : x_axis);
  const auto delta_y = static_cast<float>(discrete ? y_rolled / kAxisStep : y_axis);
  if (delta_x != 0.f || delta_y != 0.f) {
    window->dispatch(PointerAxis { x, y, delta_x, delta_y });
  }
}

void WaylandSeat::handle_keymap(
  const keyboard_keymap_format format,
  const int fd,
  const std::uint32_t size
) {
  if (!xkb_context_) {
    xkb_context_.reset(xkb_context_new(XKB_CONTEXT_NO_FLAGS));
  }
  xkb_state_.reset();
  xkb_keymap_.reset();
  if (format != keyboard_keymap_format::xkb_v1 || fd < 0) {
    if (fd >= 0) {
      ::close(fd);
    }
    return;
  }
  const auto map = read_fd(fd, size);
  if (!xkb_context_) {
    return;
  }
  xkb_keymap_.reset(xkb_keymap_new_from_string(
    xkb_context_.get(), map.c_str(), XKB_KEYMAP_FORMAT_TEXT_V1, XKB_KEYMAP_COMPILE_NO_FLAGS
  ));
  if (xkb_keymap_) {
    xkb_state_.reset(xkb_state_new(xkb_keymap_.get()));
  }
}

void WaylandSeat::handle_key(const std::uint32_t key, const keyboard_key_state state) {
  if (keyboard_focus_ == nullptr) {
    return;
  }
  const bool pressed = state == keyboard_key_state::pressed;
  auto sym = static_cast<std::uint32_t>(XKB_KEY_NoSymbol);
  std::string text;
  // Wayland 的键码从 evdev 键码加 8 得到 xkb 键码
  const xkb_keycode_t code = key + 8;
  if (xkb_state_) {
    sym = xkb_state_key_get_one_sym(xkb_state_.get(), code);
    std::array<char, 64> utf8 {};
    const auto length = xkb_state_key_get_utf8(xkb_state_.get(), code, utf8.data(), utf8.size());
    if (length > 0 && static_cast<unsigned char>(utf8[0]) >= 0x20 && utf8[0] != 0x7f) {
      text.assign(utf8.data());
    }
    xkb_state_update_key(xkb_state_.get(), code, pressed ? XKB_KEY_DOWN : XKB_KEY_UP);
  }
  const auto modifiers = this->modifiers();
  if (pressed) {
    keyboard_focus_->dispatch(KeyPress { static_cast<Key>(sym), modifiers, false });
    if (!text.empty()) {
      keyboard_focus_->dispatch(TextInput { std::move(text) });
    }
  } else {
    keyboard_focus_->dispatch(KeyRelease { static_cast<Key>(sym), modifiers });
  }
}

Modifiers WaylandSeat::modifiers() const noexcept {
  if (!xkb_state_ || !xkb_keymap_) {
    return Modifiers::None;
  }
  const auto active = [this](const char *name, const xkb_state_component component) {
    return xkb_state_mod_index_is_active(
             xkb_state_.get(), xkb_keymap_mod_get_index(xkb_keymap_.get(), name), component
           )
           > 0;
  };
  const auto effective =
    static_cast<xkb_state_component>(XKB_STATE_MODS_DEPRESSED | XKB_STATE_MODS_LATCHED);
  auto result = Modifiers::None;
  if (active(XKB_MOD_NAME_SHIFT, effective)) {
    result |= Modifiers::Shift;
  }
  if (active(XKB_MOD_NAME_CTRL, effective)) {
    result |= Modifiers::Control;
  }
  if (active(XKB_MOD_NAME_ALT, effective)) {
    result |= Modifiers::Alt;
  }
  if (active(XKB_MOD_NAME_LOGO, effective)) {
    result |= Modifiers::Super;
  }
  if (active(XKB_MOD_NAME_CAPS, XKB_STATE_MODS_LOCKED)) {
    result |= Modifiers::CapsLock;
  }
  if (active(XKB_MOD_NAME_NUM, XKB_STATE_MODS_LOCKED)) {
    result |= Modifiers::NumLock;
  }
  return result;
}

// ---------------------------------------------------------------------------------------------
// WaylandDisplay
// ---------------------------------------------------------------------------------------------

WaylandDisplay::WaylandDisplay() {
  wake_fd_ = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
  if (wake_fd_ < 0) {
    throw std::runtime_error("创建事件循环的唤醒描述符失败");
  }
  try {
    display_ = display_t {};
    registry_ = display_.get_registry();
    registry_.on_global() =
      [this](const std::uint32_t name, std::string interface, const std::uint32_t version) {
        if (interface == compositor_t::interface_name) {
          compositor_ =
            compositor_t(registry_.bind(name, compositor_, std::min(version, kCompositorVersion)));
        } else if (interface == xdg_wm_base_t::interface_name) {
          wm_base_ =
            xdg_wm_base_t(registry_.bind(name, wm_base_, std::min(version, kShellVersion)));
        } else if (interface == shm_t::interface_name) {
          shm_ = shm_t(registry_.bind(name, shm_, 1));
        } else if (interface == seat_t::interface_name) {
          seat_t tag;
          auto seat = seat_t(registry_.bind(name, tag, std::min(version, kSeatVersion)));
          seats_.push_back(std::make_unique<WaylandSeat>(*this, std::move(seat), name));
        } else if (interface == output_t::interface_name) {
          output_t tag;
          Output output {
            output_t(registry_.bind(name, tag, std::min(version, kOutputVersion))), name, 1
          };
          output.proxy.on_scale() = [this, name](const std::int32_t scale) {
            for (auto &item : outputs_) {
              if (item.name == name) {
                item.scale = scale;
              }
            }
          };
          outputs_.push_back(std::move(output));
        } else if (interface == viewporter_t::interface_name) {
          viewporter_ = viewporter_t(registry_.bind(name, viewporter_, 1));
        } else if (interface == fractional_scale_manager_v1_t::interface_name) {
          fractional_ = fractional_scale_manager_v1_t(registry_.bind(name, fractional_, 1));
        } else if (interface == cursor_shape_manager_v1_t::interface_name) {
          cursor_shapes_ = cursor_shape_manager_v1_t(registry_.bind(name, cursor_shapes_, 1));
        } else if (interface == zxdg_decoration_manager_v1_t::interface_name) {
          decoration_ = zxdg_decoration_manager_v1_t(registry_.bind(name, decoration_, 1));
        }
      };
    registry_.on_global_remove() = [this](const std::uint32_t name) {
      std::erase_if(outputs_, [name](const Output &output) {
        return output.name == name;
      });
      std::erase_if(seats_, [name](const auto &seat) {
        return seat->name_ == name;
      });
    };
    // 第一轮拿到全局对象并完成绑定，第二轮拿到座席能力和输出信息
    display_.roundtrip();
    display_.roundtrip();
    wm_base_.on_ping() = [this](const std::uint32_t serial) {
      // 及时回应合成器的存活探测，否则窗口会被判定为无响应
      wm_base_.pong(serial);
    };
  } catch (const std::system_error &error) {
    ::close(wake_fd_);
    wake_fd_ = -1;
    throw std::runtime_error(std::format("无法连接 Wayland 合成器：{}", error.code().message()));
  } catch (...) {
    ::close(wake_fd_);
    wake_fd_ = -1;
    throw;
  }
  if (!compositor_ || !wm_base_ || !shm_) {
    ::close(wake_fd_);
    wake_fd_ = -1;
    throw std::runtime_error("Wayland 合成器缺少 xdg-shell、wl_shm 或 wl_compositor，无法创建窗口");
  }
}

WaylandDisplay::~WaylandDisplay() {
  if (wake_fd_ >= 0) {
    ::close(wake_fd_);
  }
}

bool WaylandDisplay::poll() {
  return pump(0);
}

bool WaylandDisplay::wait(const std::optional<std::chrono::milliseconds> timeout) {
  if (!timeout.has_value()) {
    return pump(-1);
  }
  // 毫秒数溢出 int 时按最大的有限等待处理
  const auto milliseconds = timeout->count();
  return pump(
    static_cast<int>(std::clamp<long long>(milliseconds, 0, std::numeric_limits<int>::max()))
  );
}

void WaylandDisplay::wake() noexcept {
  const std::uint64_t counter = 1;
  static_cast<void>(::write(wake_fd_, &counter, sizeof counter));
}

bool WaylandDisplay::is_alive() const noexcept {
  return alive_;
}

std::unique_ptr<NativeWindow>
WaylandDisplay::create_window(const WindowDesc &desc, WindowHandler &handler) {
  return std::make_unique<WaylandWindow>(*this, desc, handler);
}

bool WaylandDisplay::dispatch_queued() {
  bool handled = false;
  try {
    handled = display_.dispatch_pending() > 0;
  } catch (const std::system_error &) {
    alive_ = false;
  }
  retired_.clear();
  return handled;
}

bool WaylandDisplay::flush() {
  try {
    // 缓冲区写满时剩余请求留到下一次读取前再发，不算错误
    static_cast<void>(display_.flush());
    return true;
  } catch (const std::system_error &) {
    alive_ = false;
    return false;
  }
}

void WaylandDisplay::drain_wake() noexcept {
  std::uint64_t counter = 0;
  while (::read(wake_fd_, &counter, sizeof counter) > 0) {}
}

bool WaylandDisplay::pump(const int timeout_ms) {
  if (!alive_) {
    return false;
  }
  if (dispatch_queued()) {
    return true;
  }

  bool readable = false;
  try {
    // 声明读取意图：主队列里还有事件时它们会先被派发，随后以 EAGAIN 结束本次调用。
    // read_intent 被移动后，临时对象析构时仍会取消读取，所以必须直接初始化，不能放进 optional。
    read_intent intent = display_.obtain_read_intent();
    if (!flush()) {
      return false;
    }

    pollfd fds[2] { { display_.get_fd(), POLLIN, 0 }, { wake_fd_, POLLIN, 0 } };
    const int count = ::poll(fds, 2, timeout_ms);
    if (count < 0) {
      alive_ = errno != EINTR;
      return false;
    }
    if (fds[0].revents & (POLLERR | POLLHUP | POLLNVAL)) {
      alive_ = false;
      return false;
    }
    if (fds[1].revents & POLLIN) {
      drain_wake();
    }
    if (fds[0].revents & POLLIN) {
      intent.read();
      readable = true;
    } else {
      intent.cancel();
    }
  } catch (const std::system_error &error) {
    if (error.code().value() != EAGAIN) {
      alive_ = false;
      return false;
    }
    // 读取意图因主队列非空而作废，队列里的事件已经派发完毕
    return true;
  }
  return readable && dispatch_queued();
}

std::int32_t WaylandDisplay::output_scale(const output_t &output) const noexcept {
  for (const auto &item : outputs_) {
    if (item.proxy == output) {
      return item.scale;
    }
  }
  return 1;
}

WaylandWindow *WaylandDisplay::window_for(const surface_t &surface) const noexcept {
  for (auto *const window : windows_) {
    if (window->surface_ == surface) {
      return window;
    }
  }
  return nullptr;
}

void WaylandDisplay::retire(callback_t callback) {
  retired_.push_back(std::move(callback));
}

std::unique_ptr<Display> connect() {
  return std::make_unique<WaylandDisplay>();
}

} // namespace yuri::platform::wayland
