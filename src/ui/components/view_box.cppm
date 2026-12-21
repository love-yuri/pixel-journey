export module yuri.ui.components:view_box;

import std;
import yuri.graphics;
import yuri.ui.core;
import yuri.ui.layout;

using namespace yuri::graphics;

export namespace yuri::ui::components {

/** 设计区域适配容器的方式。 */
enum class Stretch {
  Uniform,       // 等比完整显示，居中留白
  UniformToFill, // 等比铺满，居中裁剪
  Fill,          // 横纵独立缩放
  None,          // 原尺寸居中
  FitWidth,      // 固定设计宽度，高度随容器变化
  FitHeight,     // 固定设计高度，宽度随容器变化
};

/** 在独立的设计坐标系中排列子控件，绘制和鼠标命中共用布局变换。 */
class ViewBox final : public Widget {
public:
  /**
   * 默认按子控件的期望尺寸等比适应可用空间。
   * @param parent 父控件
   */
  explicit ViewBox(Widget *parent = nullptr);

  /**
   * 指定设计尺寸，两个值同时为零时恢复自动测量。
   * @param width 设计宽度
   * @param height 设计高度
   * @throws std::invalid_argument 尺寸不同时为零且并非两个有限正数
   */
  void set_design_size(float width, float height);

  /**
   * 设置适配方式。
   * @param stretch 缩放策略
   */
  void set_stretch(Stretch stretch);

  /** 获取当前适配方式。 */
  [[nodiscard]] Stretch stretch() const noexcept {
    return stretch_;
  }

  /** 获取最近一次布局的设计坐标到容器本地坐标的变换。 */
  [[nodiscard]] Matrix content_transform() const noexcept {
    return viewport_.transform;
  }

  /** 按设计区域排列子控件。 */
  void layout_children() override;

  /**
   * 将缩放与裁剪限制在此子树内。
   * @param canvas 当前画布
   */
  void render(Canvas *canvas) override;

protected:
  /** 以指定设计尺寸或子控件的自然尺寸参与父布局。 */
  [[nodiscard]] Size measure_content() const override;

  /** 提供与绘制一致的命中和浮层定位信息。 */
  [[nodiscard]] const ChildViewport *child_viewport() const noexcept override {
    return &viewport_;
  }

private:
  Size design_size_;                   // 空尺寸表示自动测量
  Stretch stretch_ = Stretch::Uniform; // 默认完整显示
  ChildViewport viewport_;             // 当前子布局的变换与裁剪范围
};

} // namespace yuri::ui::components

namespace yuri::ui::components {

ViewBox::ViewBox(Widget *parent) : Widget(parent) {
  set_hit_test_mode(HitTestMode::ChildrenOnly);
}

void ViewBox::set_design_size(const float width, const float height) {
  if (
    (width != 0.f || height != 0.f)
    && (!std::isfinite(width) || !std::isfinite(height) || width <= 0.f || height <= 0.f)
  ) {
    throw std::invalid_argument("设计尺寸须为两个有限正数或同时为零");
  }
  const Size next { width, height };
  if (design_size_ != next) {
    design_size_ = next;
    mark_layout_dirty();
  }
}

void ViewBox::set_stretch(const Stretch stretch) {
  if (stretch_ != stretch) {
    stretch_ = stretch;
    mark_layout_dirty();
  }
}

Size ViewBox::measure_content() const {
  return design_size_.is_empty() ? Widget::measure_content() : design_size_;
}

void ViewBox::layout_children() {
  auto size = measure_content();
  if (size.is_empty()) {
    size = { width_, height_ };
  }
  viewport_ = {};
  if (width_ > 0.f && height_ > 0.f) {
    float sx = width_ / size.width;
    float sy = height_ / size.height;
    switch (stretch_) {
      case Stretch::Uniform: sx = sy = std::min(sx, sy); break;
      case Stretch::UniformToFill: sx = sy = std::max(sx, sy); break;
      case Stretch::Fill: break;
      case Stretch::None: sx = sy = 1.f; break;
      case Stretch::FitWidth:
        sy = sx;
        size.height = height_ / sy;
        break;
      case Stretch::FitHeight:
        sx = sy;
        size.width = width_ / sx;
        break;
    }
    viewport_.bounds = Rect::make_wh(size.width, size.height);
    viewport_.transform = Matrix {
      .scale_x = sx,
      .trans_x = (width_ - size.width * sx) * .5f,
      .scale_y = sy,
      .trans_y = (height_ - size.height * sy) * .5f,
    };
  }
  for (auto *child : children_) {
    if (child->visible()) {
      layout::LayersLayout::arrange(viewport_.bounds, child);
      child->update_layout();
    }
  }
}

void ViewBox::render(Canvas *const canvas) {
  if (viewport_.bounds.is_empty()) {
    return;
  }
  canvas->save();
  canvas->translate(x_, y_);
  // 先裁掉铺满时溢出的内容，再防止子控件绘制到设计区域外的留白。
  canvas->clip_rect(local_bounds());
  canvas->concat(viewport_.transform);
  canvas->clip_rect(viewport_.bounds);
  paint_subtree(canvas);
  canvas->restore();
}

} // namespace yuri::ui::components
