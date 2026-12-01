module;
#define GLFW_INCLUDE_VULKAN
#include <GLFW/glfw3.h>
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

  glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
  glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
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
 * @return 窗口指针
 */
GLFWwindow *create_window(const int width, const int height, const std::string &title) {
  if (auto *const window = glfwCreateWindow(width, height, title.c_str(), nullptr, nullptr)) {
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

} // namespace glfw
