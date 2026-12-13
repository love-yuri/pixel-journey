//
// 渲染基础颜色类型与颜色运算（ARGB 32 位打包格式）
//

export module yuri.graphics.types:color;

import std;

export namespace yuri::graphics {

using Color = std::uint32_t;  // 32 位 ARGB 颜色值（0xAARRGGBB）
using Channel = std::uint8_t; // 8 位颜色通道值

/**
 * 由 ARGB 通道构造颜色值。
 * @param a 透明度通道（0~255）
 * @param r 红色通道（0~255）
 * @param g 绿色通道（0~255）
 * @param b 蓝色通道（0~255）
 * @return 打包后的 32 位 ARGB 颜色
 */
constexpr Color
from_argb(const Channel a, const Channel r, const Channel g, const Channel b) noexcept {
  return (static_cast<Color>(a) << 24u) | (static_cast<Color>(r) << 16u)
         | (static_cast<Color>(g) << 8u) | static_cast<Color>(b);
}

/** 提取颜色的 Alpha 通道。 */
constexpr Channel color_alpha(const Color color) noexcept {
  return static_cast<Channel>((color >> 24u) & 0xFFu);
}

/** 提取颜色的 Red 通道。 */
constexpr Channel color_red(const Color color) noexcept {
  return static_cast<Channel>((color >> 16u) & 0xFFu);
}

/** 提取颜色的 Green 通道。 */
constexpr Channel color_green(const Color color) noexcept {
  return static_cast<Channel>((color >> 8u) & 0xFFu);
}

/** 提取颜色的 Blue 通道。 */
constexpr Channel color_blue(const Color color) noexcept {
  return static_cast<Channel>(color & 0xFFu);
}

/**
 * 替换颜色的 Alpha 通道。
 * @param color 原始颜色
 * @param alpha 新透明度（0~255）
 * @return 修改后的颜色
 */
constexpr Color with_alpha(const Color color, const Channel alpha) noexcept {
  return (color & 0x00FFFFFFu) | (static_cast<Color>(alpha) << 24u);
}

/**
 * 按浮点透明度替换颜色的 Alpha 通道。
 * @param color 原始颜色
 * @param alpha 透明度（0.0~1.0）
 * @return 修改后的颜色
 */
constexpr Color with_alpha_f(const Color color, const float alpha) noexcept {
  const float clamped = std::clamp(alpha, 0.0f, 1.0f);
  const auto byte = static_cast<Channel>(clamped * 255.0f + 0.5f);
  return with_alpha(color, byte);
}

/**
 * 按预乘 Alpha 空间对两种颜色执行线性插值。
 * @param c1 起始颜色
 * @param c2 目标颜色
 * @param t 插值系数（0.0~1.0）
 * @return 插值结果颜色
 */
inline Color lerp_premul(const Color c1, const Color c2, const float t) noexcept {
  const float k = std::clamp(t, 0.0f, 1.0f);

  const float a1 = static_cast<float>(color_alpha(c1)) / 255.0f;
  const float r1 = static_cast<float>(color_red(c1)) / 255.0f * a1;
  const float g1 = static_cast<float>(color_green(c1)) / 255.0f * a1;
  const float b1 = static_cast<float>(color_blue(c1)) / 255.0f * a1;

  const float a2 = static_cast<float>(color_alpha(c2)) / 255.0f;
  const float r2 = static_cast<float>(color_red(c2)) / 255.0f * a2;
  const float g2 = static_cast<float>(color_green(c2)) / 255.0f * a2;
  const float b2 = static_cast<float>(color_blue(c2)) / 255.0f * a2;

  const float a = std::lerp(a1, a2, k);
  const float r = std::lerp(r1, r2, k);
  const float g = std::lerp(g1, g2, k);
  const float b = std::lerp(b1, b2, k);

  if (a <= 1e-6f) {
    return 0x00000000u;
  }

  const auto to_byte = [](const float v) noexcept -> Channel {
    return static_cast<Channel>(std::clamp(std::lround(v * 255.0f), 0l, 255l));
  };
  return from_argb(to_byte(a), to_byte(r / a), to_byte(g / a), to_byte(b / a));
}

/** 常用预定义颜色表。 */
namespace colors {

constexpr Color red = 0xFFFF0000u;            // 纯红
constexpr Color green = 0xFF00FF00u;          // 纯绿
constexpr Color blue = 0xFF0000FFu;           // 纯蓝
constexpr Color black = 0xFF000000u;          // 纯黑
constexpr Color white = 0xFFFFFFFFu;          // 纯白
constexpr Color gray = 0xFF808080u;           // 中灰
constexpr Color light_gray = 0xFFD3D3D3u;     // 浅灰
constexpr Color dark_gray = 0xFFA9A9A9u;      // 深灰
constexpr Color yellow = 0xFFFFFF00u;         // 黄色
constexpr Color cyan = 0xFF00FFFFu;           // 青色
constexpr Color magenta = 0xFFFF00FFu;        // 洋红
constexpr Color orange = 0xFFFFA500u;         // 橙色
constexpr Color pink = 0xFFFFC0CBu;           // 粉色
constexpr Color light_pink = 0xFFFFB6C1u;     // 浅粉
constexpr Color misty_rose = 0xFFFFE4E1u;     // 雾玫瑰
constexpr Color peach = 0xFFFFDAB9u;          // 桃色
constexpr Color lavender_blush = 0xFFFFF0F5u; // 淡紫粉
constexpr Color rose = 0xFFFF66CCu;           // 玫瑰粉
constexpr Color coral_pink = 0xFFF88379u;     // 珊瑚粉
constexpr Color transparent = 0x00000000u;    // 全透明
constexpr Color shadow = 0x66000000u;         // 半透明阴影
constexpr Color disabled = 0x80808080u;       // 禁用态灰
constexpr Color accent_blue = 0xFF2196F3u;    // 强调蓝
constexpr Color accent_green = 0xFF4CAF50u;   // 强调绿
constexpr Color accent_red = 0xFFF44336u;     // 强调红

} // namespace colors

} // namespace yuri::graphics
