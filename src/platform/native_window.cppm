//
// 原生窗口接口：平台后端把系统窗口抽象成这一组操作，并用 WindowEvent 报告变化。
// 必选操作是纯虚函数，可选操作默认不做任何事，新后端只需实现自己支持的部分。
//
export module yuri.platform:native_window;

import std;
import :types;

export namespace yuri::platform {

/** 创建原生窗口时生效的样式；各平台能力不同，不支持的项目被忽略。 */
struct WindowHints {
  bool decorated = true;     // 是否显示系统标题栏和边框
  bool resizable = true;     // 是否允许拖动边框调整大小
  bool floating = false;     // 是否作为浮动窗口而非平铺窗口
  bool transparent = false;  // 帧缓冲是否保留透明通道并与桌面合成
  bool focus_on_show = true; // 显示窗口时是否请求输入焦点
  bool tool_window = false;  // 是否不占用任务栏和窗口切换列表
  bool centered = true;      // 首次创建时是否在主显示器工作区居中
};

/** 创建原生窗口的描述。 */
struct WindowDesc {
  std::string_view title;   // 窗口标题
  std::uint32_t width = 0;  // 初始内容宽度（逻辑像素）
  std::uint32_t height = 0; // 初始内容高度（逻辑像素）
  WindowHints hints;        // 窗口样式
};

/** 窗口边缘，开始交互式缩放时指定被拖动的一侧。 */
enum class ResizeEdge : std::uint8_t {
  None,        // 无
  Top,         // 上
  Bottom,      // 下
  Left,        // 左
  TopLeft,     // 左上
  BottomLeft,  // 左下
  Right,       // 右
  TopRight,    // 右上
  BottomRight, // 右下
};

/** 接收原生窗口事件的对象；回调在事件循环线程执行，不得抛出异常。 */
class WindowHandler {
public:
  virtual ~WindowHandler() = default;

  /**
   * 处理一个窗口事件。
   * @param event 原生窗口产生的事件
   */
  virtual void handle_event(const WindowEvent &event) = 0;
};

/** 创建渲染表面用的原生句柄，渲染后端按 kind 解释各字段。 */
struct NativeWindowHandle {
  /** 句柄类型。 */
  enum class Kind : std::uint8_t {
    None,    // 未设置
    Wayland, // Wayland 表面
    Win32,   // Win32 窗口
    Android, // Android ANativeWindow
  };

  Kind kind = Kind::None;   // 句柄类型
  void *display = nullptr;  // Wayland：wl_display 指针
  void *surface = nullptr;  // Wayland：wl_surface 指针
  void *instance = nullptr; // Win32：HINSTANCE
  void *window = nullptr;   // Win32：HWND / Android：ANativeWindow 指针
};

/** 帧缓冲中可供应用绘制的内容区域，单位为物理像素。 */
struct ContentRect {
  int x = 0;      // 左边界
  int y = 0;      // 上边界
  int width = 0;  // 可用宽度
  int height = 0; // 可用高度
};

/** 原生窗口；由 Display 创建，销毁时释放系统窗口。 */
class NativeWindow {
public:
  virtual ~NativeWindow() = default;

  /** 显示窗口；呈现帧缓冲前需等 is_ready() 为真。 */
  virtual void show() = 0;

  /** 隐藏窗口，保留资源供再次显示。 */
  virtual void hide() = 0;

  /** 请求关闭窗口：平台回传 CloseRequested，由宿主决定是否释放资源。 */
  virtual void close() = 0;

  /** 请求输入焦点。 */
  virtual void focus() {
  }

  /**
   * 设置窗口标题。
   * @param title 新标题
   */
  virtual void set_title(std::string_view title) {
  }

  /**
   * 设置内容区的最小尺寸。
   * @param min_width 最小宽度（逻辑像素）
   * @param min_height 最小高度（逻辑像素）
   */
  virtual void set_size_limits(std::uint32_t min_width, std::uint32_t min_height) {
  }

  /**
   * 按内容逻辑尺寸调整窗口；尺寸由合成器决定的窗口可能忽略该请求。
   * @param width 内容宽度
   * @param height 内容高度
   */
  virtual void set_content_size(std::uint32_t width, std::uint32_t height) {
  }

  /**
   * 设置标题栏是否使用深色，仅部分平台生效。
   * @param enabled 是否使用深色标题栏
   */
  virtual void set_dark_title_bar(bool enabled) {
  }

  /**
   * 把窗口移动到屏幕坐标，Wayland 不支持。
   * @param x 屏幕横坐标
   * @param y 屏幕纵坐标
   */
  virtual void set_position(int x, int y) {
  }

  /** 获取内容区在屏幕上的位置和大小，取不到位置时返回零。 */
  [[nodiscard]] virtual std::tuple<int, int, int, int> native_bounds() const {
    return { 0, 0, 0, 0 };
  }

  /**
   * 限制窗口响应指针的区域：区域外的指针事件落到下方的其他窗口，窗口的其余部分照常绘制。
   * 空列表恢复为整个窗口；仅部分平台生效。
   * @param rects 接收指针事件的区域，坐标为内容区逻辑像素
   */
  virtual void set_input_region(std::span<const InputRect> rects) {
  }

  /** 窗口当前是否可见。 */
  [[nodiscard]] virtual bool is_visible() const noexcept = 0;

  /** 窗口当前是否拥有输入焦点。 */
  [[nodiscard]] virtual bool is_focused() const noexcept {
    return false;
  }

  /** 是否已完成首次配置，可以呈现帧缓冲。 */
  [[nodiscard]] virtual bool is_ready() const noexcept {
    return true;
  }

  /** 获取内容区的逻辑尺寸。 */
  [[nodiscard]] virtual std::pair<std::uint32_t, std::uint32_t> content_size() const noexcept = 0;

  /** 获取整个帧缓冲的像素尺寸，包括系统栏占用的区域。 */
  [[nodiscard]] virtual std::pair<std::uint32_t, std::uint32_t> pixel_size() const noexcept = 0;

  /** 系统栏等占用部分帧缓冲时返回可用区域，默认使用整个帧缓冲。 */
  [[nodiscard]] virtual std::optional<ContentRect> content_rect() const noexcept {
    return std::nullopt;
  }

  /** 获取内容缩放，即每个逻辑像素占用的帧缓冲像素数。 */
  [[nodiscard]] virtual float scale() const noexcept = 0;

  /**
   * 设置指针形状。
   * @param shape 指针形状
   */
  virtual void set_cursor(CursorShape shape) = 0;

  /**
   * 同步指针捕获状态：捕获期间平台把后续指针事件视为同一手势，
   * 不因单指滑动或额外指针转为滚轮、取消。仅部分平台生效。
   * @param captured 是否由界面控件独占指针
   */
  virtual void set_pointer_capture(bool captured) noexcept {
  }

  /**
   * 请求帧回调：下一次提交的帧显示后回传 FramePresented。
   * 只在即将呈现新帧之前调用，未提交的帧回调不会得到响应。
   */
  virtual void request_frame() {
  }

  /**
   * 无装饰窗口：按指针按键事件的序号开始交互式移动窗口。
   * @param serial PointerButton 事件携带的序号
   */
  virtual void begin_move(std::uint32_t serial) {
  }

  /**
   * 无装饰窗口：按指针按键事件的序号开始交互式缩放窗口。
   * @param edge 被拖动的窗口边缘
   * @param serial PointerButton 事件携带的序号
   */
  virtual void begin_resize(ResizeEdge edge, std::uint32_t serial) {
  }

  /** 获取创建渲染表面用的原生句柄。 */
  [[nodiscard]] virtual NativeWindowHandle native_handle() const noexcept = 0;
};

} // namespace yuri::platform
