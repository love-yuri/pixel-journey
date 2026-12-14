//
// 绘制纯色矩形或圆角矩形的背景节点
//

export module yuri.ui.render:background;

import :base;
import yuri.graphics;

using namespace yuri::graphics;

export namespace yuri::ui::render {

/** 绘制纯色矩形或圆角矩形的背景节点。 */
class RenderBackground final : public RenderNode {
  using RenderNode::RenderNode;

public:
  float *radius = nullptr; // 圆角半径，空指针表示直角背景

  /**
   * 绘制背景，使用所属控件提供的本地坐标。
   * @param canvas 目标画布
   */
  void draw(Canvas *canvas) override;

  /**
   * 更新背景的绘制区域。
   * @param rect 新的绘制区域
   */
  void update(Rect rect) override;

  /** 获取背景色。 */
  [[nodiscard]] Color color() const noexcept {
    return paint_.color();
  }

  /**
   * 设置背景颜色。
   * @param color 背景颜色
   */
  void set_color(Color color) noexcept;

  /**
   * 设置背景透明度。
   * @param opacity 透明度，取值范围为 [0, 1]
   */
  void set_opacity(float opacity) noexcept;

private:
  Paint paint_ = PaintDesc {
    .color = colors::transparent,
    .style = PaintStyle::Fill,
  }; // 背景绘制样式
};

inline void RenderBackground::draw(Canvas *canvas) {
  if (!visible) {
    return;
  }

  if (radius == nullptr || *radius <= 0.0f) {
    canvas->draw_rect(self_box, paint_);
  } else {
    canvas->draw_round_rect(self_box, *radius, *radius, paint_);
  }
}

void RenderBackground::update(const Rect rect) {
  self_box = rect;
}

void RenderBackground::set_color(const Color color) noexcept {
  paint_.set_color(color);
}

void RenderBackground::set_opacity(const float opacity) noexcept {
  paint_.set_alpha_f(opacity);
}

} // namespace yuri::ui::render
