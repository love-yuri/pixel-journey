//
// 平台抽象层：事件类型、原生窗口接口与事件循环。各平台后端实现 Display，
// 上层只导入本模块，通过 default_display() 取得当前连接。
// 默认连接由创建它的一方登记（通常是 Application::init），本模块不依赖任何具体后端。
//
export module yuri.platform;

export import :types;
export import :native_window;
export import :display;

import std;

export namespace yuri::platform {

/**
 * 登记默认平台连接。
 * @param display 平台连接，空指针表示清除登记
 */
void set_default_display(Display *display) noexcept;

/**
 * 获取默认平台连接。
 * @return 平台连接，尚未登记时返回空指针
 */
[[nodiscard]] Display *default_display() noexcept;

/**
 * 通过当前平台连接复制文本。
 * @preview copyText
 * @param text UTF-8 文本
 * @return 写入成功时为真
 */
[[nodiscard]] bool clipboard_set_text(std::string_view text) noexcept;

} // namespace yuri::platform

namespace yuri::platform {

Display *default_display_instance = nullptr; // 默认平台连接，由 set_default_display 登记

void set_default_display(Display *display) noexcept {
  default_display_instance = display;
}

Display *default_display() noexcept {
  return default_display_instance;
}

bool clipboard_set_text(const std::string_view text) noexcept {
  auto *display = default_display();
  return display && display->clipboard_set_text(text);
}

} // namespace yuri::platform
