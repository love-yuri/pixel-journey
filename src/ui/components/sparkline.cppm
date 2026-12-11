//
// 折线趋势组件
//

export module yuri.ui.components:sparkline;

import std;
import yuri.ui.core;
import yuri.skia.api;
import yuri.skia.resource;
import yuri.ui.render;

using namespace skia;
using namespace ui::render;

export namespace ui::components {

/** 绘制固定长度采样数据的轻量折线趋势组件。 */
class Sparkline final : public Widget {
public:
  /**
   * 创建折线趋势组件。
   * @param parent 父控件
   */
  explicit Sparkline(Widget *parent = nullptr);

  /**
   * 替换采样数据，最旧的采样在前。
   * @param samples 采样值，单位由调用方决定
   */
  void set_samples(const std::vector<float> &samples);

  /**
   * 设置参考线数值。
   * @param value 参考线对应的采样值，负值表示不绘制
   */
  void set_reference(float value) noexcept;

  /**
   * 设置纵轴的最小上限，避免低幅数据被过度放大。
   * @param value 纵轴上限的最小值，必须为正
   */
  void set_min_scale(float value) noexcept;

  /**
   * 设置曲线、填充、网格和参考线颜色。
   * @param line 曲线颜色
   * @param fill 曲线下方填充颜色
   * @param grid 网格颜色
   * @param reference 参考线颜色
   */
  void set_colors(SkColor line, SkColor fill, SkColor grid, SkColor reference) noexcept;

  /**
   * 绘制网格、参考线和采样曲线。
   * @param canvas 目标画布
   */
  void paint(SkCanvas *canvas) override;

private:
  std::vector<float> samples_;                         // 最近的采样数据
  float reference_ = -1.0f;                            // 参考线数值
  float min_scale_ = 20.0f;                            // 纵轴上限的最小值
  SkColor line_color_ = skia_colors::cyan;             // 曲线颜色
  SkColor fill_color_ = skia_colors::transparent;      // 填充颜色
  SkColor grid_color_ = skia_colors::transparent;      // 网格颜色
  SkColor reference_color_ = skia_colors::transparent; // 参考线颜色
};

Sparkline::Sparkline(Widget *parent) : Widget(parent) {
}

void Sparkline::set_samples(const std::vector<float> &samples) {
  samples_ = samples;
  request_repaint();
}

void Sparkline::set_reference(const float value) noexcept {
  reference_ = value;
  request_repaint();
}

void Sparkline::set_min_scale(const float value) noexcept {
  if (value > 0.0f) {
    min_scale_ = value;
    request_repaint();
  }
}

void Sparkline::set_colors(
  const SkColor line,
  const SkColor fill,
  const SkColor grid,
  const SkColor reference
) noexcept {
  line_color_ = line;
  fill_color_ = fill;
  grid_color_ = grid;
  reference_color_ = reference;
  request_repaint();
}

void Sparkline::paint(SkCanvas *const canvas) {
  const auto bounds = local_bounds();
  if (bounds.width() <= 0.0f || bounds.height() <= 0.0f) {
    return;
  }

  // 水平网格
  SkPaint grid;
  grid.setAntiAlias(true);
  grid.setColor(grid_color_);
  grid.setStrokeWidth(1.0f);
  for (int line = 1; line < 4; ++line) {
    const float y = bounds.height() * static_cast<float>(line) / 4.0f;
    canvas->drawLine(0.0f, y, bounds.width(), y, grid);
  }

  // 按采样数据自动确定纵轴上限，保持最小值以免小幅波动被放大
  float peak = min_scale_;
  for (const float sample : samples_) {
    peak = std::max(peak, sample * 1.15f);
  }

  if (reference_ >= 0.0f) {
    const float y = bounds.height() - std::clamp(reference_ / peak, 0.0f, 1.0f) * bounds.height();
    SkPaint reference;
    reference.setAntiAlias(true);
    reference.setColor(reference_color_);
    reference.setStrokeWidth(1.0f);
    canvas->drawLine(0.0f, y, bounds.width(), y, reference);
  }

  if (samples_.size() < 2) {
    return;
  }

  const float step = bounds.width() / static_cast<float>(samples_.size() - 1);
  SkPathBuilder line;
  SkPathBuilder fill;
  for (std::size_t index = 0; index < samples_.size(); ++index) {
    const float x = step * static_cast<float>(index);
    const float ratio = std::clamp(samples_[index] / peak, 0.0f, 1.0f);
    const float y = bounds.height() - ratio * bounds.height();
    if (index == 0) {
      line.moveTo(x, y);
      fill.moveTo(x, bounds.height());
      fill.lineTo(x, y);
    } else {
      line.lineTo(x, y);
      fill.lineTo(x, y);
    }
  }
  fill.lineTo(bounds.width(), bounds.height());
  fill.close();

  canvas->drawPath(fill.detach(), PaintDesc { .color = fill_color_ });
  canvas->drawPath(
    line.detach(),
    PaintDesc { .color = line_color_, .strokeWidth = 1.6f, .style = SkPaint::kStroke_Style }
  );
}

} // namespace ui::components
