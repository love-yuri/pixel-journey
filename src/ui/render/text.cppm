//
// 使用预烘焙 TextBlob 绘制单行 UTF-8 文本的渲染节点
//

export module yuri.ui.render:text;

import :base;
import yuri.graphics;
import std;

using namespace yuri::graphics;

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

  /** 获取当前使用的字体。 */
  [[nodiscard]] const Font &font() const noexcept {
    return font_;
  }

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
  return text_bounds(font_, ellipsize_text(font_, text_, self_box.width()));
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
  return measure_text_size(font, text_);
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
  const auto display_text = ellipsize_text(font_, text_, self_box.width());
  const auto pos = alignment_.calc_aligned_position(self_box, text_bounds(font_, display_text));
  x_ = pos.x;
  y_ = pos.y;
  blob_ = TextBlob::make(display_text, font_);
}

} // namespace yuri::ui::render
