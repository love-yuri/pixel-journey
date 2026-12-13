//
// Created by yuri on 2026/1/27.
//

export module yuri.ui.layout.core:size_constraints;

import std;

export namespace yuri::ui::layout {

/**
 * 尺寸约束，由调用方保证 0 <= min <= max，最小值有限，上限可为正无穷。
 */
struct SizeConstraints {
  float min_w = 0.f;                                    // 最小宽度
  float min_h = 0.f;                                    // 最小高度
  float max_w = std::numeric_limits<float>::infinity(); // 最大宽度
  float max_h = std::numeric_limits<float>::infinity(); // 最大高度

  /**
   * 将宽度约束到非负的合法范围 [min_w, max_w]。
   * @param width 待约束的宽度
   * @return 约束后的宽度
   */
  [[nodiscard]] float clamp_width(float width) const noexcept;

  /**
   * 将高度约束到非负的合法范围 [min_h, max_h]。
   * @param height 待约束的高度
   * @return 约束后的高度
   */
  [[nodiscard]] float clamp_height(float height) const noexcept;
};

} // namespace yuri::ui::layout

float yuri::ui::layout::SizeConstraints::clamp_width(const float width) const noexcept {
  return std::clamp(width, min_w, max_w);
}

float yuri::ui::layout::SizeConstraints::clamp_height(const float height) const noexcept {
  return std::clamp(height, min_h, max_h);
}
