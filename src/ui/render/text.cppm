//
// 使用预烘焙 TextBlob 绘制单行 UTF-8 文本的渲染节点
//

export module yuri.ui.render:text;

import :base;
import yuri.graphics;
import std;

using namespace yuri::graphics;

namespace yuri::ui::render {

/**
 * 测量 UTF-8 文本的可见边界宽度。
 * @param font 用于测量的字体
 * @param text 待测量文本
 * @return 文本的可见边界宽度
 */
float measure_text_width(const Font &font, const std::string_view text) {
  Rect bounds {};
  static_cast<void>(font.measure_text(text, &bounds));
  return bounds.width();
}

/**
 * 收集 UTF-8 字符前缀边界。
 * @param text 原始文本
 * @return 每个字符结束后的字节位置
 */
std::vector<std::size_t> utf8_prefix_ends(const std::string_view text) {
  std::vector<std::size_t> ends;
  ends.reserve(text.size());
  for (std::size_t i = 0; i < text.size();) {
    const auto ch = static_cast<unsigned char>(text[i]);
    std::size_t char_size = 1;
    if ((ch & 0b1110'0000) == 0b1100'0000) {
      char_size = 2;
    } else if ((ch & 0b1111'0000) == 0b1110'0000) {
      char_size = 3;
    } else if ((ch & 0b1111'1000) == 0b1111'0000) {
      char_size = 4;
    }
    i = std::min(text.size(), i + char_size);
    ends.push_back(i);
  }
  return ends;
}

/**
 * 生成可放入指定宽度的省略号文本。
 * @param font 用于测量的字体
 * @param max_width 最大可用宽度
 * @return 可显示的省略号文本，空间不足时为空
 */
std::string fit_ellipsis(const Font &font, const float max_width) {
  constexpr std::string_view kEllipsis = "..."; // 超宽文本使用的省略号
  for (std::size_t len = kEllipsis.size(); len > 0; --len) {
    if (measure_text_width(font, kEllipsis.substr(0, len)) <= max_width) {
      return std::string(kEllipsis.substr(0, len));
    }
  }
  return {};
}

/**
 * 按最大宽度截断文本，并在完整字符后追加省略号。
 * @param font 用于测量的字体
 * @param text 原始文本
 * @param max_width 最大可用宽度
 * @return 处理后的显示文本
 */
std::string ellipsize_text(const Font &font, const std::string_view text, const float max_width) {
  if (text.empty() || max_width <= 0.0f || measure_text_width(font, text) <= max_width) {
    return std::string(text);
  }

  const auto ellipsis = fit_ellipsis(font, max_width);
  const float ellipsis_width = measure_text_width(font, ellipsis);
  if (ellipsis.empty() || ellipsis_width >= max_width) {
    return ellipsis;
  }

  const auto ends = utf8_prefix_ends(text);
  std::size_t lo = 0;
  std::size_t hi = ends.size();
  while (lo < hi) {
    const std::size_t mid = (lo + hi + 1) / 2;
    const auto prefix = text.substr(0, ends[mid - 1]);
    if (measure_text_width(font, prefix) + ellipsis_width <= max_width) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }

  if (lo == 0) {
    return ellipsis;
  }
  std::string result(text.substr(0, ends[lo - 1]));
  result.append(ellipsis);
  return result;
}

} // namespace yuri::ui::render

export namespace yuri::ui::render {

/** 使用预烘焙字形缓存绘制单行文本的节点。 */
class RenderText final : public RenderNode {
  using RenderNode::RenderNode;

public:
  /**
   * 创建文字节点，并设置默认字体。
   * @param text 原始文本
   * @param rect 绘制区域
   */
  explicit RenderText(std::string_view text = "", Rect rect = Rect::make_empty());

  /**
   * 测量当前显示文本的本地可见边界。
   * @return 根据绘制区域截断后的文本边界
   */
  [[nodiscard]] Rect text_bound() const;

  /** 测量原始单行文本，包含字符推进宽度和行高，不受绘制区域和省略号影响。 */
  [[nodiscard]] Size measure_text() const;

  /**
   * 使用指定字号测量原始文本，保留当前字体的其他配置。
   * @param font_size 测量字号
   * @return 不受绘制区域限制的文本尺寸
   */
  [[nodiscard]] Size measure_text(float font_size) const;

  /**
   * 获取原始文本。
   * @return 原始文本的只读引用
   */
  [[nodiscard]] std::string_view text() const noexcept;

  /**
   * 设置字号，并更新绘制缓存。
   * @param size 字号
   */
  void set_font_size(float size);

  /**
   * 替换字体，并更新绘制缓存。
   * @param font 新字体
   */
  void set_font(const Font &font);

  /**
   * 设置文字颜色。
   * @param color 文字颜色
   */
  void set_color(Color color);

  /**
   * 设置原始文本，并更新绘制缓存。
   * @param text 原始文本
   */
  void set_text(std::string_view text);

  /**
   * 设置内容对齐方式，并更新绘制缓存。
   * @param alignment 水平与垂直对齐方式
   */
  void set_alignment(Alignment alignment);

  /**
   * 设置内容和对齐方式，并更新绘制缓存。
   * @param text 原始文本
   * @param alignment 水平与垂直对齐方式
   */
  void set_text_and_alignment(std::string_view text, Alignment alignment);

  /**
   * 使用已有字形缓存绘制文字。
   * @param canvas 目标画布
   */
  void draw(Canvas *canvas) override;

  /**
   * 更新绘制区域，重新计算显示文本、绘制原点和字形缓存。
   * @param rect 新的绘制区域
   */
  void update(Rect rect) override;

private:
  float x_ = 0.0f;                     // 文字绘制原点的 x 坐标
  float y_ = 0.0f;                     // 文字绘制原点的 y 坐标
  Font font_ { font::default_font() }; // 使用的字体
  std::string text_;                   // 原始文本
  Paint paint_ = PaintDesc {};         // 绘制样式
  TextBlobPtr blob_;                   // 预烘焙字形缓存
  Alignment alignment_ {};             // 内容对齐方式
};

RenderText::RenderText(const std::string_view text, const Rect rect) :
  RenderNode(rect), text_(text) {
}

Rect RenderText::text_bound() const {
  auto font_rect = Rect::make_empty();
  const auto display_text = ellipsize_text(font_, text_, self_box.width());
  static_cast<void>(font_.measure_text(display_text, &font_rect));
  return font_rect;
}

void RenderText::set_font_size(const float size) {
  if (size == font_.size()) {
    return;
  }

  font_.set_size(size);
  update(self_box);
}

Size RenderText::measure_text() const {
  return measure_text(font_.size());
}

Size RenderText::measure_text(const float font_size) const {
  auto font = font_;
  font.set_size(font_size);
  auto bounds = Rect::make_empty();
  const auto advance = font.measure_text(text_, &bounds);
  return Size::make(std::max(advance, bounds.width()), std::max(font.spacing(), bounds.height()));
}

void RenderText::set_font(const Font &font) {
  font_ = font;
  update(self_box);
}

void RenderText::set_color(const Color color) {
  paint_.set_color(color);
}

void RenderText::set_text(const std::string_view text) {
  if (this->text_ == text) {
    return;
  }

  this->text_ = text;
  update(self_box);
}

void RenderText::set_alignment(const Alignment alignment) {
  if (alignment_ == alignment) {
    return;
  }

  alignment_ = alignment;
  update(self_box);
}

void RenderText::set_text_and_alignment(const std::string_view text, const Alignment alignment) {
  if (alignment_ == alignment && text == text_) {
    return;
  }
  alignment_ = alignment;
  text_ = text;
  update(self_box);
}

std::string_view RenderText::text() const noexcept {
  return text_;
}

inline void RenderText::draw(Canvas *canvas) {
  if (!visible || !blob_) {
    return;
  }

  const auto &matrix = canvas->total_matrix();
  auto x = x_;
  auto y = y_;
  if (matrix.is_translate()) {
    const auto dx = matrix.translate_x();
    const auto dy = matrix.translate_y();
    x = std::round(x + dx) - dx;
    y = std::round(y + dy) - dy;
  }
  canvas->draw_text_blob(blob_, x, y, paint_);
}

void RenderText::update(const Rect rect) {
  self_box = rect;
  auto font_rect = Rect::make_empty();
  const auto display_text = ellipsize_text(font_, text_, self_box.width());
  static_cast<void>(font_.measure_text(display_text, &font_rect));
  const auto pos = alignment_.calc_aligned_position(self_box, font_rect);
  x_ = pos.x;
  y_ = pos.y;
  blob_ = TextBlob::make(display_text, font_);
}

} // namespace yuri::ui::render
