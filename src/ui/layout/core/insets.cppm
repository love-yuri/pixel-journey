//
// Created by love-yuri on 2026/1/22.
//

export module yuri.ui.layout.core:insets;

import std;

export namespace yuri::ui::layout {

struct Insets {
  float left = 0, right = 0, top = 0, bottom = 0;
  constexpr Insets() = default;

  /**
   * 使用默认实现
   */
  auto operator<=>(const Insets &) const = default;

  /**
   * 创建insets
   * @param all 所有
   */
  explicit constexpr Insets(const float all) : left(all), right(all), top(all), bottom(all) {
  }

  /**
   * 创建insets
   * @param l 左侧
   * @param t 顶部
   * @param r 右侧
   * @param b 底部
   */
  constexpr Insets(const float l, const float t, const float r, const float b) :
    left(l), right(r), top(t), bottom(b) {
  }

  /**
   * 创建insets
   * @param lr 左右两侧
   * @param tb 上下两侧
   */
  constexpr Insets(const float lr, const float tb) : left(lr), right(lr), top(tb), bottom(tb) {
  }

  /**
   * 设置所有值
   */
  void set_all(const float all) noexcept {
    left = all;
    right = all;
    top = all;
    bottom = all;
  }

  /**
   * 仅设置左侧边距
   */
  constexpr static Insets from_left(const float l) noexcept {
    return { l, 0, 0, 0 };
  }

  /**
   * 仅设置顶部边距
   */
  constexpr static Insets from_top(const float t) noexcept {
    return { 0, t, 0, 0 };
  }

  /**
   * 仅设置右侧边距
   */
  constexpr static Insets from_right(const float r) noexcept {
    return { 0, 0, r, 0 };
  }

  /**
   * 仅设置底部边距
   */
  constexpr static Insets from_bottom(const float b) noexcept {
    return { 0, 0, 0, b };
  }
};

} // namespace yuri::ui::layout
