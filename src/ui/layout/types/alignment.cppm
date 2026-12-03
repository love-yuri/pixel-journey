//
// Created by love-yuri on 2026/1/15.
//

module;
// MSVC 模块中使用 SkRect 的中心计算时，需要此静态内联函数定义。
#include "include/private/SkFloatingPoint.h"
export module yuri.ui.layout.core:alignment;

import yuri.skia.api;

using namespace skia;

export namespace ui::layout {

/**
 * 水平对齐方式，单独选择左对齐、居中、右对齐或拉伸，不使用位掩码。
 */
enum class HorizontalAlignment : unsigned char {
  Left,    // 左对齐
  Center,  // 水平居中
  Right,   // 右对齐
  Stretch, // 布局时水平拉伸，遵守尺寸约束
};

/**
 * 垂直对齐方式，单独选择顶部对齐、居中、底部对齐或拉伸，不使用位掩码。
 */
enum class VerticalAlignment : unsigned char {
  Top,     // 顶部对齐
  Center,  // 垂直居中
  Bottom,  // 底部对齐
  Stretch, // 布局时垂直拉伸，遵守尺寸约束
};

/**
 * 计算内容在可用宽度内的水平偏移，不缩放或裁剪内容。
 * Stretch 返回零偏移，尺寸调整由布局负责。
 * @param alignment 水平对齐方式
 * @param available_width 已扣除内边距的可用宽度
 * @param content_width 内容宽度
 * @return 相对于可用区域左侧的偏移，内容超出区域时可为负值
 */
[[nodiscard]] float calc_aligned_offset(HorizontalAlignment alignment,
                                       float available_width,
                                       float content_width) noexcept;

/**
 * 计算内容在可用高度内的垂直偏移，不缩放或裁剪内容。
 * Stretch 返回零偏移，尺寸调整由布局负责。
 * @param alignment 垂直对齐方式
 * @param available_height 已扣除内边距的可用高度
 * @param content_height 内容高度
 * @return 相对于可用区域顶部的偏移，内容超出区域时可为负值
 */
[[nodiscard]] float calc_aligned_offset(VerticalAlignment alignment,
                                       float available_height,
                                       float content_height) noexcept;

/**
 * 水平与垂直对齐方式的组合，默认左上对齐。
 */
struct Alignment {
  HorizontalAlignment horizontal = HorizontalAlignment::Left; // 水平对齐
  VerticalAlignment vertical = VerticalAlignment::Top;        // 垂直对齐

  // 同类型静态常量在类体外完成 constexpr 定义。
  static const Alignment TopLeft;      // 左上对齐
  static const Alignment TopCenter;    // 顶部居中
  static const Alignment TopRight;     // 右上对齐
  static const Alignment CenterLeft;   // 垂直居中、水平靠左
  static const Alignment Center;       // 水平与垂直居中
  static const Alignment CenterRight;  // 垂直居中、水平靠右
  static const Alignment BottomLeft;   // 左下对齐
  static const Alignment BottomCenter; // 底部居中
  static const Alignment BottomRight;  // 右下对齐
  static const Alignment Top;          // 顶部对齐，水平居中
  static const Alignment Bottom;       // 底部对齐，水平居中
  static const Alignment Left;         // 靠左对齐，垂直居中
  static const Alignment Right;        // 靠右对齐，垂直居中

  /**
   * 重载==
   */
  bool operator==(const Alignment &alignment) const {
    return horizontal == alignment.horizontal && vertical == alignment.vertical;
  }

  /**
   * 计算将内容边界对齐到目标区域所需的平移量，不缩放或裁剪内容。
   * 目标区域应由调用方预先扣除内边距；内容边界可具有非零原点，如字体边界。
   * Stretch 在此仅按左侧或顶部对齐，不改变绘制内容的尺寸。
   * @param area 目标区域，坐标与返回的平移量使用相同单位
   * @param content 内容的本地边界，应用返回的平移量后与目标区域对齐
   * @return 应用于内容本地坐标的平移量，不一定等于平移后内容矩形的左上角
   */
  [[nodiscard]] SkPoint calc_aligned_position(SkRect area, SkRect content) const noexcept;
};

constexpr Alignment Alignment::TopLeft = { // 左上对齐
  .horizontal = HorizontalAlignment::Left,
  .vertical = VerticalAlignment::Top,
};

constexpr Alignment Alignment::TopCenter = { // 顶部居中
  .horizontal = HorizontalAlignment::Center,
  .vertical = VerticalAlignment::Top,
};

constexpr Alignment Alignment::TopRight = { // 右上对齐
  .horizontal = HorizontalAlignment::Right,
  .vertical = VerticalAlignment::Top,
};

constexpr Alignment Alignment::CenterLeft = { // 垂直居中、水平靠左
  .horizontal = HorizontalAlignment::Left,
  .vertical = VerticalAlignment::Center,
};

constexpr Alignment Alignment::Center = { // 水平与垂直居中
  .horizontal = HorizontalAlignment::Center,
  .vertical = VerticalAlignment::Center,
};

constexpr Alignment Alignment::CenterRight = { // 垂直居中、水平靠右
  .horizontal = HorizontalAlignment::Right,
  .vertical = VerticalAlignment::Center,
};

constexpr Alignment Alignment::BottomLeft = { // 左下对齐
  .horizontal = HorizontalAlignment::Left,
  .vertical = VerticalAlignment::Bottom,
};

constexpr Alignment Alignment::BottomCenter = { // 底部居中
  .horizontal = HorizontalAlignment::Center,
  .vertical = VerticalAlignment::Bottom,
};

constexpr Alignment Alignment::BottomRight = { // 右下对齐
  .horizontal = HorizontalAlignment::Right,
  .vertical = VerticalAlignment::Bottom,
};

constexpr Alignment Alignment::Top = Alignment::TopCenter;       // 顶部对齐，水平居中
constexpr Alignment Alignment::Bottom = Alignment::BottomCenter; // 底部对齐，水平居中
constexpr Alignment Alignment::Left = Alignment::CenterLeft;     // 靠左对齐，垂直居中
constexpr Alignment Alignment::Right = Alignment::CenterRight;   // 靠右对齐，垂直居中

} // namespace ui::layout

float ui::layout::calc_aligned_offset(const HorizontalAlignment alignment,
                                    const float available_width,
                                    const float content_width) noexcept {
  switch (alignment) {
    case HorizontalAlignment::Left:
    case HorizontalAlignment::Stretch:
      return 0.f;
    case HorizontalAlignment::Center:
      return (available_width - content_width) * 0.5f;
    case HorizontalAlignment::Right:
      return available_width - content_width;
  }
  return 0.f;
}

float ui::layout::calc_aligned_offset(const VerticalAlignment alignment,
                                    const float available_height,
                                    const float content_height) noexcept {
  switch (alignment) {
    case VerticalAlignment::Top:
    case VerticalAlignment::Stretch:
      return 0.f;
    case VerticalAlignment::Center:
      return (available_height - content_height) * 0.5f;
    case VerticalAlignment::Bottom:
      return available_height - content_height;
  }
  return 0.f;
}

SkPoint ui::layout::Alignment::calc_aligned_position(const SkRect area,
                                                   const SkRect content) const noexcept {
  float x = 0.f, y = 0.f;

  // 对齐对应边缘或中心，同时抵消内容边界自身的坐标偏移。
  switch (horizontal) {
    case HorizontalAlignment::Left:
    case HorizontalAlignment::Stretch:
      x = area.fLeft - content.fLeft;
      break;
    case HorizontalAlignment::Center:
      x = area.centerX() - content.centerX();
      break;
    case HorizontalAlignment::Right:
      x = area.fRight - content.fRight;
      break;
  }

  switch (vertical) {
    case VerticalAlignment::Top:
    case VerticalAlignment::Stretch:
      y = area.fTop - content.fTop;
      break;
    case VerticalAlignment::Center:
      y = area.centerY() - content.centerY();
      break;
    case VerticalAlignment::Bottom:
      y = area.fBottom - content.fBottom;
      break;
  }

  return {.fX = x, .fY = y};
}
