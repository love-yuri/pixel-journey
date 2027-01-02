export module yuri.ui.components:progress_bar;

import std;
import yuri.graphics;
import yuri.ui.render;
import yuri.ui.core;

using namespace yuri::graphics;
using yuri::ui::render::RenderBackground;

export namespace yuri::ui::components {

/** 显示零到一之间的只读进度。 */
class ProgressBar final : public Widget {
public:
  /**
   * 创建圆角进度条。
   * @param parent 父控件
   */
  explicit ProgressBar(Widget *parent = nullptr);

  /**
   * 设置当前进度。
   * @param progress 进度比例，超出零到一的值截断到边界
   */
  void set_progress(float progress);

  /**
   * 设置轨道和填充颜色。
   * @param track 轨道颜色
   * @param fill 进度颜色
   */
  void set_colors(Color track, Color fill);

  /**
   * 单独设置填充颜色。
   * @param color 填充颜色
   */
  void set_fill(const Color color) {
    fill_.set_color(color);
    request_repaint();
  }

  /** 更新进度条轨道和填充的尺寸。 */
  void layout_children() override;

  /**
   * 绘制轨道和进度。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

private:
  RenderBackground track_; // 进度轨道
  RenderBackground fill_;  // 已完成部分
  float progress_ = 0.0f;  // 当前进度比例
  float radius_ = 0.0f;    // 根据进度条高度计算的圆角
};

ProgressBar::ProgressBar(Widget *parent) : Widget(parent) {
  track_.radius = &radius_;
  fill_.radius = &radius_;
  set_colors(0xffe4e8ef, 0xff287ac5);
  set_preferred_height(6.0f);
}

void ProgressBar::set_progress(const float progress) {
  progress_ = std::clamp(progress, 0.0f, 1.0f);
  mark_layout_dirty();
}

void ProgressBar::set_colors(const Color track, const Color fill) {
  track_.set_color(track);
  fill_.set_color(fill);
  request_repaint();
}

void ProgressBar::layout_children() {
  radius_ = height() * 0.5f;
  track_.update(local_bounds());
  fill_.update(Rect::make_wh(width() * progress_, height()));
}

void ProgressBar::paint(Canvas *canvas) {
  track_.draw(canvas);
  if (progress_ > 0.0f) {
    fill_.draw(canvas);
  }
}

} // namespace yuri::ui::components
