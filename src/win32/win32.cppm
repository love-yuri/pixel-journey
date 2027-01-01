//
// Win32 / DWM / PSAPI / Direct3D 11 / DXGI 系统 API 模块屏障。
// 全项目所有 Win32 头文件只在本单元的全局模块片段中包含一次，避免多模块重复编译 Windows 头文件。
// 其他模块只需 import win32; 并通过 win32::xxx 访问系统类型、常量与函数。
//
module;
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <psapi.h>
#include <d3d11.h>
#include <d3d11_4.h>
#include <dxgi1_6.h>

export module win32;

import std;

export namespace win32 {

// ----------------------------------------------------------------------------
// 基础类型
// ----------------------------------------------------------------------------

using ::BOOL;
using ::BYTE;
using ::COLORREF;
using ::CREATESTRUCTW;
using ::DWM_BLURBEHIND;
using ::DWMWA_CLOAKED;
using ::DWORD;
using ::DWORD_PTR;
using ::FARPROC;
using ::FILETIME;
using ::GUID;
using ::HANDLE;
using ::HCURSOR;
using ::HDC;
using ::HIGHCONTRASTW;
using ::HINSTANCE;
using ::HMODULE;
using ::HRESULT;
using ::HRGN;
using ::HWND;
using ::IID;
using ::INT;
using ::LONG;
using ::LONG_PTR;
using ::LPARAM;
using ::LPCWSTR;
using ::LPRECT;
using ::LPWSTR;
using ::LRESULT;
using ::MARGINS;
using ::MINMAXINFO;
using ::MONITORINFO;
using ::MSG;
using ::POINT;
using ::PROCESS_MEMORY_COUNTERS;
using ::RECT;
using ::RGNDATA;
using ::RGNDATAHEADER;
using ::SIZE_T;
using ::TITLEBARINFOEX;
using ::TRACKMOUSEEVENT;
using ::UINT;
using ::UINT_PTR;
using ::UINT64;
using ::ULONG;
using ::WNDCLASSEXW;
using ::WNDPROC;
using ::WPARAM;

// ----------------------------------------------------------------------------
// Winsock（预览器本地 IPC）
// ----------------------------------------------------------------------------

using ::SOCKADDR;
using ::SOCKADDR_IN;
using ::SOCKET;
using ::WSADATA;
constexpr SOCKET kInvalidSocket = INVALID_SOCKET;
constexpr int kSockError = SOCKET_ERROR;

constexpr int kAfInet = AF_INET;
constexpr int kSockStream = SOCK_STREAM;
constexpr int kSolSocket = SOL_SOCKET;
constexpr int kSoReuseAddr = SO_REUSEADDR;
constexpr int kIpprotoTcp = IPPROTO_TCP;
constexpr ::u_long kInaddrAny = INADDR_ANY;

using ::WSAStartup;
using ::WSACleanup;
using ::WSAGetLastError;
using ::accept;
using ::bind;
using ::closesocket;
using ::htonl;
using ::htons;
using ::InetPtonA;
using ::listen;
using ::recv;
using ::send;
using ::setsockopt;
using ::socket;

/**
 * 填充 IPv4 地址。
 * @param address 目标套接字地址
 * @param host 点分十进制地址，空字符串表示任意地址
 * @return 地址是否有效
 */
inline bool fill_ipv4_address(SOCKADDR_IN &address, const char *host) {
  if (host == nullptr || *host == 0 || std::string_view(host) == "0.0.0.0") {
    address.sin_addr.S_un.S_addr = htonl(INADDR_ANY);
    return true;
  }
  const unsigned long value = inet_addr(host);
  if (value == INADDR_NONE) {
    address.sin_addr.S_un.S_addr = htonl(INADDR_LOOPBACK);
    return false;
  }
  address.sin_addr.S_un.S_addr = value;
  return true;
}

/** 按客户区 DPI 调整窗口矩形的动态函数类型。 */
using AdjustRectForDpiFn = ::BOOL(WINAPI *)(::LPRECT, ::DWORD, ::BOOL, ::DWORD, ::UINT);

/** 设置进程 DPI 感知模式的动态函数类型。 */
using SetDpiAwarenessFn = ::BOOL(WINAPI *)(::HANDLE);

// ----------------------------------------------------------------------------
// 轻量级 COM 智能指针与接口查询辅助
// ----------------------------------------------------------------------------

/**
 * 轻量级 COM 引用计数智能指针，避免在模块中引入 WRL 的庞大模板头。
 * @tparam T 继承自 IUnknown 的 COM 接口类型
 */
template <typename T>
class ComPtr final {
public:
  /** 构造空指针。 */
  constexpr ComPtr() noexcept = default;

  /** 构造空指针。 */
  constexpr ComPtr(std::nullptr_t) noexcept {
  }

  /**
   * 接管一个已拥有引用计数的裸 COM 指针（不额外 AddRef）。
   * @param ptr 裸指针
   */
  explicit ComPtr(T *const ptr) noexcept : ptr_(ptr) {
  }

  /** 拷贝构造，递增引用计数。 */
  ComPtr(const ComPtr &other) noexcept : ptr_(other.ptr_) {
    if (ptr_ != nullptr) {
      ptr_->AddRef();
    }
  }

  /** 移动构造，转移所有权。 */
  ComPtr(ComPtr &&other) noexcept : ptr_(std::exchange(other.ptr_, nullptr)) {
  }

  /** 析构并释放 COM 引用。 */
  ~ComPtr() {
    reset();
  }

  /** 拷贝赋值。 */
  ComPtr &operator=(const ComPtr &other) noexcept {
    if (this != &other) {
      reset();
      ptr_ = other.ptr_;
      if (ptr_ != nullptr) {
        ptr_->AddRef();
      }
    }
    return *this;
  }

  /** 移动赋值。 */
  ComPtr &operator=(ComPtr &&other) noexcept {
    if (this != &other) {
      reset();
      ptr_ = std::exchange(other.ptr_, nullptr);
    }
    return *this;
  }

  /** 置空并释放当前引用。 */
  ComPtr &operator=(std::nullptr_t) noexcept {
    reset();
    return *this;
  }

  /** 释放当前持有的 COM 对象并置空。 */
  void reset() noexcept {
    if (ptr_ != nullptr) {
      ptr_->Release();
      ptr_ = nullptr;
    }
  }

  /** 返回释放当前对象后的输出地址，供 COM 创建/查询函数接收新指针。 */
  [[nodiscard]] T **put() noexcept {
    reset();
    return &ptr_;
  }

  /** 返回释放当前对象后的 void** 输出地址，供 QueryInterface 等函数使用。 */
  [[nodiscard]] void **put_void() noexcept {
    reset();
    return reinterpret_cast<void **>(&ptr_);
  }

  /** 获取底层裸指针。 */
  [[nodiscard]] T *get() const noexcept {
    return ptr_;
  }

  /** 获取指向底层裸指针的只读指针（用于 D3D11 单元素数组入参）。 */
  [[nodiscard]] T *const *address_of() const noexcept {
    return &ptr_;
  }

  /** 成员访问运算符。 */
  [[nodiscard]] T *operator->() const noexcept {
    return ptr_;
  }

  /** 是否持有非空对象。 */
  [[nodiscard]] explicit operator bool() const noexcept {
    return ptr_ != nullptr;
  }

  /**
   * 判断两个智能指针是否指向同一个对象。
   * @param other 另一个智能指针
   * @return 指向同一对象或都为空时为真
   */
  [[nodiscard]] bool operator==(const ComPtr &other) const noexcept {
    return ptr_ == other.ptr_;
  }

  /**
   * 判断智能指针是否为空。
   * @return 没有持有对象时为真
   */
  [[nodiscard]] bool operator==(std::nullptr_t) const noexcept {
    return ptr_ == nullptr;
  }

  /**
   * 通过 QueryInterface 转换为另一种 COM 接口。
   * @tparam U 目标 COM 接口类型
   * @param out 输出的智能指针
   * @return QueryInterface 返回的 HRESULT
   */
  template <typename U>
  [[nodiscard]] HRESULT as(ComPtr<U> &out) const noexcept {
    if (ptr_ == nullptr) {
      out.reset();
      return static_cast<HRESULT>(0x80004003L); // E_POINTER
    }
    return ptr_->QueryInterface(__uuidof(U), out.put_void());
  }

private:
  T *ptr_ = nullptr; // COM 接口裸指针
};

/**
 * 获取 COM 接口类型对应的 IID。
 * @tparam T 带 uuid 属性的 COM 接口类型
 * @return 接口 IID 引用
 */
template <typename T>
[[nodiscard]] inline const IID &iid_of() noexcept {
  return __uuidof(T);
}

// ----------------------------------------------------------------------------
// 宏常量转换为 constexpr 常量与内联辅助函数
// ----------------------------------------------------------------------------

constexpr BOOL kFalse = FALSE;                        // 布尔假
constexpr BOOL kTrue = TRUE;                          // 布尔真
constexpr HRESULT kSOk = S_OK;                        // 成功状态码
constexpr HRESULT kSFalse = S_FALSE;                  // 异步未就绪/假状态码
constexpr HRESULT kEFail = E_FAIL;                    // 一般性失败，用作“尚未成功”的初值
constexpr UINT kCpUtf8 = CP_UTF8;                     // UTF-8 代码页
constexpr DWORD kStdOutputHandle = STD_OUTPUT_HANDLE; // 标准输出句柄编号
constexpr DWORD kEnableVirtualTerminalProcessing =
  ENABLE_VIRTUAL_TERMINAL_PROCESSING;                                  // 控制台 ANSI 支持
constexpr std::size_t kMaxPath = MAX_PATH;                             // 默认路径缓冲长度
constexpr DWORD kWaitTimeout = WAIT_TIMEOUT;                           // 等待对象尚未就绪
constexpr DWORD kInfinite = INFINITE;                                  // 无限等待超时
constexpr UINT kPmRemove = PM_REMOVE;                                  // 取出并移除消息
constexpr DWORD kQsAllInput = QS_ALLINPUT;                             // 等待全部输入消息
constexpr DWORD kMwmoInputAvailable = MWMO_INPUTAVAILABLE;             // 队列已有消息时立即返回
constexpr DWORD kTmeLeave = TME_LEAVE;                                 // 追踪指针离开客户区
constexpr int kCwUseDefault = CW_USEDEFAULT;                           // 系统默认窗口坐标
constexpr WPARAM kSizeMinimized = SIZE_MINIMIZED;                      // 窗口已最小化
constexpr UINT kMapVkVscToVkEx = MAPVK_VSC_TO_VK_EX;                   // 扫描码到区分左右的虚拟键码
constexpr DWORD kErrorClassAlreadyExists = ERROR_CLASS_ALREADY_EXISTS; // 窗口类已存在错误码
constexpr DWORD kDwmBbEnable = DWM_BB_ENABLE;                          // DWM 模糊背后启用标志
constexpr DWORD kDwmBbBlurRegion = DWM_BB_BLURREGION;                  // DWM 模糊背后区域标志
constexpr int kXButton1 = XBUTTON1;                                    // 鼠标侧键 1
constexpr UINT kSpiGetWorkArea = SPI_GETWORKAREA;                      // 查询主显示器工作区
constexpr DWORD kMonitorDefaultToNearest = MONITOR_DEFAULTTONEAREST;   // 取最近的显示器
constexpr DWORD kMonitorDefaultToNull = MONITOR_DEFAULTTONULL;         // 无相交显示器时返回空句柄
constexpr UINT kSpiGetHighContrast = SPI_GETHIGHCONTRAST;              // 查询对比度主题
constexpr UINT kSpiGetClientAreaAnimation = SPI_GETCLIENTAREAANIMATION; // 查询系统动画开关
constexpr DWORD kHcfHighContrastOn = HCF_HIGHCONTRASTON;               // 已开启高对比度
constexpr int kColorWindow = COLOR_WINDOW;                             // 系统窗口底色
constexpr int kColorWindowText = COLOR_WINDOWTEXT;                     // 系统窗口文字
constexpr int kColorHighlight = COLOR_HIGHLIGHT;                       // 系统选中底色
constexpr int kColorHighlightText = COLOR_HIGHLIGHTTEXT;               // 系统选中文字
constexpr int kDefaultScreenDpi = USER_DEFAULT_SCREEN_DPI;             // 逻辑像素基准 DPI
constexpr int kSmCySizeFrame = SM_CYSIZEFRAME;                         // 缩放边框高度
constexpr int kSmCxPaddedBorder = SM_CXPADDEDBORDER;                   // 额外边框宽度
constexpr DWORD kTmeNonClient = TME_NONCLIENT;                         // 追踪非客户区指针

// 窗口消息
constexpr UINT kWmApp = WM_APP;                       // 应用自定义消息起点
constexpr UINT kWmNcCreate = WM_NCCREATE;             // 非客户区创建
constexpr UINT kWmNcDestroy = WM_NCDESTROY;           // 非客户区销毁
constexpr UINT kWmClose = WM_CLOSE;                   // 关闭请求
constexpr UINT kWmSize = WM_SIZE;                     // 客户区尺寸变化
constexpr UINT kWmDpiChanged = WM_DPICHANGED;         // 显示器 DPI 变化
constexpr UINT kWmSetFocus = WM_SETFOCUS;             // 获得输入焦点
constexpr UINT kWmKillFocus = WM_KILLFOCUS;           // 失去输入焦点
constexpr UINT kWmMouseMove = WM_MOUSEMOVE;           // 鼠标移动
constexpr UINT kWmMouseLeave = WM_MOUSELEAVE;         // 鼠标离开客户区
constexpr UINT kWmLButtonDown = WM_LBUTTONDOWN;       // 左键按下
constexpr UINT kWmLButtonUp = WM_LBUTTONUP;           // 左键松开
constexpr UINT kWmRButtonDown = WM_RBUTTONDOWN;       // 右键按下
constexpr UINT kWmRButtonUp = WM_RBUTTONUP;           // 右键松开
constexpr UINT kWmMButtonDown = WM_MBUTTONDOWN;       // 中键按下
constexpr UINT kWmMButtonUp = WM_MBUTTONUP;           // 中键松开
constexpr UINT kWmXButtonDown = WM_XBUTTONDOWN;       // 侧键按下
constexpr UINT kWmXButtonUp = WM_XBUTTONUP;           // 侧键松开
constexpr UINT kWmCaptureChanged = WM_CAPTURECHANGED; // 鼠标捕获变更
constexpr UINT kWmMouseWheel = WM_MOUSEWHEEL;         // 垂直滚轮
constexpr UINT kWmMouseHWheel = WM_MOUSEHWHEEL;       // 水平滚轮
constexpr UINT kWmSetCursor = WM_SETCURSOR;           // 设置光标
constexpr UINT kWmKeyDown = WM_KEYDOWN;               // 按键按下
constexpr UINT kWmSysKeyDown = WM_SYSKEYDOWN;         // 系统键按下
constexpr UINT kWmKeyUp = WM_KEYUP;                   // 按键松开
constexpr UINT kWmSysKeyUp = WM_SYSKEYUP;             // 系统键松开
constexpr UINT kWmChar = WM_CHAR;                     // 字符输入
constexpr UINT kWmGetMinMaxInfo = WM_GETMINMAXINFO;   // 查询最小/最大跟踪尺寸
constexpr UINT kWmEraseBkgnd = WM_ERASEBKGND;         // 擦除背景
constexpr UINT kWmNcLButtonDown = WM_NCLBUTTONDOWN;   // 非客户区左键按下
constexpr UINT kWmQuit = WM_QUIT;                     // 退出消息循环

// 自绘标题栏和系统设置消息
constexpr UINT kWmNcLButtonDblClk = WM_NCLBUTTONDBLCLK;     // 非客户区左键双击
constexpr UINT kWmNcCalcSize = WM_NCCALCSIZE;               // 计算客户区
constexpr UINT kWmNcHitTest = WM_NCHITTEST;                 // 窗框命中测试
constexpr UINT kWmNcMouseMove = WM_NCMOUSEMOVE;             // 非客户区鼠标移动
constexpr UINT kWmNcMouseLeave = WM_NCMOUSELEAVE;           // 鼠标离开非客户区
constexpr UINT kWmGetTitleBarInfoEx = WM_GETTITLEBARINFOEX; // 查询标题栏布局
constexpr UINT kWmSettingChange = WM_SETTINGCHANGE;         // 系统设置变化
constexpr UINT kWmSysColorChange = WM_SYSCOLORCHANGE;       // 系统配色变化
constexpr UINT kWmSysCommand = WM_SYSCOMMAND;               // 系统窗口命令

// 窗口样式与扩展样式
constexpr DWORD kWsOverlappedWindow = WS_OVERLAPPEDWINDOW; // 标准带标题栏窗口
constexpr DWORD kWsPopup = WS_POPUP;                       // 无边框弹出窗口
constexpr DWORD kWsThickFrame = WS_THICKFRAME;             // 可缩放边框
constexpr DWORD kWsMaximizeBox = WS_MAXIMIZEBOX;           // 最大化按钮
constexpr DWORD kWsExToolWindow = WS_EX_TOOLWINDOW;        // 工具窗口（不占任务栏）
constexpr DWORD kWsExAppWindow = WS_EX_APPWINDOW;          // 强制任务栏显示
constexpr DWORD kWsExTopMost = WS_EX_TOPMOST;              // 置顶浮动窗口

// ShowWindow / SetWindowPos / GetWindowLongPtr 常量
constexpr int kSwShowNormal = SW_SHOWNORMAL;         // 常规显示并激活
constexpr int kSwShowNoActivate = SW_SHOWNOACTIVATE; // 显示但不抢占焦点
constexpr int kSwHide = SW_HIDE;                     // 隐藏窗口
constexpr UINT kSwpNoSize = SWP_NOSIZE;              // 保持尺寸不变
constexpr UINT kSwpNoMove = SWP_NOMOVE;              // 保持位置不变
constexpr UINT kSwpNoZOrder = SWP_NOZORDER;          // 保持 Z 序不变
constexpr UINT kSwpNoActivate = SWP_NOACTIVATE;      // 不激活窗口
constexpr UINT kSwpFrameChanged = SWP_FRAMECHANGED;  // 重新计算窗口边框
constexpr int kGwlpUserData = GWLP_USERDATA;         // 窗口用户指针槽位
constexpr int kGwlStyle = GWL_STYLE;                 // 窗口样式槽位
constexpr int kGwlExStyle = GWL_EXSTYLE;             // 扩展样式槽位

// 非客户区命中测试常量
constexpr int kHtClient = HTCLIENT;           // 客户区
constexpr int kHtCaption = HTCAPTION;         // 标题栏
constexpr int kHtMinButton = HTMINBUTTON;     // 最小化按钮
constexpr int kHtMaxButton = HTMAXBUTTON;     // 最大化或还原按钮
constexpr int kHtClose = HTCLOSE;             // 关闭按钮
constexpr int kHtNowhere = HTNOWHERE;         // 无命中
constexpr int kHtTop = HTTOP;                 // 上边框
constexpr int kHtBottom = HTBOTTOM;           // 下边框
constexpr int kHtLeft = HTLEFT;               // 左边框
constexpr int kHtTopLeft = HTTOPLEFT;         // 左上角
constexpr int kHtBottomLeft = HTBOTTOMLEFT;   // 左下角
constexpr int kHtRight = HTRIGHT;             // 右边框
constexpr int kHtTopRight = HTTOPRIGHT;       // 右上角
constexpr int kHtBottomRight = HTBOTTOMRIGHT; // 右下角

// 系统窗口命令
constexpr WPARAM kScMinimize = SC_MINIMIZE; // 最小化
constexpr WPARAM kScMaximize = SC_MAXIMIZE; // 最大化
constexpr WPARAM kScRestore = SC_RESTORE;   // 还原
constexpr WPARAM kScClose = SC_CLOSE;       // 关闭

// GDI 区域
constexpr DWORD kRdhRectangles = RDH_RECTANGLES; // 区域由 RECT 数组描述

// 虚拟键码
constexpr UINT kVkShift = VK_SHIFT;          // 通用 Shift
constexpr UINT kVkControl = VK_CONTROL;      // 通用 Ctrl
constexpr UINT kVkMenu = VK_MENU;            // 通用 Alt
constexpr UINT kVkF1 = VK_F1;                // F1
constexpr UINT kVkF24 = VK_F24;              // F24
constexpr UINT kVkNumpad0 = VK_NUMPAD0;      // 小键盘 0
constexpr UINT kVkNumpad9 = VK_NUMPAD9;      // 小键盘 9
constexpr UINT kVkSpace = VK_SPACE;          // 空格
constexpr UINT kVkReturn = VK_RETURN;        // 回车
constexpr UINT kVkTab = VK_TAB;              // Tab
constexpr UINT kVkBack = VK_BACK;            // 退格
constexpr UINT kVkEscape = VK_ESCAPE;        // Esc
constexpr UINT kVkInsert = VK_INSERT;        // Insert
constexpr UINT kVkDelete = VK_DELETE;        // Delete
constexpr UINT kVkHome = VK_HOME;            // Home
constexpr UINT kVkEnd = VK_END;              // End
constexpr UINT kVkPrior = VK_PRIOR;          // PageUp
constexpr UINT kVkNext = VK_NEXT;            // PageDown
constexpr UINT kVkLeft = VK_LEFT;            // 左方向键
constexpr UINT kVkUp = VK_UP;                // 上方向键
constexpr UINT kVkRight = VK_RIGHT;          // 右方向键
constexpr UINT kVkDown = VK_DOWN;            // 下方向键
constexpr UINT kVkLShift = VK_LSHIFT;        // 左 Shift
constexpr UINT kVkRShift = VK_RSHIFT;        // 右 Shift
constexpr UINT kVkLControl = VK_LCONTROL;    // 左 Ctrl
constexpr UINT kVkRControl = VK_RCONTROL;    // 右 Ctrl
constexpr UINT kVkLMenu = VK_LMENU;          // 左 Alt
constexpr UINT kVkRMenu = VK_RMENU;          // 右 Alt
constexpr UINT kVkLWin = VK_LWIN;            // 左 Win
constexpr UINT kVkRWin = VK_RWIN;            // 右 Win
constexpr UINT kVkApps = VK_APPS;            // 菜单键
constexpr UINT kVkSnapshot = VK_SNAPSHOT;    // 截屏键
constexpr UINT kVkScroll = VK_SCROLL;        // ScrollLock
constexpr UINT kVkPause = VK_PAUSE;          // Pause
constexpr UINT kVkNumLock = VK_NUMLOCK;      // NumLock
constexpr UINT kVkCapital = VK_CAPITAL;      // CapsLock
constexpr UINT kVkMultiply = VK_MULTIPLY;    // 小键盘乘号
constexpr UINT kVkAdd = VK_ADD;              // 小键盘加号
constexpr UINT kVkSubtract = VK_SUBTRACT;    // 小键盘减号
constexpr UINT kVkDecimal = VK_DECIMAL;      // 小键盘小数点
constexpr UINT kVkDivide = VK_DIVIDE;        // 小键盘除号
constexpr UINT kVkOem1 = VK_OEM_1;           // 分号
constexpr UINT kVkOemPlus = VK_OEM_PLUS;     // 等号
constexpr UINT kVkOemComma = VK_OEM_COMMA;   // 逗号
constexpr UINT kVkOemMinus = VK_OEM_MINUS;   // 减号
constexpr UINT kVkOemPeriod = VK_OEM_PERIOD; // 句点
constexpr UINT kVkOem2 = VK_OEM_2;           // 斜杠
constexpr UINT kVkOem3 = VK_OEM_3;           // 反引号
constexpr UINT kVkOem4 = VK_OEM_4;           // 左方括号
constexpr UINT kVkOem5 = VK_OEM_5;           // 反斜杠
constexpr UINT kVkOem6 = VK_OEM_6;           // 右方括号
constexpr UINT kVkOem7 = VK_OEM_7;           // 撇号

/** 返回 SetWindowPos 使用的置顶窗口伪句柄。 */
[[nodiscard]] inline HWND hwnd_topmost() noexcept {
  return HWND_TOPMOST;
}

// 系统标准光标资源名（宏内部含指针转换，无法声明为 constexpr）
/** 默认箭头光标。 */
[[nodiscard]] inline const wchar_t *idc_arrow() noexcept {
  return IDC_ARROW;
}

/** 文本输入光标。 */
[[nodiscard]] inline const wchar_t *idc_ibeam() noexcept {
  return IDC_IBEAM;
}

/** 十字准星光标。 */
[[nodiscard]] inline const wchar_t *idc_cross() noexcept {
  return IDC_CROSS;
}

/** 手型点击光标。 */
[[nodiscard]] inline const wchar_t *idc_hand() noexcept {
  return IDC_HAND;
}

/** 水平缩放光标。 */
[[nodiscard]] inline const wchar_t *idc_sizewe() noexcept {
  return IDC_SIZEWE;
}

/** 垂直缩放光标。 */
[[nodiscard]] inline const wchar_t *idc_sizens() noexcept {
  return IDC_SIZENS;
}

/** 左上-右下对角缩放光标。 */
[[nodiscard]] inline const wchar_t *idc_sizenwse() noexcept {
  return IDC_SIZENWSE;
}

/** 右上-左下对角缩放光标。 */
[[nodiscard]] inline const wchar_t *idc_sizenesw() noexcept {
  return IDC_SIZENESW;
}

/** 四向移动光标。 */
[[nodiscard]] inline const wchar_t *idc_sizeall() noexcept {
  return IDC_SIZEALL;
}

/** 禁止操作光标。 */
[[nodiscard]] inline const wchar_t *idc_no() noexcept {
  return IDC_NO;
}

// 替代 Win32 宏的内联辅助函数

/** 提取参数低 16 位无符号值。 */
[[nodiscard]] constexpr std::uint16_t loword(const std::uintptr_t value) noexcept {
  return static_cast<std::uint16_t>(value & 0xFFFFu);
}

/** 提取参数高 16 位无符号值。 */
[[nodiscard]] constexpr std::uint16_t hiword(const std::uintptr_t value) noexcept {
  return static_cast<std::uint16_t>((value >> 16u) & 0xFFFFu);
}

/** 从 LPARAM 提取有符号 X 坐标（等价于 GET_X_LPARAM）。 */
[[nodiscard]] constexpr int get_x_lparam(const LPARAM lparam) noexcept {
  return static_cast<int>(static_cast<short>(loword(static_cast<std::uintptr_t>(lparam))));
}

/** 从 LPARAM 提取有符号 Y 坐标（等价于 GET_Y_LPARAM）。 */
[[nodiscard]] constexpr int get_y_lparam(const LPARAM lparam) noexcept {
  return static_cast<int>(static_cast<short>(hiword(static_cast<std::uintptr_t>(lparam))));
}

/** 从 WPARAM 提取侧键编号（等价于 GET_XBUTTON_WPARAM）。 */
[[nodiscard]] constexpr std::uint16_t get_xbutton_wparam(const WPARAM wparam) noexcept {
  return hiword(static_cast<std::uintptr_t>(wparam));
}

/** 从 WPARAM 提取有符号滚轮增量（等价于 GET_WHEEL_DELTA_WPARAM）。 */
[[nodiscard]] constexpr int get_wheel_delta_wparam(const WPARAM wparam) noexcept {
  return static_cast<int>(static_cast<short>(hiword(static_cast<std::uintptr_t>(wparam))));
}

/** 打包两个 16 位值到 LPARAM（等价于 MAKELPARAM）。 */
[[nodiscard]] constexpr LPARAM makelparam(const int low, const int high) noexcept {
  return static_cast<LPARAM>(
    (static_cast<std::uint32_t>(static_cast<std::uint16_t>(high)) << 16u)
    | static_cast<std::uint32_t>(static_cast<std::uint16_t>(low))
  );
}

/** 提取 COLORREF 的红色分量（宏 GetRValue 不能跨模块导出）。 */
[[nodiscard]] constexpr BYTE red_value(const COLORREF color) noexcept {
  return static_cast<BYTE>(color & 0xFFu);
}

/** 提取 COLORREF 的绿色分量（宏 GetGValue 不能跨模块导出）。 */
[[nodiscard]] constexpr BYTE green_value(const COLORREF color) noexcept {
  return static_cast<BYTE>((color >> 8u) & 0xFFu);
}

/** 提取 COLORREF 的蓝色分量（宏 GetBValue 不能跨模块导出）。 */
[[nodiscard]] constexpr BYTE blue_value(const COLORREF color) noexcept {
  return static_cast<BYTE>((color >> 16u) & 0xFFu);
}

/** 判断 HRESULT 是否成功（等价于 SUCCEEDED）。 */
[[nodiscard]] constexpr bool succeeded(const HRESULT hr) noexcept {
  return hr >= 0;
}

/** 判断 HRESULT 是否失败（等价于 FAILED）。 */
[[nodiscard]] constexpr bool failed(const HRESULT hr) noexcept {
  return hr < 0;
}

// ----------------------------------------------------------------------------
// Kernel32 / User32 / GDI32 / DWM / PSAPI 函数
// ----------------------------------------------------------------------------

using ::AdjustWindowRectEx;
using ::ClientToScreen;
using ::CloseHandle;
using ::CreateEventW;
using ::CreateRectRgn;
using ::CreateWindowExW;
using ::DefSubclassProc;
using ::DefWindowProcW;
using ::DeleteObject;
using ::DestroyWindow;
using ::DispatchMessageW;
using ::DwmEnableBlurBehindWindow;
using ::DwmExtendFrameIntoClientArea;
using ::DwmFlush;
using ::DwmGetWindowAttribute;
using ::DwmSetWindowAttribute;
using ::EnumWindows;
using ::ExtCreateRegion;
using ::GetClientRect;
using ::GetConsoleMode;
using ::GetCurrentProcess;
using ::GetCursorPos;
using ::GetDC;
using ::GetDoubleClickTime;
using ::GetPixel;
using ::GetDpiForSystem;
using ::GetDpiForWindow;
using ::GetFocus;
using ::GetKeyState;
using ::GetLastError;
using ::GetModuleFileNameW;
using ::GetModuleHandleW;
using ::GetMonitorInfoW;
using ::GetProcAddress;
using ::GetProcessTimes;
using ::GetStdHandle;
using ::GetSysColor;
using ::GetSystemMetricsForDpi;
using ::GetWindowLongPtrW;
using ::GetWindowRect;
using ::GetWindowSubclass;
using ::IsChild;
using ::IsIconic;
using ::IsWindowVisible;
using ::IsZoomed;
using ::KillTimer;
using ::LoadCursorW;
using ::MapVirtualKeyW;
using ::MapWindowPoints;
using ::MonitorFromWindow;
using ::MsgWaitForMultipleObjectsEx;
using ::MulDiv;
using ::MultiByteToWideChar;
using ::PeekMessageW;
using ::PostMessageW;
using ::PtInRect;
using ::RegisterClassExW;
using ::ReleaseCapture;
using ::ReleaseDC;
using ::RemoveWindowSubclass;
using ::ScreenToClient;
using ::SendMessageW;
using ::SetCapture;
using ::SetConsoleCP;
using ::SetConsoleMode;
using ::SetConsoleOutputCP;
using ::SetCursor;
using ::SetEvent;
using ::SetForegroundWindow;
using ::SetTimer;
using ::SetWindowLongPtrW;
using ::SetWindowPos;
using ::SetWindowRgn;
using ::SetWindowSubclass;
using ::SetWindowTextW;
using ::ShowWindow;
using ::SystemParametersInfoW;
using ::TrackMouseEvent;
using ::TranslateMessage;
using ::UnregisterClassW;
using ::WideCharToMultiByte;
using ::GetEnvironmentVariableW;
using ::WindowFromPoint;
using ::WaitForSingleObject;

/**
 * 查询进程内存占用信息（包装宏别名 K32GetProcessMemoryInfo）。
 * @param process 进程句柄
 * @param counters 输出内存计数器结构
 * @param size 结构字节数
 * @return 是否查询成功
 */
[[nodiscard]] inline BOOL get_process_memory_info(
  const HANDLE process,
  PROCESS_MEMORY_COUNTERS *const counters,
  const DWORD size
) noexcept {
  return ::GetProcessMemoryInfo(process, counters, size);
}

/**
 * 将 UTF-8 文本写入系统剪贴板（CF_UNICODETEXT）。
 * @param text UTF-8 文本
 * @return 写入成功时为真
 */
[[nodiscard]] inline bool clipboard_set_text(const std::string_view text) noexcept {
  if (!std::in_range<int>(text.size()) || text.contains('\0')) {
    return false;
  }
  const auto size = static_cast<int>(text.size());
  const int length =
    size ? MultiByteToWideChar(kCpUtf8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0) : 0;
  if (size && !length) {
    return false;
  }

  // 先准备完整的 UTF-16 数据，转换或分配失败时保留原剪贴板。
  const SIZE_T bytes = (static_cast<SIZE_T>(length) + 1) * sizeof(wchar_t);
  HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, bytes);
  if (!memory) {
    return false;
  }
  auto *const wide = static_cast<wchar_t *>(::GlobalLock(memory));
  if (!wide) {
    ::GlobalFree(memory);
    return false;
  }
  const bool converted =
    !size
    || MultiByteToWideChar(kCpUtf8, MB_ERR_INVALID_CHARS, text.data(), size, wide, length)
         == length;
  wide[length] = L'\0';
  ::GlobalUnlock(memory);

  // EmptyClipboard 会把所有权移交给 OpenClipboard 指定的窗口，不能传空句柄。
  const HWND owner = ::GetActiveWindow();
  if (!converted || !owner || !::OpenClipboard(owner)) {
    ::GlobalFree(memory);
    return false;
  }
  const bool ok = ::EmptyClipboard() && ::SetClipboardData(CF_UNICODETEXT, memory);
  ::CloseClipboard();
  if (!ok) {
    ::GlobalFree(memory);
  }
  return ok;
}

/**
 * 读取环境变量并按 UTF-8 返回其值；不存在时返回空值。
 * 通过宽字符 API 避免 CRT 的 getenv 弃用警告。
 * @param name 环境变量名（UTF-8）
 * @return 环境变量值，不存在时为空
 */
[[nodiscard]] inline std::optional<std::string>
get_environment_variable(const std::string_view name) noexcept {
  if (name.empty()) {
    return std::nullopt;
  }
  const auto to_wide = [](const std::string_view text) -> std::wstring {
    if (text.empty()) {
      return {};
    }
    const int size =
      MultiByteToWideChar(kCpUtf8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (size <= 0) {
      return {};
    }
    std::wstring wide(static_cast<std::size_t>(size), L'\0');
    MultiByteToWideChar(
      kCpUtf8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size
    );
    return wide;
  };
  const std::wstring wide_name = to_wide(name);
  if (wide_name.empty()) {
    return std::nullopt;
  }
  const DWORD required = GetEnvironmentVariableW(wide_name.c_str(), nullptr, 0);
  if (required == 0) {
    return std::nullopt;
  }
  std::wstring buffer(static_cast<std::size_t>(required), L'\0');
  const DWORD written = GetEnvironmentVariableW(wide_name.c_str(), buffer.data(), required);
  if (written == 0 || written >= required) {
    return std::nullopt;
  }
  buffer.resize(written);
  const int utf8_size = WideCharToMultiByte(
    kCpUtf8, 0, buffer.data(), static_cast<int>(buffer.size()), nullptr, 0, nullptr, nullptr
  );
  if (utf8_size <= 0) {
    return std::nullopt;
  }
  std::string result(static_cast<std::size_t>(utf8_size), '\0');
  WideCharToMultiByte(
    kCpUtf8,
    0,
    buffer.data(),
    static_cast<int>(buffer.size()),
    result.data(),
    utf8_size,
    nullptr,
    nullptr
  );
  return result;
}

// ----------------------------------------------------------------------------
// Direct3D 11 与 DXGI 类型、枚举与函数
// ----------------------------------------------------------------------------

using ::ID3D11Asynchronous;
using ::ID3D11BlendState;
using ::ID3D11Buffer;
using ::ID3D11DepthStencilView;
using ::ID3D11DepthStencilState;
using ::ID3D11Device;
using ::ID3D11DeviceContext;
using ::ID3D11DeviceContext4;
using ::ID3D11Device5;
using ::ID3D11Fence;
using ::ID3D11InputLayout;
using ::ID3D11PixelShader;
using ::ID3D11Query;
using ::ID3D11RasterizerState;
using ::ID3D11RenderTargetView;
using ::ID3D11Resource;
using ::ID3D11SamplerState;
using ::ID3D11ShaderResourceView;
using ::ID3D11Texture2D;
using ::ID3D11VertexShader;

using ::IDXGIAdapter;
using ::IDXGIAdapter1;
using ::IDXGIDevice;
using ::IDXGIFactory1;
using ::IDXGIFactory2;
using ::IDXGIFactory4;
using ::IDXGIFactory5;
using ::IDXGIFactory6;
using ::IDXGISwapChain;
using ::IDXGISwapChain1;
using ::IDXGISwapChain2;
using ::IDXGISwapChain3;

using ::D3D11_BLEND_DESC;
using ::D3D11_BOX;
using ::D3D11_BUFFER_DESC;
using ::D3D11_DEPTH_STENCIL_DESC;
using ::D3D11_INPUT_ELEMENT_DESC;
using ::D3D11_MAPPED_SUBRESOURCE;
using ::D3D11_QUERY_DATA_TIMESTAMP_DISJOINT;
using ::D3D11_QUERY_DESC;
using ::D3D11_RASTERIZER_DESC;
using ::D3D11_RECT;
using ::D3D11_RENDER_TARGET_VIEW_DESC;
using ::D3D11_SAMPLER_DESC;
using ::D3D11_SHADER_RESOURCE_VIEW_DESC;
using ::D3D11_SUBRESOURCE_DATA;
using ::D3D11_TEXTURE2D_DESC;
using ::D3D11_VIEWPORT;

using ::DXGI_ADAPTER_DESC1;
using ::DXGI_SWAP_CHAIN_DESC1;
using ::DXGI_SWAP_CHAIN_FULLSCREEN_DESC;

using ::D3D11_ASYNC_GETDATA_FLAG;
using ::D3D11_BIND_FLAG;
using ::D3D11_BLEND;
using ::D3D11_BLEND_OP;
using ::D3D11_COLOR_WRITE_ENABLE;
using ::D3D11_COMPARISON_FUNC;
using ::D3D11_CPU_ACCESS_FLAG;
using ::D3D11_CREATE_DEVICE_FLAG;
using ::D3D11_CULL_MODE;
using ::D3D11_FILL_MODE;
using ::D3D11_FENCE_FLAG;
using ::D3D11_FILTER;
using ::D3D11_INPUT_CLASSIFICATION;
using ::D3D11_MAP;
using ::D3D11_PRIMITIVE_TOPOLOGY;
using ::D3D11_QUERY;
using ::D3D11_RTV_DIMENSION;
using ::D3D11_SRV_DIMENSION;
using ::D3D11_TEXTURE_ADDRESS_MODE;
using ::D3D11_USAGE;
using ::D3D_DRIVER_TYPE;
using ::D3D_FEATURE_LEVEL;

using ::DXGI_ADAPTER_FLAG;
using ::DXGI_ALPHA_MODE;
using ::DXGI_FEATURE;
using ::DXGI_FORMAT;
using ::DXGI_GPU_PREFERENCE;
using ::DXGI_SCALING;
using ::DXGI_SWAP_CHAIN_FLAG;
using ::DXGI_SWAP_EFFECT;

// 常用枚举值直接引入 win32 命名空间
using ::D3D11_ASYNC_GETDATA_DONOTFLUSH;
using ::D3D11_BIND_DEPTH_STENCIL;
using ::D3D11_BIND_INDEX_BUFFER;
using ::D3D11_CLEAR_DEPTH;
using ::D3D11_DEPTH_WRITE_MASK_ALL;
using ::D3D11_DEPTH_WRITE_MASK_ZERO;
using ::D3D11_COMPARISON_LESS_EQUAL;
using ::DXGI_FORMAT_D24_UNORM_S8_UINT;
using ::DXGI_FORMAT_R32G32B32_FLOAT;
using ::D3D11_BIND_CONSTANT_BUFFER;
using ::D3D11_BIND_RENDER_TARGET;
using ::D3D11_BIND_SHADER_RESOURCE;
using ::D3D11_BIND_VERTEX_BUFFER;
using ::D3D11_BLEND_INV_SRC_ALPHA;
using ::D3D11_BLEND_ONE;
using ::D3D11_BLEND_OP_ADD;
using ::D3D11_COLOR_WRITE_ENABLE_ALL;
using ::D3D11_COMPARISON_NEVER;
using ::D3D11_CPU_ACCESS_READ;
using ::D3D11_CPU_ACCESS_WRITE;
using ::D3D11_CREATE_DEVICE_BGRA_SUPPORT;
using ::D3D11_CREATE_DEVICE_DEBUG;
using ::D3D11_CREATE_DEVICE_SINGLETHREADED;
using ::D3D11_CULL_NONE;
using ::D3D11_FILL_SOLID;
using ::D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
using ::D3D11_FILTER_MIN_MAG_MIP_LINEAR;
using ::D3D11_FENCE_FLAG_NONE;
using ::D3D11_INPUT_PER_INSTANCE_DATA;
using ::D3D11_INPUT_PER_VERTEX_DATA;
using ::D3D11_MAP_READ;
using ::D3D11_MAP_WRITE_DISCARD;
using ::D3D11_MAP_WRITE_NO_OVERWRITE;
using ::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST;
using ::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
using ::D3D11_QUERY_EVENT;
using ::D3D11_QUERY_TIMESTAMP;
using ::D3D11_QUERY_TIMESTAMP_DISJOINT;
using ::D3D11_RTV_DIMENSION_TEXTURE2D;
using ::D3D11_SRV_DIMENSION_TEXTURE2D;
using ::D3D11_TEXTURE_ADDRESS_CLAMP;
using ::D3D11_USAGE_DEFAULT;
using ::D3D11_USAGE_DYNAMIC;
using ::D3D11_USAGE_IMMUTABLE;
using ::D3D11_USAGE_STAGING;
using ::D3D_DRIVER_TYPE_HARDWARE;
using ::D3D_DRIVER_TYPE_UNKNOWN;
using ::D3D_DRIVER_TYPE_WARP;
using ::D3D_FEATURE_LEVEL_11_0;
using ::D3D_FEATURE_LEVEL_11_1;

using ::DXGI_ADAPTER_FLAG_SOFTWARE;
using ::DXGI_ALPHA_MODE_IGNORE;
using ::DXGI_ALPHA_MODE_PREMULTIPLIED;
using ::DXGI_ALPHA_MODE_UNSPECIFIED;
using ::DXGI_FEATURE_PRESENT_ALLOW_TEARING;
using ::DXGI_FORMAT_B8G8R8A8_UNORM;
using ::DXGI_FORMAT_R32_FLOAT;
using ::DXGI_FORMAT_R32_UINT;
using ::DXGI_FORMAT_R32G32_FLOAT;
using ::DXGI_FORMAT_R32G32B32A32_FLOAT;
using ::DXGI_FORMAT_R32G32B32A32_UINT;
using ::DXGI_FORMAT_R8_UNORM;
using ::DXGI_FORMAT_R8G8B8A8_UNORM;
using ::DXGI_FORMAT_UNKNOWN;
using ::DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE;
using ::DXGI_GPU_PREFERENCE_MINIMUM_POWER;
using ::DXGI_SCALING_NONE;
using ::DXGI_SCALING_STRETCH;
using ::DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING;
using ::DXGI_SWAP_CHAIN_FLAG_FRAME_LATENCY_WAITABLE_OBJECT;
using ::DXGI_SWAP_EFFECT_DISCARD;
using ::DXGI_SWAP_EFFECT_FLIP_DISCARD;

// D3D11 / DXGI 宏常量
constexpr UINT kD3d11SdkVersion = D3D11_SDK_VERSION;                      // D3D11 SDK 版本号
constexpr UINT kD3d11AppendAlignedElement = D3D11_APPEND_ALIGNED_ELEMENT; // 自动对齐顶点元素偏移
constexpr float kD3d11Float32Max = D3D11_FLOAT32_MAX;                     // 最大采样器 LOD
constexpr UINT kDxgiUsageRenderTargetOutput = DXGI_USAGE_RENDER_TARGET_OUTPUT; // 交换链渲染目标用途
constexpr UINT kDxgiPresentAllowTearing = DXGI_PRESENT_ALLOW_TEARING;          // 允许撕裂立即呈现
constexpr UINT kDxgiMwaNoAltEnter = DXGI_MWA_NO_ALT_ENTER;             // 禁用 Alt+Enter 全屏切换
constexpr UINT kDxgiCreateFactoryDebug = DXGI_CREATE_FACTORY_DEBUG;    // DXGI 调试工厂标志
constexpr HRESULT kDxgiErrorDeviceRemoved = DXGI_ERROR_DEVICE_REMOVED; // GPU 设备被移除
constexpr HRESULT kDxgiErrorDeviceReset = DXGI_ERROR_DEVICE_RESET;     // GPU 设备被重置
constexpr HRESULT kDxgiErrorNotFound = DXGI_ERROR_NOT_FOUND;           // 枚举到末尾

using ::CreateDXGIFactory1;
using ::CreateDXGIFactory2;
using ::D3D11CreateDevice;

} // namespace win32
