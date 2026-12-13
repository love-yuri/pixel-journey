//
// 折线趋势组件
//

export module yuri.ui.components:sparkline;

import std;
import yuri.ui.core;
import yuri.graphics;
import yuri.ui.render;

using namespace yuri::graphics;
using namespace yuri::ui::render;

export namespace yuri::ui::components {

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
  void set_colors(Color line, Color fill, Color grid, Color reference) noexcept;

  /**
   * 绘制网格、参考线和采样曲线。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

private:
  std::vector<float> samples_;                  // 最近的采样数据
  float reference_ = -1.0f;                     // 参考线数值
  float min_scale_ = 20.0f;                     // 纵轴上限的最小值
  Color line_color_ = colors::cyan;             // 曲线颜色
  Color fill_color_ = colors::transparent;      // 填充颜色
  Color grid_color_ = colors::transparent;      // 网格颜色
  Color reference_color_ = colors::transparent; // 参考线颜色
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
  const Color line,
  const Color fill,
  const Color grid,
  const Color reference
) noexcept {
  line_color_ = line;
  fill_color_ = fill;
  grid_color_ = grid;
  reference_color_ = reference;
  request_repaint();
}

void Sparkline::paint(Canvas *const canvas) {
  const auto bounds = local_bounds();
  if (bounds.width() <= 0.0f || bounds.height() <= 0.0f) {
    return;
  }

  Paint grid;
  grid.set_anti_alias(true);
  grid.set_color(grid_color_);
  grid.set_stroke_width(1.0f);
  for (int line = 1; line < 4; ++line) {
    const float y = bounds.height() * static_cast<float>(line) / 4.0f;
    canvas->draw_line(0.0f, y, bounds.width(), y, grid);
  }

  float peak = min_scale_;
  for (const float sample : samples_) {
    peak = std::max(peak, sample * 1.15f);
  }

  if (reference_ >= 0.0f) {
    const float y = bounds.height() - std::clamp(reference_ / peak, 0.0f, 1.0f) * bounds.height();
    Paint reference;
    reference.set_anti_alias(true);
    reference.set_color(reference_color_);
    reference.set_stroke_width(1.0f);
    canvas->draw_line(0.0f, y, bounds.width(), y, reference);
  }

  if (samples_.size() < 2) {
    return;
  }

  const float step = bounds.width() / static_cast<float>(samples_.size() - 1);
  PathBuilder line;
  PathBuilder fill;
  for (std::size_t index = 0; index < samples_.size(); ++index) {
    const float x = step * static_cast<float>(index);
    const float ratio = std::clamp(samples_[index] / peak, 0.0f, 1.0f);
    const float y = bounds.height() - ratio * bounds.height();
    if (index == 0) {
      line.move_to(x, y);
      fill.move_to(x, bounds.height());
      fill.line_to(x, y);
    } else {
      line.line_to(x, y);
      fill.line_to(x, y);
    }
  }
  fill.line_to(bounds.width(), bounds.height());
  fill.close();

  canvas->draw_path(fill.detach(), PaintDesc { .color = fill_color_ });
  canvas->draw_path(
    line.detach(),
    PaintDesc { .color = line_color_, .stroke_width = 1.6f, .style = PaintStyle::Stroke }
  );
}

} // namespace yuri::ui::components
