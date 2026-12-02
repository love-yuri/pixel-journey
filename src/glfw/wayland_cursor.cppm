module;

#ifdef __linux__
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WAYLAND
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#include "cursor-shape-v1-client-protocol.h"
#endif

export module yuri.glfw.wayland_cursor;

#ifdef __linux__
import std;
import yuri.glfw.api;

namespace glfw {

struct WaylandGlobals {
  std::uint32_t seat_name = 0;           // GLFW 使用的第一个座席
  std::uint32_t seat_version = 0;        // 合成器提供的座席接口版本
  std::uint32_t cursor_manager_name = 0; // 光标形状管理器的全局对象编号
};

/**
 * 将 GLFW 光标类型转换为 Wayland 光标形状。
 * @param type GLFW 光标类型
 * @return Wayland 光标形状
 */
wp_cursor_shape_device_v1_shape cursor_shape(glfw::CursorType type);

export class WaylandCursor final {
public:
  /**
   * 为窗口绑定 Wayland 光标形状协议。
   * @param window GLFW 窗口
   */
  explicit WaylandCursor(glfw::GLFWwindow *window);

  /** 释放在 GLFW 的 Wayland 连接上创建的协议对象。 */
  ~WaylandCursor();

  WaylandCursor(const WaylandCursor &) = delete;
  WaylandCursor &operator=(const WaylandCursor &) = delete;

  /**
   * 更新窗口请求的光标形状。
   * @param type GLFW 光标类型
   * @return 是否由 Wayland 合成器处理
   */
  bool set_cursor(glfw::CursorType type);

private:
  /**
   * 根据座席能力创建或释放指针和光标形状设备。
   * @param capabilities 当前座席能力
   */
  void update_pointer(std::uint32_t capabilities);

  /** 释放指针和光标形状设备。 */
  void release_pointer();

  /**
   * 保存本次进入窗口的序列号，并等待 GLFW 提交初始光标。
   * @param serial 指针进入事件的序列号
   */
  void enter(std::uint32_t serial);

  /** 清除窗口的指针焦点及待执行的同步回调。 */
  void leave();

  /** 将当前形状发送给合成器。 */
  void apply() const;

  glfw::GLFWwindow *window_;                      // GLFW 主窗口
  wl_display *display_ = nullptr;                 // GLFW 的 Wayland 连接
  wl_seat *seat_ = nullptr;                       // 指针座席
  wl_pointer *pointer_ = nullptr;                 // 接收进入和离开事件的指针
  wp_cursor_shape_manager_v1 *manager_ = nullptr; // 光标形状管理器
  wp_cursor_shape_device_v1 *device_ = nullptr;   // 座席的光标形状设备
  wl_callback *enter_sync_ = nullptr;             // 等待 GLFW 初始光标请求的回调
  std::optional<std::uint32_t> enter_serial_;     // 指针进入主窗口的序列号
  wp_cursor_shape_device_v1_shape shape_ = WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT; // 当前形状
};

wp_cursor_shape_device_v1_shape cursor_shape(const glfw::CursorType type) {
  using enum glfw::CursorType;
  switch (type) {
    case Arrow: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
    case IBeam: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT;
    case Crosshair: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_CROSSHAIR;
    case Hand: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER;
    case HResize: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE;
    case VResize: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE;
    case ResizeNWSE: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NWSE_RESIZE;
    case ResizeNESW: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NESW_RESIZE;
    case Move: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE;
    case NotAllowed: return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NOT_ALLOWED;
  }
  return WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT;
}

WaylandCursor::WaylandCursor(glfw::GLFWwindow *window) : window_(window) {
  display_ = glfwGetWaylandDisplay();

  WaylandGlobals globals;
  static constexpr wl_registry_listener kRegistryListener {
    .global =
      [](
        void *data,
        wl_registry *,
        const std::uint32_t name,
        const char *interface,
        const std::uint32_t version
      ) {
        auto &globals = *static_cast<WaylandGlobals *>(data);
        if (std::strcmp(interface, wl_seat_interface.name) == 0 && globals.seat_name == 0) {
          globals.seat_name = name;
          globals.seat_version = version;
        } else if (std::strcmp(interface, wp_cursor_shape_manager_v1_interface.name) == 0) {
          globals.cursor_manager_name = name;
        }
      },
    .global_remove = [](void *, wl_registry *, std::uint32_t) {},
  };
  auto *registry = wl_display_get_registry(display_);
  wl_registry_add_listener(registry, &kRegistryListener, &globals);
  if (wl_display_roundtrip(display_) >= 0 && globals.cursor_manager_name && globals.seat_name) {
    manager_ = static_cast<wp_cursor_shape_manager_v1 *>(wl_registry_bind(
      registry, globals.cursor_manager_name, &wp_cursor_shape_manager_v1_interface, 1
    ));
    constexpr std::uint32_t kSeatVersion = WL_SEAT_RELEASE_SINCE_VERSION;
    seat_ = static_cast<wl_seat *>(wl_registry_bind(
      registry, globals.seat_name, &wl_seat_interface, std::min(globals.seat_version, kSeatVersion)
    ));
    static constexpr wl_seat_listener kSeatListener {
      .capabilities = [](
                        void *data, wl_seat *, const std::uint32_t capabilities
                      ) { static_cast<WaylandCursor *>(data)->update_pointer(capabilities); },
      .name = [](void *, wl_seat *, const char *) {},
    };
    wl_seat_add_listener(seat_, &kSeatListener, this);
  }
  wl_registry_destroy(registry);
}

WaylandCursor::~WaylandCursor() {
  release_pointer();
  if (seat_) {
    if (wl_seat_get_version(seat_) >= WL_SEAT_RELEASE_SINCE_VERSION) {
      wl_seat_release(seat_);
    } else {
      wl_seat_destroy(seat_);
    }
  }
  if (manager_) {
    wp_cursor_shape_manager_v1_destroy(manager_);
  }
}

bool WaylandCursor::set_cursor(const glfw::CursorType type) {
  if (!manager_) {
    return false;
  }
  shape_ = cursor_shape(type);
  if (!enter_sync_) {
    apply();
  }
  return true;
}

void WaylandCursor::update_pointer(const std::uint32_t capabilities) {
  if (!(capabilities & WL_SEAT_CAPABILITY_POINTER)) {
    release_pointer();
    return;
  }
  if (pointer_) {
    return;
  }

  static constexpr wl_pointer_listener kPointerListener {
    .enter =
      [](
        void *data,
        wl_pointer *,
        const std::uint32_t serial,
        wl_surface *surface,
        wl_fixed_t,
        wl_fixed_t
      ) {
        auto &cursor = *static_cast<WaylandCursor *>(data);
        if (surface == glfwGetWaylandWindow(cursor.window_)) {
          cursor.enter(serial);
        }
      },
    .leave =
      [](void *data, wl_pointer *, std::uint32_t, wl_surface *) {
        static_cast<WaylandCursor *>(data)->leave();
      },
    .motion = [](void *, wl_pointer *, std::uint32_t, wl_fixed_t, wl_fixed_t) {},
    .button =
      [](void *, wl_pointer *, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t) {},
    .axis = [](void *, wl_pointer *, std::uint32_t, std::uint32_t, wl_fixed_t) {},
    .frame = [](void *, wl_pointer *) {},
    .axis_source = [](void *, wl_pointer *, std::uint32_t) {},
    .axis_stop = [](void *, wl_pointer *, std::uint32_t, std::uint32_t) {},
    .axis_discrete = [](void *, wl_pointer *, std::uint32_t, std::int32_t) {},
  };
  pointer_ = wl_seat_get_pointer(seat_);
  wl_pointer_add_listener(pointer_, &kPointerListener, this);
  device_ = wp_cursor_shape_manager_v1_get_pointer(manager_, pointer_);
}

void WaylandCursor::release_pointer() {
  leave();
  if (!pointer_) {
    return;
  }
  wp_cursor_shape_device_v1_destroy(device_);
  if (wl_pointer_get_version(pointer_) >= WL_POINTER_RELEASE_SINCE_VERSION) {
    wl_pointer_release(pointer_);
  } else {
    wl_pointer_destroy(pointer_);
  }
  device_ = nullptr;
  pointer_ = nullptr;
}

void WaylandCursor::enter(const std::uint32_t serial) {
  leave();
  enter_serial_ = serial;

  // GLFW 在自己的进入事件中会先设置箭头。同步回调在这批事件之后应用合成器光标。
  static constexpr wl_callback_listener kEnterListener {
    .done =
      [](void *data, wl_callback *callback, std::uint32_t) {
        auto &cursor = *static_cast<WaylandCursor *>(data);
        wl_callback_destroy(callback);
        cursor.enter_sync_ = nullptr;
        cursor.apply();
      },
  };
  enter_sync_ = wl_display_sync(display_);
  wl_callback_add_listener(enter_sync_, &kEnterListener, this);
}

void WaylandCursor::leave() {
  enter_serial_.reset();
  if (enter_sync_) {
    wl_callback_destroy(enter_sync_);
    enter_sync_ = nullptr;
  }
}

void WaylandCursor::apply() const {
  if (enter_serial_ && glfwGetWindowAttrib(window_, GLFW_HOVERED)) {
    wp_cursor_shape_device_v1_set_shape(device_, *enter_serial_, shape_);
    wl_display_flush(display_);
  }
}

} // namespace glfw

#endif
