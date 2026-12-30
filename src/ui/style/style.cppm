//
// 统一原生样式系统：队列化样式描述、状态样式、过渡、关键帧动画、伪元素与阴影缓存。
// 纯 C++ 应用与其他控件无需引入任何开销；只有显式创建 StyleBox 时才启用这些能力。
//

export module yuri.ui.style;

export import :types;
export import :box;

import std;
import yuri.utils;
#ifdef _WIN32
import win32;
#endif

namespace yuri::ui::style {

namespace {

/** 系统减少动态效果偏好覆盖值。 */
std::optional<bool> &reduced_motion_override() {
  static std::optional<bool> value;
  return value;
}

} // namespace

bool prefers_reduced_motion() {
  if (reduced_motion_override()) {
    return *reduced_motion_override();
  }
  // 环境变量优先，便于无窗口调试和测试显式模拟减少动态效果。
  if (const auto env = yuri::env::get("YURI_REDUCED_MOTION")) {
    const std::string_view value(*env);
    return value == "1" || value == "true" || value == "reduce";
  }
#ifdef _WIN32
  win32::BOOL animation_enabled = win32::kTrue;
  if (win32::SystemParametersInfoW(
        win32::kSpiGetClientAreaAnimation, 0, &animation_enabled, 0
      ) != win32::kFalse) {
    return animation_enabled == win32::kFalse;
  }
#endif
  return false;
}

void set_prefers_reduced_motion(const std::optional<bool> value) {
  reduced_motion_override() = value;
}

} // namespace yuri::ui::style
