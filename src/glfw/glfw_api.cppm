module;
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
#ifdef _WIN32
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3native.h>
#endif
#include <cstdio>
#include <cstdlib>
export module yuri.glfw.api;

import std;
import yuri.log;

export namespace glfw {

using ::GLFWwindow;
using ::glfwCreateWindowSurface;
using ::glfwGetFramebufferSize;
using ::glfwHideWindow;
using ::glfwShowWindow;
using ::glfwWindowShouldClose;
using ::glfwPollEvents;
using ::glfwSetFramebufferSizeCallback;
using ::glfwSetCursorPosCallback;
using ::glfwSetMouseButtonCallback;
using ::glfwSetCursorEnterCallback;
using ::glfwSetScrollCallback;
using ::glfwSetWindowUserPointer;
using ::glfwGetWindowUserPointer;
using ::glfwSetWindowShouldClose;
using ::glfwSetWindowCloseCallback;
using ::glfwMakeContextCurrent;
using ::glfwGetCursorPos;
using ::glfwSetWindowPos;
using ::glfwSetWindowIconifyCallback;
using ::glfwWaitEvents;
using ::GLFWcursor;
using ::glfwCreateStandardCursor;
using ::glfwSetCursor;
using ::glfwPostEmptyEvent;
using ::glfwWaitEventsTimeout;
using ::glfwFocusWindow;
using ::glfwSetWindowSizeLimits;

constexpr auto left_mouse_button = GLFW_MOUSE_BUTTON_LEFT;
constexpr auto right_mouse_button = GLFW_MOUSE_BUTTON_RIGHT;
constexpr auto button_pressed = GLFW_PRESS;
constexpr auto button_released = GLFW_RELEASE;

enum class CursorType {
  // 默认箭头光标（常规指针）
  Arrow = GLFW_ARROW_CURSOR,

  // 文本输入光标（I 形）
  IBeam = GLFW_IBEAM_CURSOR,

  // 十字准星光标（常用于精准操作）
  Crosshair = GLFW_CROSSHAIR_CURSOR,

  // 手型光标（常用于可点击元素）
  Hand = GLFW_HAND_CURSOR,

  // 水平调整大小光标（左右箭头）
  HResize = GLFW_HRESIZE_CURSOR,

  // 垂直调整大小光标（上下箭头）
  VResize = GLFW_VRESIZE_CURSOR,

  // 对角线调整大小光标（部分系统支持）
  ResizeNWSE = GLFW_RESIZE_NWSE_CURSOR, // 西北-东南方向
  ResizeNESW = GLFW_RESIZE_NESW_CURSOR, // 东北-西南方向

  // 移动光标（四向箭头）
  Move = GLFW_RESIZE_ALL_CURSOR,

  // 禁止光标（圆圈斜杠）
  NotAllowed = GLFW_NOT_ALLOWED_CURSOR,
};

/**
 * 创建窗口时生效的原生窗口样式，默认值与 GLFW 一致。
 */
struct WindowHints {
  bool decorated = true;     // 是否显示系统标题栏和边框
  bool resizable = true;     // 是否允许拖动边框调整大小
  bool floating = false;     // 是否始终显示在其他窗口之上
  bool transparent = false;  // 帧缓冲是否保留透明通道并与桌面合成
  bool focus_on_show = true; // 显示窗口时是否获取输入焦点
  bool tool_window = false;  // 是否作为不占用任务栏和 Alt+Tab 的工具窗口，仅 Windows 生效
};

/**
 * 恢复框架的默认窗口提示：窗口初始隐藏，且不创建 OpenGL 上下文。
 */
void reset_window_hints() {
  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
}

/**
 * 将窗口设为不占用任务栏和 Alt+Tab 的工具窗口（仅 Windows 生效）。
 * @param window 窗口指针
 */
void set_window_tool_window(GLFWwindow *window) {
#ifdef _WIN32
  if (window == nullptr) {
    return;
  }
  // GLFW 创建的窗口默认带 WS_EX_APPWINDOW，换成工具窗口样式
  const auto handle = glfwGetWin32Window(window);
  const auto style = GetWindowLongPtrW(handle, GWL_EXSTYLE);
  SetWindowLongPtrW(handle, GWL_EXSTYLE, (style & ~WS_EX_APPWINDOW) | WS_EX_TOOLWINDOW);
#else
  static_cast<void>(window);
#endif
}

class GlfwApplication final {
public:
  /** 初始化 GLFW 并设置窗口创建选项。 */
  explicit GlfwApplication();

  /** 关闭 GLFW 并释放平台资源。 */
  ~GlfwApplication();
};

GlfwApplication::GlfwApplication() {
#ifdef __linux__
  glfwInitHint(GLFW_PLATFORM, GLFW_PLATFORM_WAYLAND);
#endif
#ifdef GLFW_WAYLAND_LIBDECOR
  // 禁用基于 GTK 的 libdecor 装饰插件，避免与应用的 GTK 事件循环冲突。
  glfwInitHint(GLFW_WAYLAND_LIBDECOR, GLFW_WAYLAND_DISABLE_LIBDECOR);
#endif

  if (glfwInit() == GLFW_FALSE) {
#ifdef __linux__
    const char *description = nullptr;
    glfwGetError(&description);
    std::fprintf(
      stderr,
      "Pixel Journey 需要可用的 Wayland 会话。%s%s\n",
      description ? " " : "",
      description ? description : ""
    );
    std::exit(EXIT_FAILURE);
#else
    throw std::runtime_error("glfw: 初始化失败!");
#endif
  }

  reset_window_hints();
}

GlfwApplication::~GlfwApplication() {
  glfwTerminate();
}

/**
 * 设置标准指针
 * @param window window指针
 * @param type 鼠标类型
 */
void setStandardCursor(GLFWwindow *window, CursorType type) {
  const auto cursor = glfwCreateStandardCursor(static_cast<int>(type));
  glfwSetCursor(window, cursor);
}

/**
 * 获取vulkan所需扩展
 * @return 扩展合集
 */
std::vector<const char *> get_vk_extensions() {
  uint32_t extCount = 0;
  const char **extensions = glfwGetRequiredInstanceExtensions(&extCount);
  if (extensions == nullptr || extCount == 0) {
    const char *description = nullptr;
    glfwGetError(&description);
    throw std::runtime_error(std::format("GLFW 无法获取 Vulkan 窗口扩展: {}",
                                        description ? description : "当前环境不支持 Vulkan 窗口表面，请检查 Vulkan 驱动"));
  }
  return std::vector<const char *>{ extensions, extensions + extCount };
}

/**
 * 创建窗口
 * 使用 const std::string& 避免字符串越界
 * @param width 窗口宽度
 * @param height 窗口高度
 * @param title 窗口标题
 * @param hints 原生窗口样式
 * @return 窗口指针
 */
GLFWwindow *create_window(
  const int width,
  const int height,
  const std::string &title,
  const WindowHints &hints = {}
) {
  // 窗口提示是 GLFW 的全局状态，创建后恢复框架默认值，避免影响之后创建的窗口。
  glfwWindowHint(GLFW_DECORATED, hints.decorated);
  glfwWindowHint(GLFW_RESIZABLE, hints.resizable);
  glfwWindowHint(GLFW_FLOATING, hints.floating);
  glfwWindowHint(GLFW_TRANSPARENT_FRAMEBUFFER, hints.transparent);
  glfwWindowHint(GLFW_FOCUS_ON_SHOW, hints.focus_on_show);
  auto *const window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr);
  reset_window_hints();
  if (window) {
    if (hints.tool_window) {
      set_window_tool_window(window);
    }
    return window;
  }
  const char *description = nullptr;
  glfwGetError(&description);
  throw std::runtime_error(
    std::format("GLFW 创建窗口失败: {}", description ? description : "未知错误")
  );
}

/**
 * 销毁窗口指针
 * @param window 窗口指针
 */
void destroy_window(GLFWwindow *window) {
  glfwDestroyWindow(window);
}

/**
 * 检查 GLFW 窗口是否已显示且未最小化。
 * @param window 窗口指针。
 */
bool is_window_drawable(GLFWwindow *window) {
  return glfwGetWindowAttrib(window, GLFW_VISIBLE) && !glfwGetWindowAttrib(window, GLFW_ICONIFIED);
}

/**
 * 检查 GLFW 窗口是否拥有输入焦点。
 * @param window 窗口指针。
 */
bool is_window_focused(GLFWwindow *window) {
  return glfwGetWindowAttrib(window, GLFW_FOCUSED);
}

/**
 * 获取窗口客户区在屏幕上的位置和大小。
 * @param window 窗口指针。
 * @return <x, y, width, height>
 */
std::tuple<int, int, int, int> get_window_bounds(GLFWwindow *window) {
  int x = 0, y = 0, width = 0, height = 0;
  glfwGetWindowPos(window, &x, &y);
  glfwGetWindowSize(window, &width, &height);
  return { x, y, width, height };
}

/**
 * 按屏幕坐标调整窗口客户区的大小，非正的尺寸被忽略。
 * @param window 窗口指针。
 * @param width 客户区宽度。
 * @param height 客户区高度。
 */
void resize_window(GLFWwindow *window, const int width, const int height) {
  if (width > 0 && height > 0) {
    glfwSetWindowSize(window, width, height);
  }
}

/**
 * 获取窗口的帧buffer大小
 * @return <width, height>
 */
std::tuple<std::uint32_t, std::uint32_t> get_buffer_size(GLFWwindow *window) {
  int height, width;
  glfwGetFramebufferSize(window, &width, &height);
  return { static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height) };
}

/**
 * 获取屏幕尺寸
 * @return <width, height>
 */
std::tuple<int, int> getPrimaryMonitorSize() {
  GLFWmonitor *primaryMonitor = glfwGetPrimaryMonitor();
  const GLFWvidmode *mode = glfwGetVideoMode(primaryMonitor);

  return { mode->width, mode->height };
}

/**
 * 获取主显示器工作区，不包含任务栏和系统保留区域。
 * @return <x, y, width, height>
 */
std::tuple<int, int, int, int> getPrimaryMonitorWorkarea() {
  int x = 0, y = 0, width = 0, height = 0;
  if (auto *const monitor = glfwGetPrimaryMonitor()) {
    glfwGetMonitorWorkarea(monitor, &x, &y, &width, &height);
  }
  return { x, y, width, height };
}

/**
 * 设置原生窗口的深色标题栏（仅 Windows 生效）。
 * @param window 窗口指针
 * @param enabled 是否使用深色标题栏
 */
void set_window_dark_title_bar(GLFWwindow *window, const bool enabled) {
#ifdef _WIN32
  if (window == nullptr) {
    return;
  }
  const auto hwnd = glfwGetWin32Window(window);
  const auto module = LoadLibraryW(L"dwmapi.dll");
  if (module == nullptr) {
    return;
  }

  using DwmSetWindowAttributeFn = HRESULT(WINAPI *)(HWND, DWORD, LPCVOID, DWORD);
  const auto set_attribute = reinterpret_cast<DwmSetWindowAttributeFn>(
    GetProcAddress(module, "DwmSetWindowAttribute")
  );
  if (set_attribute == nullptr) {
    return;
  }

  BOOL dark = enabled ? TRUE : FALSE;
  // 20 对应 DWMWA_USE_IMMERSIVE_DARK_MODE，旧版 Windows 使用 19。
  if (FAILED(set_attribute(hwnd, 20, &dark, sizeof(dark)))) {
    set_attribute(hwnd, 19, &dark, sizeof(dark));
  }
#else
  static_cast<void>(window);
  static_cast<void>(enabled);
#endif
}

} // namespace glfw
