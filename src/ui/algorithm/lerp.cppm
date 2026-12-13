//
// 通用线性插值算法及 Color 预乘 Alpha 特化
//

export module yuri.ui.algorithm:lerp;

import yuri.graphics.types;

export namespace yuri::ui::algorithm {

template <typename T>
concept CanLerp = requires(T a, T b, float t) {
  a + b;
  a - b;
  a * t;
};

template <CanLerp T>
[[nodiscard]] T lerp(const T &from, const T &to, const float t) noexcept {
  return from + (to - from) * t;
}

template <>
[[nodiscard]] yuri::graphics::Color lerp<yuri::graphics::Color>(
  const yuri::graphics::Color &from,
  const yuri::graphics::Color &to,
  const float t
) noexcept {
  return yuri::graphics::lerp_premul(from, to, t);
}

} // namespace yuri::ui::algorithm
