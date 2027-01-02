//
// Win32 平台后端。
// 本模块通过 import win32; 访问所有 Win32 系统 API，不直接包含 Windows 头文件，对外只导出
// connect()。 事件循环只等待两种来源：本线程的消息队列和唤醒事件；窗口消息在窗口过程里翻译成
// WindowEvent。
//
export module yuri.platform.win32;

import std;
import win32;
import yuri.platform;

namespace yuri::platform::win32 {

constexpr wchar_t kWindowClassName[] = L"yuri.ui.Window";     // 窗口类名
constexpr ::win32::UINT kMessageFrame = ::win32::kWmApp + 1u; // 请求帧回调时投递的私有消息
constexpr double kWheelStep = 120.0;                          // 滚轮一档对应的刻度
constexpr ::win32::UINT kDpiBase = 96;                        // 缩放为 1 时的 DPI

class Win32Window;

::win32::AdjustRectForDpiFn adjust_rect_for_dpi =
  nullptr; // Windows 10 1703 起提供的按 DPI 调整函数，旧系统上为空

/**
 * 把 UTF-8 字符串转换成 UTF-16。
 * @param text UTF-8 文本
 * @return UTF-16 文本
 */
std::wstring widen(const std::string_view text) {
  if (text.empty()) {
    return {};
  }
  const int length = ::win32::MultiByteToWideChar(
    ::win32::kCpUtf8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0
  );
  std::wstring result(static_cast<std::size_t>(std::max(length, 0)), L'\0');
  if (length > 0) {
    ::win32::MultiByteToWideChar(
      ::win32::kCpUtf8, 0, text.data(), static_cast<int>(text.size()), result.data(), length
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
  if (text.empty()) {
    return {};
  }
  const int length = ::win32::WideCharToMultiByte(
    ::win32::kCpUtf8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr
  );
  std::string result(static_cast<std::size_t>(std::max(length, 0)), '\0');
  if (length > 0) {
    ::win32::WideCharToMultiByte(
      ::win32::kCpUtf8,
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
    case CursorShape::IBeam: return ::win32::idc_ibeam();
    case CursorShape::Crosshair: return ::win32::idc_cross();
    case CursorShape::Hand: return ::win32::idc_hand();
    case CursorShape::HResize: return ::win32::idc_sizewe();
    case CursorShape::VResize: return ::win32::idc_sizens();
    case CursorShape::ResizeNWSE: return ::win32::idc_sizenwse();
    case CursorShape::ResizeNESW: return ::win32::idc_sizenesw();
    case CursorShape::Move: return ::win32::idc_sizeall();
    case CursorShape::NotAllowed: return ::win32::idc_no();
    case CursorShape::Arrow: break;
  }
  return ::win32::idc_arrow();
}

/**
 * 返回窗口消息对应的鼠标按键。
 * @param message 窗口消息
 * @param wparam 消息的第一个参数，侧键的编号在它的高位
 * @return 对应的鼠标按键，不是按键消息时返回空
 */
std::optional<MouseButton>
mouse_button(const ::win32::UINT message, const ::win32::WPARAM wparam) noexcept {
  switch (message) {
    case ::win32::kWmLButtonDown:
    case ::win32::kWmLButtonUp: return MouseButton::Left;
    case ::win32::kWmRButtonDown:
    case ::win32::kWmRButtonUp: return MouseButton::Right;
    case ::win32::kWmMButtonDown:
    case ::win32::kWmMButtonUp: return MouseButton::Middle;
    case ::win32::kWmXButtonDown:
    case ::win32::kWmXButtonUp:
      return ::win32::get_xbutton_wparam(wparam) == ::win32::kXButton1 ?
               MouseButton::Extra1 :
               MouseButton::Extra2;
    default: return std::nullopt;
  }
}

/**
 * 把虚拟键码转换为框架的按键。
 * @param wparam 虚拟键码
 * @param lparam 消息的第二个参数，修饰键靠其中的扫描码区分左右
 * @return 框架的按键
 */
Key translate_key(const ::win32::WPARAM wparam, const ::win32::LPARAM lparam) noexcept {
  ::win32::UINT key = static_cast<::win32::UINT>(wparam);
  // Shift、Ctrl、Alt 的消息只给出通用键码，用扫描码换算出左右
  if (key == ::win32::kVkShift || key == ::win32::kVkControl || key == ::win32::kVkMenu) {
    const ::win32::UINT specific = ::win32::MapVirtualKeyW(
      static_cast<::win32::UINT>((static_cast<std::uintptr_t>(lparam) >> 16u) & 0xffu),
      ::win32::kMapVkVscToVkEx
    );
    if (specific != 0) {
      key = specific;
    }
  }
  const auto symbol = [](const std::uint32_t value) noexcept {
    return static_cast<Key>(value);
  };
  if (key >= '0' && key <= '9') {
    return symbol(key);
  }
  if (key >= 'A' && key <= 'Z') {
    return symbol(key - 'A' + 'a');
  }
  if (key >= ::win32::kVkF1 && key <= ::win32::kVkF24) {
    return symbol(0xffbe + key - ::win32::kVkF1);
  }
  if (key >= ::win32::kVkNumpad0 && key <= ::win32::kVkNumpad9) {
    return symbol(0xffb0 + key - ::win32::kVkNumpad0);
  }
  switch (key) {
    case ::win32::kVkSpace: return Key::Space;
    case ::win32::kVkReturn: return Key::Enter;
    case ::win32::kVkTab: return Key::Tab;
    case ::win32::kVkBack: return Key::Backspace;
    case ::win32::kVkEscape: return Key::Escape;
    case ::win32::kVkInsert: return Key::Insert;
    case ::win32::kVkDelete: return Key::Delete;
    case ::win32::kVkHome: return Key::Home;
    case ::win32::kVkEnd: return Key::End;
    case ::win32::kVkPrior: return Key::PageUp;
    case ::win32::kVkNext: return Key::PageDown;
    case ::win32::kVkLeft: return Key::Left;
    case ::win32::kVkUp: return Key::Up;
    case ::win32::kVkRight: return Key::Right;
    case ::win32::kVkDown: return Key::Down;
    case ::win32::kVkLShift: return Key::ShiftLeft;
    case ::win32::kVkRShift: return Key::ShiftRight;
    case ::win32::kVkLControl: return Key::ControlLeft;
    case ::win32::kVkRControl: return Key::ControlRight;
    case ::win32::kVkLMenu: return Key::AltLeft;
    case ::win32::kVkRMenu: return Key::AltRight;
    case ::win32::kVkLWin: return Key::SuperLeft;
    case ::win32::kVkRWin: return Key::SuperRight;
    case ::win32::kVkApps: return Key::Menu;
    case ::win32::kVkSnapshot: return Key::Print;
    case ::win32::kVkScroll: return Key::ScrollLock;
    case ::win32::kVkPause: return Key::Pause;
    case ::win32::kVkNumLock: return Key::NumLock;
    case ::win32::kVkCapital: return Key::CapsLock;
    case ::win32::kVkMultiply: return Key::KeypadMultiply;
    case ::win32::kVkAdd: return Key::KeypadAdd;
    case ::win32::kVkSubtract: return Key::KeypadSubtract;
    case ::win32::kVkDecimal: return Key::KeypadDecimal;
    case ::win32::kVkDivide: return Key::KeypadDivide;
    case ::win32::kVkOem1: return Key::Semicolon;
    case ::win32::kVkOemPlus: return Key::Equal;
    case ::win32::kVkOemComma: return Key::Comma;
    case ::win32::kVkOemMinus: return Key::Minus;
    case ::win32::kVkOemPeriod: return Key::Period;
    case ::win32::kVkOem2: return Key::Slash;
    case ::win32::kVkOem3: return Key::Grave;
    case ::win32::kVkOem4: return Key::BracketLeft;
    case ::win32::kVkOem5: return Key::Backslash;
    case ::win32::kVkOem6: return Key::BracketRight;
    case ::win32::kVkOem7: return Key::Apostrophe;
    default: return Key::None;
  }
}

/**
 * 按客户区的逻辑尺寸与 DPI 算出包含边框和标题栏的物理像素窗口尺寸。
 * @param width 客户区宽度（逻辑像素）
 * @param height 客户区高度（逻辑像素）
 * @param style 窗口样式
 * @param ex_style 扩展窗口样式
 * @param dpi 客户区所在的 DPI
 * @return 窗口的物理像素宽和高
 */
std::pair<int, int> outer_size(
  const std::uint32_t width,
  const std::uint32_t height,
  const ::win32::DWORD style,
  const ::win32::DWORD ex_style,
  const ::win32::UINT dpi
) {
  const float factor = dpi == 0 ? 1.0f : static_cast<float>(dpi) / static_cast<float>(kDpiBase);
  ::win32::RECT rect {
    0,
    0,
    static_cast<::win32::LONG>(std::lround(static_cast<float>(width) * factor)),
    static_cast<::win32::LONG>(std::lround(static_cast<float>(height) * factor)),
  };
  if (adjust_rect_for_dpi != nullptr) {
    adjust_rect_for_dpi(&rect, style, ::win32::kFalse, ex_style, dpi);
  } else {
    ::win32::AdjustWindowRectEx(&rect, style, ::win32::kFalse, ex_style);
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
::win32::LRESULT __stdcall window_procedure(
  ::win32::HWND window,
  ::win32::UINT message,
  ::win32::WPARAM wparam,
  ::win32::LPARAM lparam
);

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
   * 在窗口创建时记下原生窗口句柄。
   * @param window 原生窗口句柄
   */
  void attach(const ::win32::HWND window) noexcept {
    window_ = window;
  }

  /**
   * 把一条窗口消息翻译成 WindowEvent 并交给宿主。
   * @param message 窗口消息
   * @param wparam 消息的第一个参数
   * @param lparam 消息的第二个参数
   * @return 消息的处理结果
   */
  ::win32::LRESULT
  handle_message(::win32::UINT message, ::win32::WPARAM wparam, ::win32::LPARAM lparam);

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

  /** 把客户区物理像素坐标换算为逻辑像素坐标。 */
  [[nodiscard]] std::pair<float, float> to_logical(const int px, const int py) const noexcept {
    const float inv = scale_ > 0.0f ? 1.0f / scale_ : 1.0f;
    return { static_cast<float>(px) * inv, static_cast<float>(py) * inv };
  }

  /**
   * 按客户区的像素尺寸更新内容尺寸和缩放。
   * @param pixel_width 客户区宽度（像素）
   * @param pixel_height 客户区高度（像素）
   */
  void update_metrics(std::uint32_t pixel_width, std::uint32_t pixel_height);

  /** 登记指针离开通知；每收到一次离开通知后需要重新登记。 */
  void track_leave() noexcept;

  /** 按当前缩放把输入区域换算成物理像素并设置到原生窗口。 */
  void apply_input_region() const;

  /** 输入区域变化后，按指针的真实位置补发进入或离开。 */
  void sync_pointer_inside();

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
  ::win32::HWND window_ = nullptr;          // 原生窗口句柄
  CursorShape cursor_ = CursorShape::Arrow; // 窗口想要的指针形状
  std::uint32_t width_ = 0;                 // 内容宽度（逻辑像素）
  std::uint32_t height_ = 0;                // 内容高度（逻辑像素）
  std::uint32_t min_width_ = 0;             // 最小内容宽度，0 表示不限制
  std::uint32_t min_height_ = 0;            // 最小内容高度，0 表示不限制
  float scale_ = 1.f;                       // 内容缩放
  std::uint16_t high_surrogate_ = 0;        // 等待低位代理项的 UTF-16 高位代理项
  std::uint8_t buttons_down_ = 0;           // 在本窗口上按下且尚未松开的按键位掩码
  std::vector<InputRect> input_region_;     // 最近设置的输入区域（逻辑像素），为空表示整个窗口
  bool focus_on_show_ = true;               // 显示时是否请求焦点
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
::win32::LRESULT __stdcall window_procedure(
  const ::win32::HWND window,
  const ::win32::UINT message,
  const ::win32::WPARAM wparam,
  const ::win32::LPARAM lparam
) {
  // 创建时把对象地址存进窗口，之后每条消息都按它找回所属的窗口
  auto *self =
    reinterpret_cast<Win32Window *>(::win32::GetWindowLongPtrW(window, ::win32::kGwlpUserData));
  if (message == ::win32::kWmNcCreate) {
    const auto *const create = reinterpret_cast<const ::win32::CREATESTRUCTW *>(lparam);
    self = static_cast<Win32Window *>(create->lpCreateParams);
    ::win32::SetWindowLongPtrW(
      window, ::win32::kGwlpUserData, reinterpret_cast<::win32::LONG_PTR>(self)
    );
    if (self != nullptr) {
      self->attach(window);
    }
  }
  if (self == nullptr) {
    return ::win32::DefWindowProcW(window, message, wparam, lparam);
  }
  return self->handle_message(message, wparam, lparam);
}

Win32Window::Win32Window(const WindowDesc &desc, WindowHandler &handler) :
  handler_(handler), width_(desc.width), height_(desc.height),
  focus_on_show_(desc.hints.focus_on_show) {
  const bool decorated = desc.hints.decorated;
  ::win32::DWORD style = decorated ? ::win32::kWsOverlappedWindow : ::win32::kWsPopup;
  if (!desc.hints.resizable) {
    style &= ~(::win32::kWsThickFrame | ::win32::kWsMaximizeBox);
  } else if (!decorated) {
    // 没有标题栏但允许调整大小时保留缩放边框
    style |= ::win32::kWsThickFrame;
  }
  ::win32::DWORD ex_style =
    desc.hints.tool_window ? ::win32::kWsExToolWindow : ::win32::kWsExAppWindow;
  if (desc.hints.floating) {
    ex_style |= ::win32::kWsExTopMost;
  }

  const ::win32::UINT system_dpi = ::win32::GetDpiForSystem();
  const auto [outer_width, outer_height] = outer_size(width_, height_, style, ex_style, system_dpi);
  int x = ::win32::kCwUseDefault;
  int y = ::win32::kCwUseDefault;
  if (desc.hints.centered) {
    ::win32::RECT work {};
    if (::win32::SystemParametersInfoW(::win32::kSpiGetWorkArea, 0, &work, 0) != 0) {
      // 在主显示器工作区居中；窗口比工作区大时贴住工作区左上角
      x = std::max(work.left, work.left + (work.right - work.left - outer_width) / 2);
      y = std::max(work.top, work.top + (work.bottom - work.top - outer_height) / 2);
    }
  }
  window_ = ::win32::CreateWindowExW(
    ex_style,
    kWindowClassName,
    widen(desc.title).c_str(),
    style,
    x,
    y,
    outer_width,
    outer_height,
    nullptr,
    nullptr,
    ::win32::GetModuleHandleW(nullptr),
    this
  );
  if (window_ == nullptr) {
    throw std::runtime_error(std::format("创建窗口失败，错误码 {}", ::win32::GetLastError()));
  }

  if (desc.hints.transparent) {
    // 让 DWM 按预乘 Alpha 合成窗口像素：空区域的模糊背后只打开透明，不产生模糊
    ::win32::HRGN region = ::win32::CreateRectRgn(0, 0, -1, -1);
    ::win32::DWM_BLURBEHIND blur {};
    blur.dwFlags = ::win32::kDwmBbEnable | ::win32::kDwmBbBlurRegion;
    blur.fEnable = ::win32::kTrue;
    blur.hRgnBlur = region;
    ::win32::DwmEnableBlurBehindWindow(window_, &blur);
    if (region != nullptr) {
      ::win32::DeleteObject(region);
    }
  }

  // 上面的尺寸按系统 DPI 换算；多显示器缩放不同时，窗口实际落在的显示器 DPI 可能是另一个值，
  // 按它重算一次，客户区的逻辑尺寸才与请求的一致
  const ::win32::UINT window_dpi = ::win32::GetDpiForWindow(window_);
  if (window_dpi != 0 && window_dpi != system_dpi) {
    const auto [actual_width, actual_height] =
      outer_size(width_, height_, style, ex_style, window_dpi);
    ::win32::SetWindowPos(
      window_,
      nullptr,
      0,
      0,
      actual_width,
      actual_height,
      ::win32::kSwpNoMove | ::win32::kSwpNoZOrder | ::win32::kSwpNoActivate
    );
  }

  const auto [px_w, px_h] = pixel_size();
  update_metrics(px_w, px_h);
}

Win32Window::~Win32Window() {
  if (window_ != nullptr) {
    ::win32::DestroyWindow(window_);
  }
}

void Win32Window::show() {
  if (visible_ || window_ == nullptr) {
    return;
  }
  visible_ = true;
  ::win32::ShowWindow(
    window_, focus_on_show_ ? ::win32::kSwShowNormal : ::win32::kSwShowNoActivate
  );
}

void Win32Window::hide() {
  if (!visible_ || window_ == nullptr) {
    return;
  }
  visible_ = false;
  ::win32::ShowWindow(window_, ::win32::kSwHide);
}

void Win32Window::close() {
  // 关闭与否由宿主收到 CloseRequested 后决定，资源也由宿主释放
  dispatch(CloseRequested {});
}

void Win32Window::focus() {
  if (window_ != nullptr) {
    ::win32::SetForegroundWindow(window_);
  }
}

void Win32Window::set_title(const std::string_view title) {
  if (window_ != nullptr) {
    ::win32::SetWindowTextW(window_, widen(title).c_str());
  }
}

void Win32Window::set_size_limits(const std::uint32_t min_width, const std::uint32_t min_height) {
  min_width_ = min_width;
  min_height_ = min_height;
}

void Win32Window::set_content_size(const std::uint32_t width, const std::uint32_t height) {
  resize_client(width, height);
}

void Win32Window::set_dark_title_bar(const bool enabled) {
  if (window_ == nullptr) {
    return;
  }
  // 20 对应 DWMWA_USE_IMMERSIVE_DARK_MODE，旧版 Windows 使用 19
  const ::win32::BOOL dark = enabled ? ::win32::kTrue : ::win32::kFalse;
  if (::win32::failed(::win32::DwmSetWindowAttribute(window_, 20, &dark, sizeof(dark)))) {
    ::win32::DwmSetWindowAttribute(window_, 19, &dark, sizeof(dark));
  }
}

void Win32Window::set_position(const int x, const int y) {
  if (window_ == nullptr) {
    return;
  }
  ::win32::SetWindowPos(
    window_,
    nullptr,
    x,
    y,
    0,
    0,
    ::win32::kSwpNoSize | ::win32::kSwpNoZOrder | ::win32::kSwpNoActivate
  );
}

std::tuple<int, int, int, int> Win32Window::native_bounds() const {
  if (window_ == nullptr) {
    return { 0, 0, 0, 0 };
  }
  ::win32::RECT client {};
  ::win32::GetClientRect(window_, &client);
  ::win32::POINT origin { 0, 0 };
  ::win32::ClientToScreen(window_, &origin);
  // 返回逻辑像素：客户区尺寸按缩放换算
  const float factor = scale();
  return {
    origin.x,
    origin.y,
    static_cast<int>(std::lround(static_cast<float>(client.right) / factor)),
    static_cast<int>(std::lround(static_cast<float>(client.bottom) / factor)),
  };
}

void Win32Window::set_input_region(const std::span<const InputRect> rects) {
  input_region_.assign(rects.begin(), rects.end());
  if (window_ == nullptr) {
    return;
  }
  apply_input_region();
  // 桌面合成器只在窗口画面重新登记时才读取窗口区域：按当前尺寸通知宿主，宿主重建交换链后画面才按新区域裁剪
  dispatch(Resize { width_, height_ });
  sync_pointer_inside();
}

void Win32Window::apply_input_region() const {
  if (window_ == nullptr) {
    return;
  }
  // 逻辑矩形向外取整到物理像素，边缘的抗锯齿像素也能点到
  const float factor = scale();
  std::vector<::win32::RECT> native;
  native.reserve(input_region_.size());
  for (const auto &rect : input_region_) {
    if (rect.width <= 0.f || rect.height <= 0.f) {
      continue;
    }
    const auto left = static_cast<::win32::LONG>(std::floor(rect.x * factor));
    const auto top = static_cast<::win32::LONG>(std::floor(rect.y * factor));
    const auto right = static_cast<::win32::LONG>(std::ceil((rect.x + rect.width) * factor));
    const auto bottom = static_cast<::win32::LONG>(std::ceil((rect.y + rect.height) * factor));
    if (right > left && bottom > top) {
      native.push_back({ left, top, right, bottom });
    }
  }
  ::win32::HRGN region = nullptr;
  if (!native.empty()) {
    // RGNDATA 是区域头，后面紧跟 RECT 数组；区域坐标相对整个窗口，带边框时要算上客户区原点
    ::win32::POINT origin { 0, 0 };
    ::win32::ClientToScreen(window_, &origin);
    ::win32::RECT outer {};
    ::win32::GetWindowRect(window_, &outer);
    const ::win32::POINT shift { origin.x - outer.left, origin.y - outer.top };
    for (auto &rect : native) {
      rect = {
        rect.left + shift.x,
        rect.top + shift.y,
        rect.right + shift.x,
        rect.bottom + shift.y,
      };
    }
    auto bound = native.front();
    for (const auto &rect : native) {
      bound = {
        std::min(bound.left, rect.left),
        std::min(bound.top, rect.top),
        std::max(bound.right, rect.right),
        std::max(bound.bottom, rect.bottom),
      };
    }
    std::vector<std::byte> data(
      sizeof(::win32::RGNDATAHEADER) + native.size() * sizeof(::win32::RECT)
    );
    auto &header = *reinterpret_cast<::win32::RGNDATAHEADER *>(data.data());
    header.dwSize = sizeof(::win32::RGNDATAHEADER);
    header.iType = ::win32::kRdhRectangles;
    header.nCount = static_cast<::win32::DWORD>(native.size());
    header.nRgnSize = static_cast<::win32::DWORD>(native.size() * sizeof(::win32::RECT));
    header.rcBound = bound;
    std::ranges::copy(
      native, reinterpret_cast<::win32::RECT *>(data.data() + sizeof(::win32::RGNDATAHEADER))
    );
    region = ::win32::ExtCreateRegion(
      nullptr,
      static_cast<::win32::DWORD>(data.size()),
      reinterpret_cast<const ::win32::RGNDATA *>(data.data())
    );
  }
  // 空区域表示整个窗口；成功后区域句柄归系统所有
  if (::win32::SetWindowRgn(window_, region, ::win32::kFalse) == 0) {
    if (region != nullptr) {
      ::win32::DeleteObject(region);
    }
  }
}

void Win32Window::sync_pointer_inside() {
  // 按住按键期间指针事件由捕获保证，不按位置推断
  if (buttons_down_ != 0) {
    return;
  }
  ::win32::POINT point {};
  ::win32::GetCursorPos(&point);
  const auto under = ::win32::WindowFromPoint(point);
  const bool inside = under == window_ || ::win32::IsChild(window_, under);
  if (inside == inside_) {
    return;
  }
  if (!inside) {
    // 区域收缩后指针落在窗口外
    inside_ = false;
    dispatch(PointerLeave {});
    return;
  }
  // 区域扩大后指针落进窗口，系统不会为静止的指针补发移动
  inside_ = true;
  track_leave();
  ::win32::ScreenToClient(window_, &point);
  const auto [x, y] = to_logical(point.x, point.y);
  dispatch(PointerEnter { x, y });
  dispatch(PointerMotion { x, y });
}

bool Win32Window::is_visible() const noexcept {
  return visible_ && window_ != nullptr && ::win32::IsWindowVisible(window_) != ::win32::kFalse;
}

bool Win32Window::is_focused() const noexcept {
  return window_ != nullptr && ::win32::GetFocus() == window_;
}

bool Win32Window::is_ready() const noexcept {
  // 最小化的窗口客户区尺寸为零，没有可绘制的内容
  return visible_ && window_ != nullptr && ::win32::IsIconic(window_) == ::win32::kFalse;
}

std::pair<std::uint32_t, std::uint32_t> Win32Window::content_size() const noexcept {
  return { width_, height_ };
}

std::pair<std::uint32_t, std::uint32_t> Win32Window::pixel_size() const noexcept {
  if (window_ == nullptr) {
    return { 0, 0 };
  }
  ::win32::RECT client {};
  ::win32::GetClientRect(window_, &client);
  return {
    static_cast<std::uint32_t>(std::max<::win32::LONG>(client.right, 0)),
    static_cast<std::uint32_t>(std::max<::win32::LONG>(client.bottom, 0)),
  };
}

float Win32Window::scale() const noexcept {
  if (window_ == nullptr) {
    return scale_;
  }
  const ::win32::UINT dpi = ::win32::GetDpiForWindow(window_);
  return dpi == 0 ? 1.f : static_cast<float>(dpi) / static_cast<float>(kDpiBase);
}

void Win32Window::set_cursor(const CursorShape shape) {
  if (cursor_ == shape) {
    return;
  }
  cursor_ = shape;
  apply_cursor();
}

void Win32Window::request_frame() {
  // Win32 没有合成器帧回调；呈现按垂直同步阻塞，之后用一条私有消息放行下一帧
  if (window_ != nullptr) {
    ::win32::PostMessageW(window_, kMessageFrame, 0, 0);
  }
}

void Win32Window::begin_move(const std::uint32_t serial) {
  static_cast<void>(serial);
  begin_system_drag(::win32::kHtCaption);
}

void Win32Window::begin_resize(const ResizeEdge edge, const std::uint32_t serial) {
  static_cast<void>(serial);
  // 顺序与 ResizeEdge 一致：无、上、下、左、左上、左下、右、右上、右下
  static constexpr int hits[] = {
    ::win32::kHtNowhere, ::win32::kHtTop,      ::win32::kHtBottom,
    ::win32::kHtLeft,    ::win32::kHtTopLeft,  ::win32::kHtBottomLeft,
    ::win32::kHtRight,   ::win32::kHtTopRight, ::win32::kHtBottomRight,
  };
  const auto index = static_cast<std::size_t>(edge);
  begin_system_drag(index < std::size(hits) ? hits[index] : ::win32::kHtNowhere);
}

NativeWindowHandle Win32Window::native_handle() const noexcept {
  return {
    NativeWindowHandle::Kind::Win32,    // kind
    nullptr,                            // display
    nullptr,                            // surface
    ::win32::GetModuleHandleW(nullptr), // instance
    window_,                            // window
  };
}

::win32::LRESULT Win32Window::handle_message(
  const ::win32::UINT message,
  const ::win32::WPARAM wparam,
  const ::win32::LPARAM lparam
) {
  switch (message) {
    case kMessageFrame: dispatch(FramePresented {}); return 0;
    case ::win32::kWmClose: dispatch(CloseRequested {}); return 0;
    case ::win32::kWmSize:
      if (wparam != ::win32::kSizeMinimized) {
        update_metrics(
          ::win32::loword(static_cast<std::uintptr_t>(lparam)),
          ::win32::hiword(static_cast<std::uintptr_t>(lparam))
        );
        dispatch(Resize { width_, height_ });
      }
      return 0;
    case ::win32::kWmDpiChanged:
      // 先更新新缩放，再应用系统建议的位置和大小（其间触发的 WM_SIZE 会使用新缩放）
      scale_ = static_cast<float>(::win32::hiword(static_cast<std::uintptr_t>(wparam)))
               / static_cast<float>(kDpiBase);
      if (const auto *const suggested = reinterpret_cast<const ::win32::RECT *>(lparam)) {
        ::win32::SetWindowPos(
          window_,
          nullptr,
          suggested->left,
          suggested->top,
          suggested->right - suggested->left,
          suggested->bottom - suggested->top,
          ::win32::kSwpNoZOrder | ::win32::kSwpNoActivate
        );
      }
      // 同一组逻辑区域在新缩放下对应不同的物理像素
      apply_input_region();
      dispatch(ScaleChanged { scale_ });
      return 0;
    case ::win32::kWmSetFocus: dispatch(FocusChanged { true }); return 0;
    case ::win32::kWmKillFocus: dispatch(FocusChanged { false }); return 0;
    case ::win32::kWmMouseMove: {
      const auto [x, y] = to_logical(::win32::get_x_lparam(lparam), ::win32::get_y_lparam(lparam));
      if (!inside_) {
        inside_ = true;
        dispatch(PointerEnter { x, y });
      }
      track_leave();
      dispatch(PointerMotion { x, y });
      return 0;
    }
    case ::win32::kWmMouseLeave:
      // 捕获期间系统不投递离开通知，所以收到它时按键必然已经松开
      inside_ = false;
      leave_tracked_ = false;
      dispatch(PointerLeave {});
      return 0;
    case ::win32::kWmLButtonDown:
    case ::win32::kWmLButtonUp:
    case ::win32::kWmRButtonDown:
    case ::win32::kWmRButtonUp:
    case ::win32::kWmMButtonDown:
    case ::win32::kWmMButtonUp:
    case ::win32::kWmXButtonDown:
    case ::win32::kWmXButtonUp: {
      const auto button = mouse_button(message, wparam);
      if (!button.has_value()) {
        break;
      }
      const auto [x, y] = to_logical(::win32::get_x_lparam(lparam), ::win32::get_y_lparam(lparam));
      const bool pressed =
        message == ::win32::kWmLButtonDown || message == ::win32::kWmRButtonDown
        || message == ::win32::kWmMButtonDown || message == ::win32::kWmXButtonDown;
      const auto mask = static_cast<std::uint8_t>(1u << static_cast<unsigned>(*button));
      inside_ = true;
      if (pressed) {
        // 第一个按键按下时捕获指针，之后移出客户区也继续收到移动和松开
        if (buttons_down_ == 0) {
          ::win32::SetCapture(window_);
        }
        buttons_down_ = static_cast<std::uint8_t>(buttons_down_ | mask);
      } else {
        buttons_down_ = static_cast<std::uint8_t>(buttons_down_ & ~mask);
        if (buttons_down_ == 0) {
          ::win32::ReleaseCapture();
          track_leave();
        }
      }
      dispatch(PointerButton { x, y, *button, pressed });
      return (message == ::win32::kWmXButtonDown || message == ::win32::kWmXButtonUp) ?
               ::win32::kTrue :
               0;
    }
    case ::win32::kWmCaptureChanged:
      // 正常松开最后一个按键时已清零。被抢占的拖动不能按 (0, 0) 提交。
      if (std::exchange(buttons_down_, 0) != 0) {
        dispatch(PointerCancel {});
      }
      return 0;
    case ::win32::kWmMouseWheel:
    case ::win32::kWmMouseHWheel: {
      // 滚轮消息携带屏幕坐标，换算到客户区逻辑坐标
      ::win32::POINT point { ::win32::get_x_lparam(lparam), ::win32::get_y_lparam(lparam) };
      ::win32::ScreenToClient(window_, &point);
      const auto [x, y] = to_logical(point.x, point.y);
      const float steps = static_cast<float>(::win32::get_wheel_delta_wparam(wparam) / kWheelStep);
      dispatch(
        PointerAxis {
          x,
          y,
          message == ::win32::kWmMouseHWheel ? -steps : 0.f,
          message == ::win32::kWmMouseWheel ? steps : 0.f,
        }
      );
      return 0;
    }
    case ::win32::kWmSetCursor:
      if (::win32::loword(static_cast<std::uintptr_t>(lparam)) == ::win32::kHtClient) {
        apply_cursor();
        return ::win32::kTrue;
      }
      break;
    case ::win32::kWmKeyDown:
    case ::win32::kWmSysKeyDown:
      // 交给默认处理，Alt+F4 等系统快捷键才会继续生效
      dispatch(
        KeyPress {
          translate_key(wparam, lparam),
          modifiers(),
          (static_cast<std::uintptr_t>(lparam) & (std::uintptr_t { 1 } << 30u)) != 0,
        }
      );
      break;
    case ::win32::kWmKeyUp:
    case ::win32::kWmSysKeyUp:
      dispatch(KeyRelease { translate_key(wparam, lparam), modifiers() });
      break;
    case ::win32::kWmChar: {
      const auto unit = static_cast<std::uint16_t>(wparam);
      if (unit < 0x20 || unit == 0x7f) {
        return 0; // 控制字符已经由按键事件表达
      }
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
    case ::win32::kWmGetMinMaxInfo: {
      if (min_width_ == 0 && min_height_ == 0) {
        break;
      }
      const auto style =
        static_cast<::win32::DWORD>(::win32::GetWindowLongPtrW(window_, ::win32::kGwlStyle));
      const auto ex_style =
        static_cast<::win32::DWORD>(::win32::GetWindowLongPtrW(window_, ::win32::kGwlExStyle));
      const ::win32::UINT dpi = ::win32::GetDpiForWindow(window_);
      const auto [outer_width, outer_height] =
        outer_size(min_width_, min_height_, style, ex_style, dpi);
      const auto info = reinterpret_cast<::win32::MINMAXINFO *>(lparam);
      info->ptMinTrackSize.x = outer_width;
      info->ptMinTrackSize.y = outer_height;
      return 0;
    }
    case ::win32::kWmEraseBkgnd:
      // 每帧整幅重绘，不擦除背景可以避免闪烁
      return 1;
    case ::win32::kWmNcDestroy: window_ = nullptr; return 0;
    default: break;
  }
  return ::win32::DefWindowProcW(window_, message, wparam, lparam);
}

Modifiers Win32Window::modifiers() const noexcept {
  auto result = Modifiers::None;
  if (::win32::GetKeyState(static_cast<int>(::win32::kVkShift)) < 0) {
    result |= Modifiers::Shift;
  }
  if (::win32::GetKeyState(static_cast<int>(::win32::kVkControl)) < 0) {
    result |= Modifiers::Control;
  }
  if (::win32::GetKeyState(static_cast<int>(::win32::kVkMenu)) < 0) {
    result |= Modifiers::Alt;
  }
  if (
    ::win32::GetKeyState(static_cast<int>(::win32::kVkLWin)) < 0
    || ::win32::GetKeyState(static_cast<int>(::win32::kVkRWin)) < 0
  ) {
    result |= Modifiers::Super;
  }
  if ((::win32::GetKeyState(static_cast<int>(::win32::kVkCapital)) & 1) != 0) {
    result |= Modifiers::CapsLock;
  }
  if ((::win32::GetKeyState(static_cast<int>(::win32::kVkNumLock)) & 1) != 0) {
    result |= Modifiers::NumLock;
  }
  return result;
}

void Win32Window::update_metrics(
  const std::uint32_t pixel_width,
  const std::uint32_t pixel_height
) {
  const float factor = scale();
  scale_ = factor;
  // 客户区像素按缩放换算回逻辑像素；像素为零时保留现有尺寸
  if (pixel_width != 0) {
    width_ = static_cast<std::uint32_t>(std::lround(pixel_width / factor));
  }
  if (pixel_height != 0) {
    height_ = static_cast<std::uint32_t>(std::lround(pixel_height / factor));
  }
}

void Win32Window::track_leave() noexcept {
  if (leave_tracked_ || window_ == nullptr) {
    return;
  }
  ::win32::TRACKMOUSEEVENT track {};
  track.cbSize = sizeof(track);
  track.dwFlags = ::win32::kTmeLeave;
  track.hwndTrack = window_;
  leave_tracked_ = ::win32::TrackMouseEvent(&track) != ::win32::kFalse;
}

void Win32Window::apply_cursor() noexcept {
  if (window_ == nullptr) {
    return;
  }
  // 光标只对当前线程的窗口生效，指针不在本窗口时由系统处理
  ::win32::POINT point {};
  ::win32::GetCursorPos(&point);
  const ::win32::HWND under = ::win32::WindowFromPoint(point);
  if (under == window_ || ::win32::IsChild(window_, under)) {
    ::win32::SetCursor(::win32::LoadCursorW(nullptr, cursor_name(cursor_)));
  }
}

void Win32Window::resize_client(const std::uint32_t width, const std::uint32_t height) {
  if (window_ == nullptr || width == 0 || height == 0) {
    return;
  }
  const auto style =
    static_cast<::win32::DWORD>(::win32::GetWindowLongPtrW(window_, ::win32::kGwlStyle));
  const auto ex_style =
    static_cast<::win32::DWORD>(::win32::GetWindowLongPtrW(window_, ::win32::kGwlExStyle));
  const auto [outer_width, outer_height] =
    outer_size(width, height, style, ex_style, ::win32::GetDpiForWindow(window_));
  // WM_SIZE 随后到达，内容尺寸在那时更新
  ::win32::SetWindowPos(
    window_,
    nullptr,
    0,
    0,
    outer_width,
    outer_height,
    ::win32::kSwpNoMove | ::win32::kSwpNoZOrder | ::win32::kSwpNoActivate
  );
}

void Win32Window::begin_system_drag(const int hit) {
  if (window_ == nullptr || hit == ::win32::kHtNowhere) {
    return;
  }
  ::win32::POINT point {};
  ::win32::GetCursorPos(&point);
  // 客户区按下时窗口持有鼠标捕获，不先释放的话系统拖动不会接管指针
  ::win32::ReleaseCapture();
  buttons_down_ = 0;
  // 交给默认窗口过程，由它进入系统的移动或缩放循环
  ::win32::SendMessageW(
    window_,
    ::win32::kWmNcLButtonDown,
    static_cast<::win32::WPARAM>(hit),
    ::win32::makelparam(point.x, point.y)
  );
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
  [[nodiscard]] bool clipboard_set_text(std::string_view text) noexcept override;
  [[nodiscard]] std::unique_ptr<NativeWindow>
  create_window(const WindowDesc &desc, WindowHandler &handler) override;

private:
  /**
   * 取出并处理消息队列里现有的全部消息。
   * @return 是否处理了消息
   */
  bool pump();

  ::win32::HANDLE wake_event_ = nullptr; // 唤醒事件，其他线程投递任务时触发
  bool alive_ = true;                    // 事件循环是否仍然可用
};

Win32Display::Win32Display() {
  // 按 Per-Monitor V2 DPI 感知后，系统按真实物理像素投递窗口与指针坐标，由本层按 DPI
  // 换算回逻辑像素。 常量 -4 对应 DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2，旧版 Windows
  // 上取不到函数则保持默认。
  const ::win32::HANDLE per_monitor_v2 =
    reinterpret_cast<::win32::HANDLE>(static_cast<::win32::LONG_PTR>(-4));
  const auto user32 = ::win32::GetModuleHandleW(L"user32.dll");
  if (user32 != nullptr) {
    const auto set_awareness = reinterpret_cast<::win32::SetDpiAwarenessFn>(
      ::win32::GetProcAddress(user32, "SetProcessDpiAwarenessContext")
    );
    if (set_awareness != nullptr) {
      set_awareness(per_monitor_v2);
    }
    adjust_rect_for_dpi = reinterpret_cast<::win32::AdjustRectForDpiFn>(
      ::win32::GetProcAddress(user32, "AdjustWindowRectExForDpi")
    );
  }

  ::win32::WNDCLASSEXW window_class {};
  window_class.cbSize = sizeof(window_class);
  window_class.lpfnWndProc = window_procedure;
  window_class.hInstance = ::win32::GetModuleHandleW(nullptr);
  window_class.hCursor = ::win32::LoadCursorW(nullptr, ::win32::idc_arrow());
  window_class.lpszClassName = kWindowClassName;
  // 同一个进程里重复创建连接时窗口类已经存在，不算错误
  if (
    ::win32::RegisterClassExW(&window_class) == 0
    && ::win32::GetLastError() != ::win32::kErrorClassAlreadyExists
  ) {
    throw std::runtime_error(std::format("注册窗口类失败，错误码 {}", ::win32::GetLastError()));
  }

  // 自动复位事件：每次唤醒恰好放行一次等待
  wake_event_ = ::win32::CreateEventW(nullptr, ::win32::kFalse, ::win32::kFalse, nullptr);
  if (wake_event_ == nullptr) {
    ::win32::UnregisterClassW(kWindowClassName, ::win32::GetModuleHandleW(nullptr));
    throw std::runtime_error(
      std::format("创建事件循环的唤醒事件失败，错误码 {}", ::win32::GetLastError())
    );
  }
}

Win32Display::~Win32Display() {
  if (wake_event_ != nullptr) {
    ::win32::CloseHandle(wake_event_);
  }
  ::win32::UnregisterClassW(kWindowClassName, ::win32::GetModuleHandleW(nullptr));
}

bool Win32Display::pump() {
  bool handled = false;
  ::win32::MSG message {};
  while (::win32::PeekMessageW(&message, nullptr, 0, 0, ::win32::kPmRemove)) {
    if (message.message == ::win32::kWmQuit) {
      alive_ = false;
      break;
    }
    ::win32::TranslateMessage(&message);
    ::win32::DispatchMessageW(&message);
    handled = true;
  }
  return handled;
}

bool Win32Display::poll() {
  return alive_ && pump();
}

bool Win32Display::wait(const std::optional<std::chrono::milliseconds> timeout) {
  if (!alive_) {
    return false;
  }
  if (pump()) {
    return true;
  }

  // 毫秒数溢出时按最大的有限等待处理
  constexpr auto kLongest = static_cast<long long>(::win32::kInfinite) - 1;
  const ::win32::DWORD milliseconds =
    timeout.has_value() ?
      static_cast<::win32::DWORD>(std::clamp<long long>(timeout->count(), 0, kLongest)) :
      ::win32::kInfinite;
  // MWMO_INPUTAVAILABLE：队列里即使已有消息也立即返回，不会错过先于等待到达的消息
  ::win32::MsgWaitForMultipleObjectsEx(
    1, &wake_event_, milliseconds, ::win32::kQsAllInput, ::win32::kMwmoInputAvailable
  );
  return pump();
}

void Win32Display::wake() noexcept {
  if (wake_event_ != nullptr) {
    ::win32::SetEvent(wake_event_);
  }
}

bool Win32Display::clipboard_set_text(const std::string_view text) noexcept {
  return ::win32::clipboard_set_text(text);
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
