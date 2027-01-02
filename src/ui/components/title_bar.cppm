export module yuri.ui.components:title_bar;

import std;
import yuri.ui.core;
import yuri.ui.window;

#ifdef _WIN32
import win32;
import yuri.graphics;
import yuri.platform;
import yuri.ui.render;
import yuri.ui.theme;
#endif

export namespace yuri::ui::components {

/**
 * 在标准窗口顶端安装透明标题栏，窗口负责其布局与释放。重复调用不重复安装。
 * @param window 需要自绘标题栏的窗口
 * @return 顶部应避开交互控件的逻辑高度。不支持的平台保留系统标题栏并返回零。
 */
float install_title_bar(Window &window);

/**
 * 为已安装的标题栏设置左侧插件控件。标题栏固定保留右侧的最小化、最大化和关闭按钮，
 * 左侧区域交给插件控件；插件控件须为没有父控件的新控件，由标题栏接管并随窗口销毁。
 * 传入空指针时清除当前插件。未安装标题栏或平台不支持时返回 false，不接管控件。
 * @param window 目标窗口
 * @param widget 左侧插件控件，可为空指针
 * @return 设置成功时为 true
 * @throws std::invalid_argument widget 已有父控件或已属于其他窗口
 */
bool set_title_bar_left_widget(Window &window, Widget *widget);

} // namespace yuri::ui::components

namespace yuri::ui::components {

#ifndef _WIN32
float install_title_bar(Window &) {
  return 0.f;
}

bool set_title_bar_left_widget(Window &, Widget *) {
  return false;
}
#else
using namespace yuri::graphics;
using render::PaintDesc;

constexpr int kTitleBarHeight = 40;                     // 标题栏逻辑高度
constexpr int kButtonWidth = 34;                        // 连续命中宽度
constexpr int kRightInset = 4;                          // 最右侧图标向内收，屏幕边缘仍可点击
constexpr float kButtonSize = 28.f;                     // 悬停底板边长
constexpr float kButtonRadius = 8.f;                    // 悬停底板圆角
constexpr float kTitleCenterY = kTitleBarHeight * 0.5f; // 左侧插件与窗口按钮共用的垂直中心
constexpr float kLeftInset = 22.f;                      // 左侧插件距窗口边缘的距离
constexpr float kPluginHeight = 34.f;                   // 左侧插件可用高度
constexpr float kPluginGap = 8.f;                       // 插件与右侧按钮的间距
constexpr int kButtons[] = {
  win32::kHtMinButton,
  win32::kHtMaxButton,
  win32::kHtClose,
}; // 从左到右的系统按钮

/** 用透明装饰层绘制按钮，移动、缩放和窗口动画仍交给系统。 */
class TitleBar final : public Widget {
public:
  /**
   * 安装窗口子类过程并把自绘标题栏交给窗口管理。
   * @param window 宿主窗口
   */
  static void install(Window &window);

  /**
   * 在已经安装标题栏的窗口上设置左侧插件。
   * @param window 目标窗口
   * @param widget 插件控件，空指针表示清除
   * @return 窗口安装了标题栏并设置成功时为 true
   */
  static bool set_left(Window &window, Widget *widget);

  /** 在窗口存活期间移除覆盖层时恢复原生窗框。 */
  ~TitleBar() override;

  /** 始终贴合窗口顶部，左侧插件与窗口按钮垂直居中。 */
  void layout_children() override;

  /**
   * 设置左侧插件控件并接管无父控件的新控件。
   * @param widget 插件控件，空指针表示清除
   * @return 设置成功时为 true
   * @throws std::invalid_argument widget 已有父控件或已属于其他窗口
   */
  bool set_left_widget(Widget *widget);

  /**
   * 绘制窗口控制按钮。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

private:
  /**
   * 创建不遮盖页面背景的装饰层。
   * @param hwnd 原生窗口句柄
   */
  explicit TitleBar(win32::HWND hwnd);

  /**
   * 分派非客户区消息，其余消息沿用框架的窗口过程。
   * @param hwnd 原生窗口句柄
   * @param message 窗口消息
   * @param wparam 消息第一参数
   * @param lparam 消息第二参数
   * @param id 子类化标识
   * @param data 标题栏实例
   */
  static win32::LRESULT __stdcall procedure(
    win32::HWND hwnd,
    win32::UINT message,
    win32::WPARAM wparam,
    win32::LPARAM lparam,
    win32::UINT_PTR id,
    win32::DWORD_PTR data
  );

  /**
   * 同步悬停和按下状态。
   * @param hovered 指针所在按钮
   * @param pressed 按下时捕获的按钮
   */
  void set_state(int hovered, int pressed);

  /** 跟随 Windows 高对比度设置切换配色。 */
  void update_contrast();

  win32::HWND hwnd_;                // 框架持有的窗口句柄
  bool high_contrast_ = false;      // 是否使用系统对比度主题
  int hovered_ = win32::kHtNowhere; // 悬停按钮
  int pressed_ = win32::kHtNowhere; // 鼠标捕获期间的起始按钮
  Widget *left_ = nullptr;          // 左侧插件控件
};

/**
 * 获取按系统缩放换算后的标题栏范围，不包含上边缘的缩放区域。
 * @param hwnd 原生窗口句柄
 * @param client 客户区边界
 * @param dpi 当前显示器的 DPI
 */
win32::RECT title_bounds(const win32::HWND hwnd, const win32::RECT &client, const win32::UINT dpi) {
  win32::RECT bounds = client;
  bounds.bottom = win32::MulDiv(kTitleBarHeight, dpi, win32::kDefaultScreenDpi);
  if (!win32::IsZoomed(hwnd)) {
    bounds.top = win32::GetSystemMetricsForDpi(win32::kSmCySizeFrame, dpi)
                 + win32::GetSystemMetricsForDpi(win32::kSmCxPaddedBorder, dpi);
  }
  return bounds;
}

/**
 * 从右端计算按钮边界，布局、命中和辅助功能共用相同的逻辑宽度。
 * @param title 标题栏范围
 * @param dpi 当前显示器的 DPI
 * @param index 从左到右的按钮索引
 */
win32::RECT button_bounds(const win32::RECT &title, const win32::UINT dpi, const int index) {
  constexpr int count = std::size(kButtons);
  const int offset = (count - index) * kButtonWidth + kRightInset;
  return {
    title.right - win32::MulDiv(offset, dpi, win32::kDefaultScreenDpi),
    title.top,
    index == count - 1 ?
      title.right :
      title.right - win32::MulDiv(offset - kButtonWidth, dpi, win32::kDefaultScreenDpi),
    title.bottom,
  };
}

/**
 * 按当前显示器缩放将客户区坐标映射到标题栏、按钮或缩放边缘。
 * @param hwnd 原生窗口句柄
 * @param point 客户区物理像素坐标
 * @param plugin 左侧插件控件
 */
int hit_test(const win32::HWND hwnd, const win32::POINT point, const Widget *plugin) {
  win32::RECT client {};
  win32::GetClientRect(hwnd, &client);
  // 左右和底部边框仍是系统非客户区，交给系统区分边和角。
  if (!win32::PtInRect(&client, point)) {
    return win32::kHtNowhere;
  }
  const auto dpi = win32::GetDpiForWindow(hwnd);
  const win32::RECT title = title_bounds(hwnd, client, dpi);
  if (point.y >= title.bottom) {
    return win32::kHtClient;
  }
  if (point.y < title.top) {
    if (point.x < title.top) {
      return win32::kHtTopLeft;
    }
    if (point.x >= client.right - title.top) {
      return win32::kHtTopRight;
    }
    return win32::kHtTop;
  }
  for (int i = 0; i < std::ssize(kButtons); ++i) {
    const auto bounds = button_bounds(title, dpi, i);
    if (win32::PtInRect(&bounds, point)) {
      return kButtons[i];
    }
  }
  // 插件区域交给客户区事件分发，插件以外的标题栏区域仍用于拖动窗口。
  if (plugin != nullptr && plugin->visible() && dpi > 0) {
    const float inverse = static_cast<float>(win32::kDefaultScreenDpi) / static_cast<float>(dpi);
    if (
      plugin->accepts_hit(
        static_cast<float>(point.x) * inverse, static_cast<float>(point.y) * inverse
      )
    ) {
      return win32::kHtClient;
    }
  }
  return win32::kHtCaption;
}

/**
 * 通过系统命令触发 DWM 的原生窗口动画，关闭请求仍经过框架的正常退出流程。
 * @param hwnd 原生窗口句柄
 * @param button 已确认点击的按钮
 */
void invoke_button(const win32::HWND hwnd, const int button) {
  win32::WPARAM command = win32::kScMinimize;
  if (button == win32::kHtClose) {
    command = win32::kScClose;
  }
  if (button == win32::kHtMaxButton) {
    command = win32::IsZoomed(hwnd) ? win32::kScRestore : win32::kScMaximize;
  }
  win32::PostMessageW(hwnd, win32::kWmSysCommand, command, 0);
}

/**
 * 在按钮中心绘制窗口图标。
 * @param canvas 已平移到按钮中心的画布
 * @param button 系统按钮命中值
 * @param maximized 是否显示还原图标
 * @param color 图标颜色
 */
void draw_glyph(Canvas *canvas, const int button, const bool maximized, const Color color) {
  Paint line = PaintDesc { .color = color, .stroke_width = 1.5f, .style = PaintStyle::Stroke };
  line.set_stroke_cap(StrokeCap::Round);
  line.set_stroke_join(StrokeJoin::Round);
  if (button == win32::kHtMinButton) {
    canvas->draw_line(-5.5f, 0.0f, 5.5f, 0.0f, line);
  } else if (button == win32::kHtClose) {
    canvas->draw_line(-5.0f, -5.0f, 5.0f, 5.0f, line);
    canvas->draw_line(-5.0f, 5.0f, 5.0f, -5.0f, line);
  } else if (maximized) {
    PathBuilder back;
    back.move_to(-3, -3).line_to(-3, -6).line_to(6, -6).line_to(6, 3).line_to(3, 3);
    canvas->draw_path(back.detach(), line);
    canvas->draw_round_rect(Rect::make_xywh(-6, -3, 9, 9), 1.5f, 1.5f, line);
  } else {
    canvas->draw_round_rect(Rect::make_xywh(-5.5f, -5.5f, 11, 11), 2.0f, 2.0f, line);
  }
}

/**
 * 转换 Windows 对比度主题中的系统色。
 * @param role 系统颜色角色
 */
Color system_color(const int role) {
  const auto color = win32::GetSysColor(role);
  return from_argb(
    255, win32::red_value(color), win32::green_value(color), win32::blue_value(color)
  );
}

/**
 * 切换 DWM 顶部边框并通知系统重新计算客户区，保留标准窗口样式。
 * @param hwnd 原生窗口句柄
 * @param enabled 是否使用自绘标题栏
 */
void refresh_title_frame(const win32::HWND hwnd, const bool enabled) {
  const win32::MARGINS margins { 0, 0, enabled ? 1 : 0, 0 };
  win32::DwmExtendFrameIntoClientArea(hwnd, &margins);
  win32::SetWindowPos(
    hwnd,
    nullptr,
    0,
    0,
    0,
    0,
    win32::kSwpFrameChanged | win32::kSwpNoMove | win32::kSwpNoSize | win32::kSwpNoZOrder
      | win32::kSwpNoActivate
  );
}

float install_title_bar(Window &window) {
  TitleBar::install(window);
  return kTitleBarHeight;
}

bool set_title_bar_left_widget(Window &window, Widget *const widget) {
  return TitleBar::set_left(window, widget);
}

void TitleBar::install(Window &window) {
  const auto hwnd = static_cast<win32::HWND>(window.native_window().native_handle().window);
  win32::DWORD_PTR data {};
  if (win32::GetWindowSubclass(hwnd, procedure, 1, &data)) {
    return;
  }
  auto bar = std::unique_ptr<TitleBar>(new TitleBar(hwnd));
  window.add_overlay(bar.get(), { .layer = OverlayLayer::Decoration });
  bar.release();
  refresh_title_frame(hwnd, true);
}

bool TitleBar::set_left(Window &window, Widget *const widget) {
  const auto hwnd = static_cast<win32::HWND>(window.native_window().native_handle().window);
  win32::DWORD_PTR data {};
  if (!win32::GetWindowSubclass(hwnd, procedure, 1, &data)) {
    return false;
  }
  return reinterpret_cast<TitleBar *>(data)->set_left_widget(widget);
}

TitleBar::TitleBar(const win32::HWND hwnd) : hwnd_(hwnd) {
  // 只有插件子控件接收客户区鼠标事件，标题栏空白处继续穿透。
  set_hit_test_mode(HitTestMode::ChildrenOnly);
  update_contrast();
  if (!win32::SetWindowSubclass(hwnd_, procedure, 1, reinterpret_cast<win32::DWORD_PTR>(this))) {
    throw std::runtime_error("无法安装窗口标题栏");
  }
}

TitleBar::~TitleBar() {
  if (hwnd_ && win32::RemoveWindowSubclass(hwnd_, procedure, 1)) {
    refresh_title_frame(hwnd_, false);
  }
}

void TitleBar::layout_children() {
  const auto *host = attached_window();
  if (!host) {
    return;
  }
  const auto width = static_cast<float>(host->content_width());
  apply_layout_geometry(Rect::make_xywh(0, 0, width, kTitleBarHeight));
  if (left_ != nullptr) {
    const auto desired = left_->desired_size();
    const float buttons_width =
      kRightInset + static_cast<float>(std::size(kButtons)) * kButtonWidth + kPluginGap;
    const float available_width = std::max(0.f, width - kLeftInset - buttons_width);
    const float plugin_width = std::clamp(desired.width, 0.f, available_width);
    const float plugin_height = std::clamp(desired.height, 0.f, kPluginHeight);
    left_->set_geometry(
      kLeftInset, kTitleCenterY - plugin_height * 0.5f, plugin_width, plugin_height
    );
  }
  Widget::layout_children();
}

bool TitleBar::set_left_widget(Widget *const widget) {
  if (widget == left_) {
    return true;
  }
  if (
    widget != nullptr && (widget->attached_window() != nullptr || widget->root_widget() != widget)
  ) {
    throw std::invalid_argument("标题栏左侧插件不能有父控件或属于其他窗口");
  }
  if (left_ != nullptr) {
    remove_widget(left_);
    left_ = nullptr;
  }
  left_ = widget;
  if (left_ != nullptr) {
    add_widget(left_);
  }
  return true;
}

void TitleBar::update_contrast() {
  win32::HIGHCONTRASTW info { sizeof(info) };
  win32::SystemParametersInfoW(win32::kSpiGetHighContrast, sizeof(info), &info, 0);
  high_contrast_ = (info.dwFlags & win32::kHcfHighContrastOn) != 0;
  request_repaint();
}

void TitleBar::set_state(const int hovered, const int pressed) {
  if (hovered_ == hovered && pressed_ == pressed) {
    return;
  }
  hovered_ = hovered;
  pressed_ = pressed;
  request_repaint();
}

void TitleBar::paint(Canvas *canvas) {
  const auto &palette = theme::theme().colors;
  const bool maximized = win32::IsZoomed(hwnd_);
  float x = width() - kRightInset - (std::size(kButtons) - 0.5f) * kButtonWidth;
  constexpr auto kTile =
    Rect::make_xywh(-kButtonSize / 2, -kButtonSize / 2, kButtonSize, kButtonSize);
  for (const int button : kButtons) {
    canvas->save();
    canvas->translate(x, kTitleCenterY);
    const bool hovered = hovered_ == button;
    const bool pressed = pressed_ == button && hovered;
    Color ink = palette.text_body;
    Color fill = colors::transparent;
    if (high_contrast_) {
      ink = system_color(hovered ? win32::kColorHighlightText : win32::kColorWindowText);
      fill = system_color(hovered ? win32::kColorHighlight : win32::kColorWindow);
    } else if (hovered && button == win32::kHtClose) {
      ink = palette.accent_fg;
      fill = pressed ? palette.accent_pressed : palette.accent;
    } else if (hovered) {
      ink = palette.text_title;
      fill = with_alpha(ink, pressed ? 36 : 20);
    }
    if (hovered || high_contrast_) {
      canvas->draw_round_rect(kTile, kButtonRadius, kButtonRadius, PaintDesc { .color = fill });
    }
    if (pressed) {
      canvas->scale(0.9f, 0.9f);
    }
    draw_glyph(canvas, button, maximized, ink);
    canvas->restore();
    x += kButtonWidth;
  }
}

win32::LRESULT __stdcall TitleBar::procedure(
  const win32::HWND hwnd,
  const win32::UINT message,
  const win32::WPARAM wparam,
  const win32::LPARAM lparam,
  const win32::UINT_PTR id,
  const win32::DWORD_PTR data
) {
  auto &bar = *reinterpret_cast<TitleBar *>(data);
  switch (message) {
    case win32::kWmSettingChange:
    case win32::kWmSysColorChange: bar.update_contrast(); break;
    case win32::kWmGetTitleBarInfoEx: {
      // 让系统提供各按钮的本地化名称和可用状态，补上自绘区域的屏幕坐标。
      const auto result = win32::DefSubclassProc(hwnd, message, wparam, lparam);
      auto *info = reinterpret_cast<win32::TITLEBARINFOEX *>(lparam);
      if (!info || info->cbSize != sizeof(*info)) {
        return result;
      }
      const auto dpi = win32::GetDpiForWindow(hwnd);
      win32::RECT client {};
      win32::GetClientRect(hwnd, &client);
      auto title = title_bounds(hwnd, client, dpi);
      win32::MapWindowPoints(hwnd, nullptr, reinterpret_cast<win32::POINT *>(&title), 2);
      info->rcTitleBar = title;
      constexpr int kChildIds[] = { 2, 3, 5 }; // 系统标题栏的最小化、最大化、关闭子项
      for (int i = 0; i < std::ssize(kButtons); ++i) {
        info->rgrect[kChildIds[i]] = button_bounds(title, dpi, i);
      }
      return result;
    }
    case win32::kWmNcCalcSize: {
      // 两种消息形式的首个 win32::RECT 都是新窗口边界。最大化时保留屏幕外的边框厚度。
      auto &rect = *reinterpret_cast<win32::RECT *>(lparam);
      const auto outer = rect;
      win32::DefSubclassProc(hwnd, message, wparam, lparam);
      rect.top = outer.top + (win32::IsZoomed(hwnd) ? outer.bottom - rect.bottom : 0);
      return 0;
    }
    case win32::kWmNcHitTest: {
      win32::POINT point { win32::get_x_lparam(lparam), win32::get_y_lparam(lparam) };
      win32::ScreenToClient(hwnd, &point);
      const int hit = hit_test(hwnd, point, bar.left_);
      if (hit != win32::kHtNowhere) {
        return hit;
      }
      break;
    }
    case win32::kWmNcMouseMove: {
      const int hit = static_cast<int>(wparam);
      const bool button = std::ranges::contains(kButtons, hit);
      if (button && bar.hovered_ == win32::kHtNowhere) {
        win32::TRACKMOUSEEVENT track {
          sizeof(track), win32::kTmeLeave | win32::kTmeNonClient, hwnd, 0
        };
        win32::TrackMouseEvent(&track);
      }
      bar.set_state(button ? hit : win32::kHtNowhere, bar.pressed_);
      break;
    }
    case win32::kWmNcMouseLeave: bar.set_state(win32::kHtNowhere, bar.pressed_); break;
    case win32::kWmNcLButtonDown:
    case win32::kWmNcLButtonDblClk: {
      const int hit = static_cast<int>(wparam);
      if (!std::ranges::contains(kButtons, hit)) {
        break;
      }
      win32::SetCapture(hwnd);
      bar.set_state(hit, hit);
      return 0;
    }
    case win32::kWmMouseMove:
    case win32::kWmLButtonUp: {
      // 捕获后 Windows 改发客户区消息。拖出原按钮再释放时取消操作。
      if (bar.pressed_ == win32::kHtNowhere) {
        break;
      }
      const win32::POINT point { win32::get_x_lparam(lparam), win32::get_y_lparam(lparam) };
      const int hit = hit_test(hwnd, point, bar.left_);
      const bool inside = hit == bar.pressed_;
      if (message == win32::kWmLButtonUp) {
        win32::ReleaseCapture();
        if (inside) {
          invoke_button(hwnd, hit);
        }
      } else {
        bar.set_state(inside ? hit : win32::kHtNowhere, bar.pressed_);
      }
      return 0;
    }
    case win32::kWmCaptureChanged: bar.set_state(win32::kHtNowhere, win32::kHtNowhere); break;
    case win32::kWmNcDestroy:
      win32::RemoveWindowSubclass(hwnd, procedure, id);
      bar.hwnd_ = nullptr;
      break;
  }
  return win32::DefSubclassProc(hwnd, message, wparam, lparam);
}
#endif

} // namespace yuri::ui::components
