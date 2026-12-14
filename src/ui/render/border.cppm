//
// 绘制直角或圆角描边边框的节点
//

export module yuri.ui.render:border;

import :base;
import yuri.graphics;
import std;

using namespace yuri::graphics;

export namespace yuri::ui::render {

/** 绘制矩形或圆角矩形边框的节点。 */
class RenderBorder : public RenderNode {
  using RenderNode::RenderNode;

public:
  float *radius = nullptr; // 圆角大小

  /**
   * 绘制边框。
   * @param canvas 目标画布
   */
  void draw(Canvas *canvas) override;

  /**
   * 更新边框绘制区域（按线宽一半向内收缩）。
   * @param rect 控件外包矩形
   */
  void update(Rect rect) override;

  /**
   * 设置边框宽度。
   * @param width 边框宽度（像素）
   */
  void setWidth(const float width) noexcept {
    paint_.set_stroke_width(width);
  }

  /**
   * 设置边框颜色。
   * @param c 边框颜色
   */
  void setColor(const Color c) noexcept {
    paint_.set_color(c);
  }

private:
  Paint paint_ = PaintDesc {
    .color = colors::gray,
    .style = PaintStyle::Stroke,
  }; // 边框绘制样式
};

inline void RenderBorder::draw(Canvas *canvas) {
  if (!visible || paint_.stroke_width() == 0.0f) {
    return;
  }

  if (radius == nullptr || *radius <= 0.0f) {
    canvas->draw_rect(self_box, paint_);
  } else {
    canvas->draw_round_rect(self_box, *radius, *radius, paint_);
  }
}

void RenderBorder::update(const Rect rect) {
  const auto inset = paint_.stroke_width() * 0.5f;
  self_box.left = rect.left + inset;
  self_box.top = rect.top + inset;
  self_box.right = rect.right - inset;
  self_box.bottom = rect.bottom - inset;
}

} // namespace yuri::ui::render
