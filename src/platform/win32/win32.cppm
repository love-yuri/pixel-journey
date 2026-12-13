//
// Win32 平台后端。
// 本模块是第三方屏障：Windows 头文件只出现在全局模块片段里，对外只导出 connect()。
// 事件循环只等待两种来源：本线程的消息队列和唤醒事件；窗口消息在窗口过程里翻译成 WindowEvent。
//
// 注意：这份实现按照与 Wayland 后端相同的接口编写，但还没有在 Windows 上编译和运行过，
// 第一次在 Windows 上构建时需要对照编译错误和实际行为校正。
//
module;
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <windowsx.h>
#include <dwmapi.h>

export module yuri.platform.win32;

import std;
import yuri.platform;

namespace yuri::platform::win32 {

constexpr wchar_t kWindowClassName[] = L"yuri.ui.Window"; // 窗口类名
constexpr UINT kMessageFrame = WM_APP + 1;                // 请求帧回调时投递的私有消息
constexpr double kWheelStep = 120.0;                      // 滚轮一档对应的刻度
constexpr UINT kDpiBase = 96;                             // 缩放为 1 时的 DPI

class Win32Window;

/** 按客户区 DPI 调整窗口矩形的函数类型。 */
using AdjustRectForDpi = BOOL(WINAPI *)(LPRECT, DWORD, BOOL, DWORD, UINT);

/** 设置进程 DPI 感知模式的函数类型。 */
using SetDpiAwareness = BOOL(WINAPI *)(HANDLE);

AdjustRectForDpi adjust_rect_for_dpi =
  nullptr; // Windows 10 1703 起提供的按 DPI 调整函数，旧系统上为空

/**
 * 把 UTF-8 字符串转换成 UTF-16。
 * @param text UTF-8 文本
 * @return UTF-16 文本
 */
std::wstring widen(const std::string_view text) {
  if (text.empty()) return {};
  const int length =
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
  std::wstring result(static_cast<std::size_t>(std::max(length, 0)), L'\0');
  if (length > 0) {
    MultiByteToWideChar(
      CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length
    );
  }
  return result;
}

/**
 * 把 UTF-16 字符串转换成 UTF-8。
 * @param text UTF-16 文本
 * @return UTF-8 文本
 */
std::string narrow(const std::wstring_view text) {
  if (text.empty()) return {};
  const int length = WideCharToMultiByte(
    CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr
  );
  std::string result(static_cast<std::size_t>(std::max(length, 0)), '\0');
  if (length > 0) {
    WideCharToMultiByte(
      CP_UTF8,
      0,
      text.data(),
      static_cast<int>(text.size()),
      result.data(),
      length,
      nullptr,
      nullptr
    );
  }
  return result;
}

/**
 * 返回指针形状对应的系统光标资源名。
 * @param shape 框架的指针形状
 * @return 系统光标的资源名
 */
const wchar_t *cursor_name(const CursorShape shape) noexcept {
  switch (shape) {
    case CursorShape::IBeam: return IDC_IBEAM;
    case CursorShape::Crosshair: return IDC_CROSS;
    case CursorShape::Hand: return IDC_HAND;
    case CursorShape::HResize: return IDC_SIZEWE;
    case CursorShape::VResize: return IDC_SIZENS;
    case CursorShape::ResizeNWSE: return IDC_SIZENWSE;
    case CursorShape::ResizeNESW: return IDC_SIZENESW;
    case CursorShape::Move: return IDC_SIZEALL;
    case CursorShape::NotAllowed: return IDC_NO;
    case CursorShape::Arrow: break;
  }
  return IDC_ARROW;
}

/**
 * 返回窗口消息对应的鼠标按键。
 * @param message 窗口消息
 * @param wparam 消息的第一个参数，侧键的编号在它的高位
 * @return 对应的鼠标按键，不是按键消息时返回空
 */
std::optional<MouseButton> mouse_button(const UINT message, const WPARAM wparam) noexcept {
  switch (message) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP: return MouseButton::Left;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP: return MouseButton::Right;
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP: return MouseButton::Middle;
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP:
      return GET_XBUTTON_WPARAM(wparam) == XBUTTON1 ? MouseButton::Extra1 : MouseButton::Extra2;
    default: return std::nullopt;
  }
}

/**
 * 把虚拟键码转换为框架的按键。
 * @param wparam 虚拟键码
 * @param lparam 消息的第二个参数，修饰键靠其中的扫描码区分左右
 * @return 框架的按键
 */
Key translate_key(const WPARAM wparam, const LPARAM lparam) noexcept {
  UINT key = static_cast<UINT>(wparam);
  // Shift、Ctrl、Alt 的消息只给出通用键码，用扫描码换算出左右
  if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU) {
    const UINT specific =
      MapVirtualKeyW(static_cast<UINT>((lparam >> 16) & 0xff), MAPVK_VSC_TO_VK_EX);
    if (specific != 0) key = specific;
  }
  const auto symbol = [](const std::uint32_t value) noexcept {
    return static_cast<Key>(value);
  };
  if (key >= '0' && key <= '9') return symbol(key);
  if (key >= 'A' && key <= 'Z') return symbol(key - 'A' + 'a');
  if (key >= VK_F1 && key <= VK_F24) return symbol(0xffbe + key - VK_F1);
  if (key >= VK_NUMPAD0 && key <= VK_NUMPAD9) return symbol(0xffb0 + key - VK_NUMPAD0);
  switch (key) {
    case VK_SPACE: return Key::Space;
    case VK_RETURN: return Key::Enter;
    case VK_TAB: return Key::Tab;
    case VK_BACK: return Key::Backspace;
    case VK_ESCAPE: return Key::Escape;
    case VK_INSERT: return Key::Insert;
    case VK_DELETE: return Key::Delete;
    case VK_HOME: return Key::Home;
    case VK_END: return Key::End;
    case VK_PRIOR: return Key::PageUp;
    case VK_NEXT: return Key::PageDown;
    case VK_LEFT: return Key::Left;
    case VK_UP: return Key::Up;
    case VK_RIGHT: return Key::Right;
    case VK_DOWN: return Key::Down;
    case VK_LSHIFT: return Key::ShiftLeft;
    case VK_RSHIFT: return Key::ShiftRight;
    case VK_LCONTROL: return Key::ControlLeft;
    case VK_RCONTROL: return Key::ControlRight;
    case VK_LMENU: return Key::AltLeft;
    case VK_RMENU: return Key::AltRight;
    case VK_LWIN: return Key::SuperLeft;
    case VK_RWIN: return Key::SuperRight;
    case VK_APPS: return Key::Menu;
    case VK_SNAPSHOT: return Key::Print;
    case VK_SCROLL: return Key::ScrollLock;
    case VK_PAUSE: return Key::Pause;
    case VK_NUMLOCK: return Key::NumLock;
    case VK_CAPITAL: return Key::CapsLock;
    case VK_MULTIPLY: return Key::KeypadMultiply;
    case VK_ADD: return Key::KeypadAdd;
    case VK_SUBTRACT: return Key::KeypadSubtract;
    case VK_DECIMAL: return Key::KeypadDecimal;
    case VK_DIVIDE: return Key::KeypadDivide;
    case VK_OEM_1: return Key::Semicolon;
    case VK_OEM_PLUS: return Key::Equal;
    case VK_OEM_COMMA: return Key::Comma;
    case VK_OEM_MINUS: return Key::Minus;
    case VK_OEM_PERIOD: return Key::Period;
    case VK_OEM_2: return Key::Slash;
    case VK_OEM_3: return Key::Grave;
    case VK_OEM_4: return Key::BracketLeft;
    case VK_OEM_5: return Key::Backslash;
    case VK_OEM_6: return Key::BracketRight;
    case VK_OEM_7: return Key::Apostrophe;
    default: return Key::None;
  }
}

/**
 * 按客户区的逻辑尺寸算出包含边框和标题栏的窗口尺寸。
 * @param width 客户区宽度（逻辑像素）
 * @param height 客户区高度（逻辑像素）
 * @param style 窗口样式
 * @param ex_style 扩展窗口样式
 * @param dpi 客户区所在的 DPI
 * @return 窗口的宽和高
 */
std::pair<int, int> outer_size(
  const std::uint32_t width,
  const std::uint32_t height,
  const DWORD style,
  const DWORD ex_style,
  const UINT dpi
) {
  RECT rect { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
  if (adjust_rect_for_dpi != nullptr) {
    adjust_rect_for_dpi(&rect, style, FALSE, ex_style, dpi);
  } else {
    AdjustWindowRectEx(&rect, style, FALSE, ex_style);
  }
  return { static_cast<int>(rect.right - rect.left), static_cast<int>(rect.bottom - rect.top) };
}

/**
 * 窗口过程：把窗口消息交给创建它的 Win32Window。
 * @param window 窗口句柄
 * @param message 窗口消息
 * @param wparam 消息的第一个参数
 * @param lparam 消息的第二个参数
 * @return 消息的处理结果
 */
LRESULT CALLBACK window_procedure(HWND window, UINT message, WPARAM wparam, LPARAM lparam);

/**
 * 顶层窗口。窗口消息在窗口过程里翻译成 WindowEvent，按住按键期间捕获指针，
 * 所以指针移出客户区后移动和松开仍然到达。
 */
class Win32Window final : public NativeWindow {
public:
  /**
   * 创建初始隐藏的顶层窗口。
   * @param desc 窗口描述
   * @param handler 事件接收者，必须比窗口活得久
   * @throws std::runtime_error 窗口创建失败
   */
  Win32Window(const WindowDesc &desc, WindowHandler &handler);

  /** 销毁原生窗口。 */
  ~Win32Window() override;

  void show() override;
  void hide() override;
  void close() override;
  void focus() override;
  void set_title(std::string_view title) override;
  void set_size_limits(std::uint32_t min_width, std::uint32_t min_height) override;
  void set_content_size(std::uint32_t width, std::uint32_t height) override;
  void set_dark_title_bar(bool enabled) override;
  void set_position(int x, int y) override;
  [[nodiscard]] std::tuple<int, int, int, int> native_bounds() const override;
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
   * 在窗口创建时记下原生窗口句柄。
   * @param window 原生窗口句柄
   */
  void attach(const HWND window) noexcept {
    window_ = window;
  }

  /**
   * 把一条窗口消息翻译成 WindowEvent 并交给宿主。
   * @param message 窗口消息
   * @param wparam 消息的第一个参数
   * @param lparam 消息的第二个参数
   * @return 消息的处理结果
   */
  LRESULT handle_message(UINT message, WPARAM wparam, LPARAM lparam);

private:
  /**
   * 向宿主投递一个窗口事件。
   * @param event 窗口事件
   */
  void dispatch(const WindowEvent &event) {
    handler_.handle_event(event);
  }

  /** 读取当前按下的修饰键。 */
  [[nodiscard]] Modifiers modifiers() const noexcept;

  /**
   * 按客户区的像素尺寸更新内容尺寸和缩放。
   * @param pixel_width 客户区宽度（像素）
   * @param pixel_height 客户区高度（像素）
   */
  void update_metrics(std::uint32_t pixel_width, std::uint32_t pixel_height);

  /** 登记指针离开通知；每收到一次离开通知后需要重新登记。 */
  void track_leave() noexcept;

  /** 把当前指针形状应用到窗口上。 */
  void apply_cursor() noexcept;

  /**
   * 按窗口当前的样式与 DPI 设置客户区的逻辑尺寸。
   * @param width 内容宽度
   * @param height 内容高度
   */
  void resize_client(std::uint32_t width, std::uint32_t height);

  /**
   * 以非客户区按下开始系统的交互式拖动或缩放。
   * @param hit 非客户区的命中位置
   */
  void begin_system_drag(int hit);

  WindowHandler &handler_;                  // 事件接收者
  HWND window_ = nullptr;                   // 原生窗口句柄
  CursorShape cursor_ = CursorShape::Arrow; // 窗口想要的指针形状
  std::uint32_t width_ = 0;                 // 内容宽度（逻辑像素）
  std::uint32_t height_ = 0;                // 内容高度（逻辑像素）
  std::uint32_t min_width_ = 0;             // 最小内容宽度，0 表示不限制
  std::uint32_t min_height_ = 0;            // 最小内容高度，0 表示不限制
  float scale_ = 1.f;                       // 内容缩放
  std::uint16_t high_surrogate_ = 0;        // 等待低位代理项的 UTF-16 高位代理项
  std::uint8_t buttons_down_ = 0;           // 在本窗口上按下且尚未松开的按键位掩码
  bool visible_ = false;                    // 是否请求显示
  bool inside_ = false;                     // 指针是否在客户区内
  bool leave_tracked_ = false;              // 是否已登记指针离开通知
};

/**
 * 窗口过程：把窗口消息交给创建它的 Win32Window。
 * @param window 窗口句柄
 * @param message 窗口消息
 * @param wparam 消息的第一个参数
 * @param lparam 消息的第二个参数
 * @return 消息的处理结果
 */
LRESULT CALLBACK
window_procedure(const HWND window, const UINT message, const WPARAM wparam, const LPARAM lparam) {
  // 创建时把对象地址存进窗口，之后每条消息都按它找回所属的窗口
  auto *self = reinterpret_cast<Win32Window *>(GetWindowLongPtrW(window, GWLP_USERDATA));
  if (message == WM_NCCREATE) {
    const auto *const create = reinterpret_cast<CREATESTRUCTW *>(lparam);
    self = static_cast<Win32Window *>(create->lpCreateParams);
    SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    if (self != nullptr) self->attach(window);
  }
  if (self == nullptr) return DefWindowProcW(window, message, wparam, lparam);
  return self->handle_message(message, wparam, lparam);
}

Win32Window::Win32Window(const WindowDesc &desc, WindowHandler &handler) :
  handler_(handler), width_(desc.width), height_(desc.height) {
  const bool decorated = desc.hints.decorated;
  DWORD style = decorated ? WS_OVERLAPPEDWINDOW : WS_POPUP;
  if (!desc.hints.resizable) {
    style &= ~(WS_THICKFRAME | WS_MAXIMIZEBOX);
  } else if (!decorated) {
    // 没有标题栏但允许调整大小时保留缩放边框
    style |= WS_THICKFRAME;
  }
  DWORD ex_style = desc.hints.tool_window ? WS_EX_TOOLWINDOW : WS_EX_APPWINDOW;
  if (desc.hints.floating) ex_style |= WS_TOPMOST;

  const auto [outer_width, outer_height] =
    outer_size(width_, height_, style, ex_style, GetDpiForSystem());
  window_ = CreateWindowExW(
    ex_style,
    kWindowClassName,
    widen(desc.title).c_str(),
    style,
    CW_USEDEFAULT,
    CW_USEDEFAULT,
    outer_width,
    outer_height,
    nullptr,
    nullptr,
    GetModuleHandleW(nullptr),
    this
  );
  if (window_ == nullptr) {
    throw std::runtime_error(std::format("创建窗口失败，错误码 {}", GetLastError()));
  }

  if (desc.hints.transparent) {
    // 让 DWM 按预乘 Alpha 合成窗口像素：空区域的模糊背后只打开透明，不产生模糊
    HRGN region = CreateRectRgn(0, 0, -1, -1);
    DWM_BLURBEHIND blur {};
    blur.dwSize = sizeof(blur);
    blur.dwFlags = DWM_BB_ENABLE | DWM_BB_BLURREGION;
    blur.fEnable = TRUE;
    blur.hRgnBlur = region;
    DwmEnableBlurBehindWindow(window_, &blur);
    if (region != nullptr) DeleteObject(region);
  }
  update_metrics(pixel_size().first, pixel_size().second);
}

Win32Window::~Win32Window() {
  if (window_ != nullptr) DestroyWindow(window_);
}

void Win32Window::show() {
  if (visible_ || window_ == nullptr) return;
  visible_ = true;
  ShowWindow(window_, SW_SHOWNORMAL);
}

void Win32Window::hide() {
  if (!visible_ || window_ == nullptr) return;
  visible_ = false;
  ShowWindow(window_, SW_HIDE);
}

void Win32Window::close() {
  // 关闭与否由宿主收到 CloseRequested 后决定，资源也由宿主释放
  dispatch(CloseRequested {});
}

void Win32Window::focus() {
  if (window_ != nullptr) SetForegroundWindow(window_);
}

void Win32Window::set_title(const std::string_view title) {
  if (window_ != nullptr) SetWindowTextW(window_, widen(title).c_str());
}

void Win32Window::set_size_limits(const std::uint32_t min_width, const std::uint32_t min_height) {
  min_width_ = min_width;
  min_height_ = min_height;
}

void Win32Window::set_content_size(const std::uint32_t width, const std::uint32_t height) {
  resize_client(width, height);
}

void Win32Window::set_dark_title_bar(const bool enabled) {
  if (window_ == nullptr) return;
  // 20 对应 DWMWA_USE_IMMERSIVE_DARK_MODE，旧版 Windows 使用 19
  const BOOL dark = enabled ? TRUE : FALSE;
  if (FAILED(DwmSetWindowAttribute(window_, 20, &dark, sizeof(dark)))) {
    DwmSetWindowAttribute(window_, 19, &dark, sizeof(dark));
  }
}

void Win32Window::set_position(const int x, const int y) {
  if (window_ == nullptr) return;
  SetWindowPos(window_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

std::tuple<int, int, int, int> Win32Window::native_bounds() const {
  if (window_ == nullptr) return { 0, 0, 0, 0 };
  RECT client {};
  GetClientRect(window_, &client);
  POINT origin { 0, 0 };
  ClientToScreen(window_, &origin);
  // 返回逻辑像素：屏幕位置本身已经是逻辑坐标，客户区尺寸按缩放换算
  const float factor = scale();
  return {
    origin.x,
    origin.y,
    static_cast<int>(std::lround(static_cast<float>(client.right) / factor)),
    static_cast<int>(std::lround(static_cast<float>(client.bottom) / factor)),
  };
}

bool Win32Window::is_visible() const noexcept {
  return visible_ && window_ != nullptr && IsWindowVisible(window_) != FALSE;
}

bool Win32Window::is_focused() const noexcept {
  return window_ != nullptr && GetFocus() == window_;
}

bool Win32Window::is_ready() const noexcept {
  // 最小化的窗口客户区尺寸为零，没有可绘制的内容
  return visible_ && window_ != nullptr && IsIconic(window_) == FALSE;
}

std::pair<std::uint32_t, std::uint32_t> Win32Window::content_size() const noexcept {
  return { width_, height_ };
}

std::pair<std::uint32_t, std::uint32_t> Win32Window::pixel_size() const noexcept {
  if (window_ == nullptr) return { 0, 0 };
  RECT client {};
  GetClientRect(window_, &client);
  return {
    static_cast<std::uint32_t>(std::max<LONG>(client.right, 0)),
    static_cast<std::uint32_t>(std::max<LONG>(client.bottom, 0)),
  };
}

float Win32Window::scale() const noexcept {
  if (window_ == nullptr) return scale_;
  const UINT dpi = GetDpiForWindow(window_);
  return dpi == 0 ? 1.f : static_cast<float>(dpi) / static_cast<float>(kDpiBase);
}

void Win32Window::set_cursor(const CursorShape shape) {
  if (cursor_ == shape) return;
  cursor_ = shape;
  apply_cursor();
}

void Win32Window::request_frame() {
  // Win32 没有合成器帧回调；呈现按垂直同步阻塞，之后用一条私有消息放行下一帧
  if (window_ != nullptr) PostMessageW(window_, kMessageFrame, 0, 0);
}

void Win32Window::begin_move(const std::uint32_t serial) {
  static_cast<void>(serial);
  begin_system_drag(HTCAPTION);
}

void Win32Window::begin_resize(const ResizeEdge edge, const std::uint32_t serial) {
  static_cast<void>(serial);
  // 顺序与 ResizeEdge 一致：无、上、下、左、左上、左下、右、右上、右下
  static constexpr int hits[] = {
    HTNOWHERE, HTTOP, HTBOTTOM, HTLEFT, HTTOPLEFT, HTBOTTOMLEFT, HTRIGHT, HTTOPRIGHT, HTBOTTOMRIGHT,
  };
  const auto index = static_cast<std::size_t>(edge);
  begin_system_drag(index < std::size(hits) ? hits[index] : HTNOWHERE);
}

NativeWindowHandle Win32Window::native_handle() const noexcept {
  return {
    NativeWindowHandle::Kind::Win32, // kind
    nullptr,                         // display
    nullptr,                         // surface
    GetModuleHandleW(nullptr),       // instance
    window_,                         // window
  };
}

LRESULT Win32Window::handle_message(const UINT message, const WPARAM wparam, const LPARAM lparam) {
  switch (message) {
    case kMessageFrame: dispatch(FramePresented {}); return 0;
    case WM_CLOSE: dispatch(CloseRequested {}); return 0;
    case WM_SIZE:
      if (wparam != SIZE_MINIMIZED) {
        update_metrics(LOWORD(lparam), HIWORD(lparam));
        dispatch(Resize { width_, height_ });
      }
      return 0;
    case WM_DPICHANGED:
      // 系统在第二个参数里给出按新 DPI 调整后的建议位置和大小
      update_metrics(0, 0);
      scale_ = static_cast<float>(HIWORD(wparam)) / static_cast<float>(kDpiBase);
      if (const auto *const suggested = reinterpret_cast<const RECT *>(lparam)) {
        SetWindowPos(
          window_,
          nullptr,
          suggested->left,
          suggested->top,
          suggested->right - suggested->left,
          suggested->bottom - suggested->top,
          SWP_NOZORDER | SWP_NOACTIVATE
        );
      }
      dispatch(ScaleChanged { scale_ });
      return 0;
    case WM_SETFOCUS: dispatch(FocusChanged { true }); return 0;
    case WM_KILLFOCUS: dispatch(FocusChanged { false }); return 0;
    case WM_MOUSEMOVE: {
      const float x = static_cast<float>(GET_X_LPARAM(lparam));
      const float y = static_cast<float>(GET_Y_LPARAM(lparam));
      if (!inside_) {
        inside_ = true;
        dispatch(PointerEnter { x, y });
      }
      track_leave();
      dispatch(PointerMotion { x, y });
      return 0;
    }
    case WM_MOUSELEAVE:
      // 捕获期间系统不投递离开通知，所以收到它时按键必然已经松开
      inside_ = false;
      leave_tracked_ = false;
      dispatch(PointerLeave {});
      return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
    case WM_MBUTTONDOWN:
    case WM_MBUTTONUP:
    case WM_XBUTTONDOWN:
    case WM_XBUTTONUP: {
      const auto button = mouse_button(message, wparam);
      if (!button.has_value()) break;
      const float x = static_cast<float>(GET_X_LPARAM(lparam));
      const float y = static_cast<float>(GET_Y_LPARAM(lparam));
      const bool pressed = message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN
                           || message == WM_MBUTTONDOWN || message == WM_XBUTTONDOWN;
      const auto mask = static_cast<std::uint8_t>(1u << static_cast<unsigned>(*button));
      inside_ = true;
      if (pressed) {
        // 第一个按键按下时捕获指针，之后移出客户区也继续收到移动和松开
        if (buttons_down_ == 0) SetCapture(window_);
        buttons_down_ = static_cast<std::uint8_t>(buttons_down_ | mask);
      } else {
        buttons_down_ = static_cast<std::uint8_t>(buttons_down_ & ~mask);
        if (buttons_down_ == 0) {
          ReleaseCapture();
          track_leave();
        }
      }
      dispatch(PointerButton { x, y, *button, pressed });
      return 0;
    }
    case WM_CAPTURECHANGED:
      // 捕获被系统或其他窗口拿走：把还按着的按键当成在原位松开
      for (std::uint8_t index = 0; index < kMouseButtonCount; ++index) {
        if ((buttons_down_ & (1u << index)) == 0) continue;
        dispatch(PointerButton { 0.f, 0.f, static_cast<MouseButton>(index), false });
      }
      buttons_down_ = 0;
      return 0;
    case WM_MOUSEWHEEL:
    case WM_MOUSEHWHEEL: {
      // 滚轮消息携带屏幕坐标，换算到客户区
      POINT point { GET_X_LPARAM(lparam), GET_Y_LPARAM(lparam) };
      ScreenToClient(window_, &point);
      const float steps = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wparam) / kWheelStep);
      dispatch(
        PointerAxis {
          static_cast<float>(point.x),
          static_cast<float>(point.y),
          message == WM_MOUSEHWHEEL ? steps : 0.f,
          message == WM_MOUSEWHEEL ? steps : 0.f,
        }
      );
      return 0;
    }
    case WM_SETCURSOR:
      if (LOWORD(lparam) == HTCLIENT) {
        apply_cursor();
        return TRUE;
      }
      break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
      // 交给默认处理，Alt+F4 等系统快捷键才会继续生效
      dispatch(KeyPress { translate_key(wparam, lparam), modifiers(), (lparam & (1u << 30)) != 0 });
      break;
    case WM_KEYUP:
    case WM_SYSKEYUP: dispatch(KeyRelease { translate_key(wparam, lparam), modifiers() }); break;
    case WM_CHAR: {
      const auto unit = static_cast<std::uint16_t>(wparam);
      if (unit < 0x20 || unit == 0x7f) return 0; // 控制字符已经由按键事件表达
      if (unit >= 0xd800 && unit <= 0xdbff) {
        high_surrogate_ = unit; // 代理对的高位，等低位到达后再合成字符
        return 0;
      }
      std::wstring text;
      if (unit >= 0xdc00 && unit <= 0xdfff && high_surrogate_ != 0) {
        text.push_back(static_cast<wchar_t>(high_surrogate_));
        high_surrogate_ = 0;
      }
      text.push_back(static_cast<wchar_t>(unit));
      dispatch(TextInput { narrow(text) });
      return 0;
    }
    case WM_GETMINMAXINFO: {
      if (min_width_ == 0 && min_height_ == 0) break;
      const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE));
      const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_EXSTYLE));
      const UINT dpi = GetDpiForWindow(window_);
      const auto [outer_width, outer_height] =
        outer_size(min_width_, min_height_, style, ex_style, dpi);
      const auto info = reinterpret_cast<MINMAXINFO *>(lparam);
      info->ptMinTrackSize.x = outer_width;
      info->ptMinTrackSize.y = outer_height;
      return 0;
    }
    case WM_ERASEBKGND:
      // 每帧整幅重绘，不擦除背景可以避免闪烁
      return 1;
    case WM_NCDESTROY: window_ = nullptr; return 0;
    default: break;
  }
  return DefWindowProcW(window_, message, wparam, lparam);
}

Modifiers Win32Window::modifiers() const noexcept {
  auto result = Modifiers::None;
  if (GetKeyState(VK_SHIFT) < 0) result |= Modifiers::Shift;
  if (GetKeyState(VK_CONTROL) < 0) result |= Modifiers::Control;
  if (GetKeyState(VK_MENU) < 0) result |= Modifiers::Alt;
  if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) result |= Modifiers::Super;
  if ((GetKeyState(VK_CAPITAL) & 1) != 0) result |= Modifiers::CapsLock;
  if ((GetKeyState(VK_NUMLOCK) & 1) != 0) result |= Modifiers::NumLock;
  return result;
}

void Win32Window::update_metrics(
  const std::uint32_t pixel_width,
  const std::uint32_t pixel_height
) {
  const float factor = scale();
  scale_ = factor;
  // 客户区像素按缩放换算回逻辑像素；像素为零时保留现有尺寸
  if (pixel_width != 0) width_ = static_cast<std::uint32_t>(std::lround(pixel_width / factor));
  if (pixel_height != 0) height_ = static_cast<std::uint32_t>(std::lround(pixel_height / factor));
}

void Win32Window::track_leave() noexcept {
  if (leave_tracked_ || window_ == nullptr) return;
  TRACKMOUSEEVENT track {};
  track.cbSize = sizeof(track);
  track.dwFlags = TME_LEAVE;
  track.hwndTrack = window_;
  leave_tracked_ = TrackMouseEvent(&track) != FALSE;
}

void Win32Window::apply_cursor() noexcept {
  if (window_ == nullptr) return;
  // 光标只对当前线程的窗口生效，指针不在本窗口时由系统处理
  POINT point {};
  GetCursorPos(&point);
  const HWND under = WindowFromPoint(point);
  if (under == window_ || IsChild(window_, under))
    SetCursor(LoadCursorW(nullptr, cursor_name(cursor_)));
}

void Win32Window::resize_client(const std::uint32_t width, const std::uint32_t height) {
  if (window_ == nullptr || width == 0 || height == 0) return;
  const DWORD style = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_STYLE));
  const DWORD ex_style = static_cast<DWORD>(GetWindowLongPtrW(window_, GWL_EXSTYLE));
  const auto [outer_width, outer_height] =
    outer_size(width, height, style, ex_style, GetDpiForWindow(window_));
  // WM_SIZE 随后到达，内容尺寸在那时更新
  SetWindowPos(
    window_, nullptr, 0, 0, outer_width, outer_height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE
  );
}

void Win32Window::begin_system_drag(const int hit) {
  if (window_ == nullptr || hit == HTNOWHERE) return;
  POINT point {};
  GetCursorPos(&point);
  // 交给默认窗口过程，由它进入系统的移动或缩放循环
  SendMessageW(window_, WM_NCLBUTTONDOWN, static_cast<WPARAM>(hit), MAKELPARAM(point.x, point.y));
}

/**
 * Win32 事件循环：窗口消息和唤醒事件都在创建它的线程上等待。
 * 消息队列属于线程，所以平台连接与全部窗口必须在同一线程上创建和使用。
 */
class Win32Display final : public Display {
public:
  /** 设置 DPI 感知、注册窗口类并创建唤醒事件。 */
  Win32Display();

  /** 关闭唤醒事件并注销窗口类；全部窗口必须在此之前销毁。 */
  ~Win32Display() override;

  bool poll() override;
  bool wait(std::optional<std::chrono::milliseconds> timeout) override;
  void wake() noexcept override;
  [[nodiscard]] bool is_alive() const noexcept override;
  [[nodiscard]] std::unique_ptr<NativeWindow>
  create_window(const WindowDesc &desc, WindowHandler &handler) override;

private:
  /**
   * 取出并处理消息队列里现有的全部消息。
   * @return 是否处理了消息
   */
  bool pump();

  HANDLE wake_event_ = nullptr; // 唤醒事件，其他线程投递任务时触发
  bool alive_ = true;           // 事件循环是否仍然可用
};

Win32Display::Win32Display() {
  // 按 DPI 感知后，鼠标坐标和窗口尺寸以逻辑像素投递，帧缓冲尺寸按显示器的 DPI 换算。
  // 常量 -4 对应 DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2，旧版 Windows
  // 上取不到函数，保持系统默认。
  const HANDLE per_monitor_v2 = reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-4));
  const auto set_awareness = reinterpret_cast<SetDpiAwareness>(
    GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetProcessDpiAwarenessContext")
  );
  if (set_awareness != nullptr) {
    set_awareness(per_monitor_v2);
  }
  adjust_rect_for_dpi = reinterpret_cast<AdjustRectForDpi>(
    GetProcAddress(GetModuleHandleW(L"user32.dll"), "AdjustWindowRectExForDpi")
  );

  WNDCLASSEXW window_class {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = window_procedure;
  window_class.hInstance = GetModuleHandleW(nullptr);
  window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  window_class.lpszClassName = kWindowClassName;
  // 同一个进程里重复创建连接时窗口类已经存在，不算错误
  if (RegisterClassExW(&window_class) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
    throw std::runtime_error(std::format("注册窗口类失败，错误码 {}", GetLastError()));
  }

  // 自动复位事件：每次唤醒恰好放行一次等待
  wake_event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  if (wake_event_ == nullptr) {
    UnregisterClassW(kWindowClassName, GetModuleHandleW(nullptr));
    throw std::runtime_error(std::format("创建事件循环的唤醒事件失败，错误码 {}", GetLastError()));
  }
}

Win32Display::~Win32Display() {
  if (wake_event_ != nullptr) CloseHandle(wake_event_);
  UnregisterClassW(kWindowClassName, GetModuleHandleW(nullptr));
}

bool Win32Display::pump() {
  bool handled = false;
  MSG message {};
  while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
    if (message.message == WM_QUIT) {
      alive_ = false;
      break;
    }
    TranslateMessage(&message);
    DispatchMessageW(&message);
    handled = true;
  }
  return handled;
}

bool Win32Display::poll() {
  return alive_ && pump();
}

bool Win32Display::wait(const std::optional<std::chrono::milliseconds> timeout) {
  if (!alive_) return false;
  if (pump()) return true;

  // 毫秒数溢出时按最大的有限等待处理
  constexpr auto kLongest = static_cast<long long>(INFINITE) - 1;
  const DWORD milliseconds =
    timeout.has_value() ? static_cast<DWORD>(std::clamp<long long>(timeout->count(), 0, kLongest)) :
                          INFINITE;
  // MWMO_INPUTAVAILABLE：队列里即使已有消息也立即返回，不会错过先于等待到达的消息
  MsgWaitForMultipleObjectsEx(1, &wake_event_, milliseconds, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
  return pump();
}

void Win32Display::wake() noexcept {
  if (wake_event_ != nullptr) SetEvent(wake_event_);
}

bool Win32Display::is_alive() const noexcept {
  return alive_;
}

std::unique_ptr<NativeWindow>
Win32Display::create_window(const WindowDesc &desc, WindowHandler &handler) {
  return std::make_unique<Win32Window>(desc, handler);
}

} // namespace yuri::platform::win32

export namespace yuri::platform::win32 {

/**
 * 初始化 Win32 事件循环。
 * @return 平台连接
 * @throws std::runtime_error 窗口类注册失败或唤醒事件创建失败
 */
[[nodiscard]] std::unique_ptr<Display> connect();

} // namespace yuri::platform::win32

namespace yuri::platform::win32 {

std::unique_ptr<Display> connect() {
  return std::make_unique<Win32Display>();
}

} // namespace yuri::platform::win32
