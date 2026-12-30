//
// 单行文本测量、边界计算与省略号截断
//

export module yuri.graphics.text:layout;

import :font;
import yuri.graphics.types;
import std;

export namespace yuri::graphics {

/**
 * 返回单行文本在当前字体下的可见墨迹边界。
 * @param font 用于测量的字体
 * @param text 待测量文本
 * @return 相对基线原点的可见边界
 */
[[nodiscard]] Rect text_bounds(const Font &font, std::string_view text);

/**
 * 返回单行文本在当前字体下的可见边界宽度。
 * @param font 用于测量的字体
 * @param text 待测量文本
 * @return 可见边界宽度
 */
[[nodiscard]] float measure_text_width(const Font &font, std::string_view text);

/**
 * 返回单行文本在当前字体下的布局尺寸，宽度取步进与可见边界的较大值，
 * 高度取推荐行高与可见边界的较大值。
 * @param font 用于测量的字体
 * @param text 待测量文本
 * @return 文本尺寸
 */
[[nodiscard]] Size measure_text_size(const Font &font, std::string_view text);

/**
 * 返回字体的单行文字高度。
 * @param font 字体
 * @return ascent 与 descent 之和，不含行间额外间距
 */
[[nodiscard]] float line_height(const Font &font);

/**
 * 返回不超过最大宽度的单行文字，放不下时截断并以省略号结尾。
 * @param font 用于测量的字体
 * @param text 原始文字
 * @param max_width 最大可用宽度
 * @param ellipsis 省略号
 * @return 处理后的文字，连省略号也放不下时为空
 */
[[nodiscard]] std::string ellipsize_text(
  const Font &font,
  std::string_view text,
  float max_width,
  std::string_view ellipsis = "…"
);

} // namespace yuri::graphics

namespace yuri::graphics {

/**
 * 收集 UTF-8 文字每个字符结束后的字节位置。
 * @param text 原始文字
 * @return 每个字符结束后的字节位置
 */
std::vector<std::size_t> utf8_prefix_ends(const std::string_view text) {
  std::vector<std::size_t> ends;
  ends.reserve(text.size());
  for (std::size_t index = 0; index < text.size();) {
    const auto lead = static_cast<unsigned char>(text[index]);
    std::size_t char_size = 1;
    if ((lead & 0xE0u) == 0xC0u) {
      char_size = 2;
    } else if ((lead & 0xF0u) == 0xE0u) {
      char_size = 3;
    } else if ((lead & 0xF8u) == 0xF0u) {
      char_size = 4;
    }
    index = std::min(text.size(), index + char_size);
    ends.push_back(index);
  }
  return ends;
}

/**
 * 生成能放入指定宽度的省略号文字，放不下完整省略号时按字符缩短。
 * @param font 用于测量的字体
 * @param max_width 最大可用宽度
 * @param ellipsis 完整省略号
 * @return 可显示的省略号文字，空间不足时为空
 */
std::string fit_ellipsis(const Font &font, const float max_width, const std::string_view ellipsis) {
  const auto ends = utf8_prefix_ends(ellipsis);
  for (std::size_t count = ends.size(); count > 0; --count) {
    const auto prefix = ellipsis.substr(0, ends[count - 1]);
    if (measure_text_width(font, prefix) <= max_width) {
      return std::string(prefix);
    }
  }
  return {};
}

} // namespace yuri::graphics

namespace yuri::graphics {

Rect text_bounds(const Font &font, const std::string_view text) {
  Rect bounds {};
  static_cast<void>(font.measure_text(text, &bounds));
  // 空格没有墨迹。行首有缩进时从排版起点计宽，否则按可见边界对齐会抹去缩进。
  if (text.starts_with(' ') || text.starts_with('\t')) {
    bounds.left = std::min(0.f, bounds.left);
  }
  return bounds;
}

float measure_text_width(const Font &font, const std::string_view text) {
  return text_bounds(font, text).width();
}

Size measure_text_size(const Font &font, const std::string_view text) {
  Rect bounds {};
  const auto advance = font.measure_text(text, &bounds);
  return Size::make(std::max(advance, bounds.width()), std::max(font.spacing(), bounds.height()));
}

float line_height(const Font &font) {
  const auto metrics = font.metrics();
  return metrics.ascent + metrics.descent;
}

std::string ellipsize_text(
  const Font &font,
  const std::string_view text,
  const float max_width,
  const std::string_view ellipsis
) {
  if (text.empty() || max_width <= 0.0f) {
    return {};
  }
  if (measure_text_width(font, text) <= max_width) {
    return std::string(text);
  }

  const auto fitted_ellipsis = fit_ellipsis(font, max_width, ellipsis);
  if (fitted_ellipsis.empty()) {
    return {};
  }

  // 记录每个 UTF-8 字符的结束位置，保证不会截断在字符中间
  const auto ends = utf8_prefix_ends(text);
  // 二分查找带上省略号后仍能放下的最多字符数，空前缀一定放得下
  const auto fits = [&](const std::size_t count) {
    std::string candidate(text.substr(0, count < ends.size() ? ends[count] : text.size()));
    candidate.append(fitted_ellipsis);
    return measure_text_width(font, candidate) <= max_width;
  };
  std::size_t low = 0;
  std::size_t high = ends.size();
  while (low < high) {
    const auto mid = (low + high + 1) / 2;
    if (fits(mid)) {
      low = mid;
    } else {
      high = mid - 1;
    }
  }
  std::string result(text.substr(0, low < ends.size() ? ends[low] : text.size()));
  result.append(fitted_ellipsis);
  return result;
}

} // namespace yuri::graphics
