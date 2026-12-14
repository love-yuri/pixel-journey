//
// 分隔线组件
//

export module yuri.ui.components:divider;

import std;
import yuri.ui.core;
import yuri.graphics;

using namespace yuri::graphics;

export namespace yuri::ui::components {

/** 水平分隔线，用于分隔相邻内容区域。 */
class Divider final : public Widget {
public:
  /**
   * 创建水平分隔线。
   * @param parent 父控件
   */
  explicit Divider(Widget *parent = nullptr);

  /**
   * 设置线条颜色。
   * @param color 线条颜色
   */
  void set_color(Color color);

  /**
   * 设置线条粗细，同时更新期望高度。
   * @param value 正数粗细
   */
  void set_thickness(float value);

  /** 获取线条颜色。 */
  [[nodiscard]] Color color() const noexcept {
    return color_;
  }

  /** 获取线条粗细。 */
  [[nodiscard]] float thickness() const noexcept {
    return thickness_;
  }

  /**
   * 在控件垂直居中位置绘制线条。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

private:
  Color color_ = 0x33ffffff; // 线条颜色
  float thickness_ = 1.0f;   // 线条粗细
};

Divider::Divider(Widget *parent) : Widget(parent) {
  set_preferred_height(thickness_);
}

void Divider::set_color(const Color color) {
  if (color_ == color) {
    return;
  }
  color_ = color;
  request_repaint();
}

void Divider::set_thickness(const float value) {
  const auto next = std::max(0.0f, value);
  if (thickness_ == next) {
    return;
  }
  thickness_ = next;
  set_preferred_height(thickness_);
}

void Divider::paint(Canvas *const canvas) {
  if (thickness_ <= 0.0f || width() <= 0.0f) {
    return;
  }

  Paint paint;
  paint.set_anti_alias(true);
  paint.set_color(color_);
  const auto y = (height() - thickness_) * 0.5f;
  canvas->draw_rect(Rect::make_xywh(0.0f, y, width(), thickness_), paint);
}

} // namespace yuri::ui::components
