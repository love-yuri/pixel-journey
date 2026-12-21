export module yuri.ui.core:transform_widget;

import std;
import :widget_base;
import :mouse_widget;
import yuri.graphics;
import yuri.ui.animation;

export namespace yuri::ui {

/**
 * 为控件及其子树提供纯绘制变换。先绕控件中心缩放、旋转，再在父坐标系中平移。
 * 布局和鼠标命中始终使用原始几何。
 * @tparam Base 普通控件选 Widget，需要鼠标事件时选 MouseWidget
 */
template <typename Base = Widget>
class TransformWidget : public Base {
  static_assert(std::same_as<Base, Widget> || std::same_as<Base, MouseWidget>);

public:
  /**
   * 创建支持视觉变换的控件。
   * @param parent 父控件，可为空
   */
  explicit TransformWidget(Widget *parent = nullptr) : Base(parent) {
  }

  /** 当前显示的缩放比例，包括动画中间值。 */
  [[nodiscard]] inline float visual_scale() const noexcept {
    return scale_;
  }

  /**
   * 立即设置等比缩放，停止正在进行的缩放动画。
   * @param scale 有限正数，1 表示原始尺寸
   */
  void set_visual_scale(float scale);

  /**
   * 从当前显示比例平滑过渡到目标比例，未挂载时立即应用。
   * @param scale 目标缩放比例
   * @param duration 过渡时长（毫秒），非正数表示立即应用
   */
  void animate_visual_scale(float scale, float duration);

  /** 获取父坐标系中的视觉偏移。 */
  [[nodiscard]] inline graphics::Point visual_offset() const noexcept {
    return offset_;
  }

  /**
   * 设置视觉偏移。
   * @param x 水平偏移，向右为正
   * @param y 垂直偏移，向下为正
   */
  void set_visual_offset(float x, float y);

  /** 获取绕中心顺时针旋转的角度。 */
  [[nodiscard]] inline float visual_rotation() const noexcept {
    return rotation_;
  }

  /**
   * 设置中心旋转角度，图元的旋转支持与 Canvas 一致。
   * @param degrees 角度，顺时针为正
   */
  void set_visual_rotation(float degrees);

  /**
   * 将变换限定在当前控件子树内。
   * @param canvas 当前画布
   */
  void render(graphics::Canvas *canvas) override;

protected:
  /**
   * 在变换后的本地坐标系绘制，派生类可在此添加裁剪和前景。
   * @param canvas 当前画布
   */
  virtual void render_local(graphics::Canvas *canvas) {
    this->paint_subtree(canvas);
  }

private:
  float scale_ = 1.f;         // 当前显示比例
  float target_scale_ = 1.f;  // 缩放动画目标
  graphics::Point offset_ {}; // 父坐标系中的偏移
  float rotation_ = 0.f;      // 顺时针旋转角度
};

} // namespace yuri::ui

namespace yuri::ui {

template <typename Base>
void TransformWidget<Base>::set_visual_scale(const float scale) {
  if (!std::isfinite(scale) || scale <= 0.f) {
    return;
  }
  if (scale_ != target_scale_) {
    animation_manager->cancel(&scale_);
  }
  target_scale_ = scale;
  if (scale_ == scale) {
    return;
  }
  scale_ = scale;
  this->request_repaint();
}

template <typename Base>
void TransformWidget<Base>::animate_visual_scale(const float scale, const float duration) {
  if (!std::isfinite(duration) || duration <= 0.f || !this->attached_window()) {
    return set_visual_scale(scale);
  }
  if (!std::isfinite(scale) || scale <= 0.f || scale == target_scale_) {
    return;
  }
  if (scale == scale_) {
    return set_visual_scale(scale);
  }
  target_scale_ = scale;
  this->start_animation(scale_, scale, duration, &scale_, animation::CubicBezier::Ease());
}

template <typename Base>
void TransformWidget<Base>::set_visual_offset(const float x, const float y) {
  if (!std::isfinite(x) || !std::isfinite(y) || (offset_.x == x && offset_.y == y)) {
    return;
  }
  offset_ = { x, y };
  this->request_repaint();
}

template <typename Base>
void TransformWidget<Base>::set_visual_rotation(const float degrees) {
  if (!std::isfinite(degrees) || rotation_ == degrees) {
    return;
  }
  rotation_ = degrees;
  this->request_repaint();
}

template <typename Base>
void TransformWidget<Base>::render(Canvas *const canvas) {
  canvas->save();
  const float x = this->x_ + offset_.x, y = this->y_ + offset_.y;
  if (rotation_ != 0.f) {
    const float cx = this->width_ * 0.5f, cy = this->height_ * 0.5f;
    canvas->translate(x + cx, y + cy);
    canvas->rotate(rotation_);
    canvas->scale(scale_, scale_);
    canvas->translate(-cx, -cy);
  } else if (scale_ != 1.f) {
    // 常用的按压动画只需一次平移和一次缩放。
    const float inset = (1.f - scale_) * 0.5f;
    canvas->translate(x + this->width_ * inset, y + this->height_ * inset);
    canvas->scale(scale_, scale_);
  } else {
    canvas->translate(x, y);
  }
  render_local(canvas);
  canvas->restore();
}

} // namespace yuri::ui
