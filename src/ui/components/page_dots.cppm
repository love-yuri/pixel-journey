//
// 页码指示条：每页一个点，选中项拉长为胶囊并弹性滑向新页。颜色、尺寸和点击回调由调用方提供。
//

export module yuri.ui.components:page_dots;

import std;
import yuri.ui.core;
import yuri.graphics;
import yuri.ui.animation;

using namespace yuri::graphics;
using namespace yuri::ui::animation;

export namespace yuri::ui::components {

/** 页码指示条：未选中为圆点，选中项拉长为胶囊并弹性滑向新页；点按圆点直接切页。 */
class PageDots final : public MouseWidget {
public:
  /**
   * 创建空页码条。
   * @param parent 父控件
   * @param dot 未选中圆点颜色
   * @param marker 选中胶囊颜色
   * @param slot 每个页码的触控宽度
   * @param radius 未选中圆点半径；胶囊高度为直径，长度为半径的六倍
   * @param duration 胶囊滑动时长，ms
   */
  explicit PageDots(
    Widget *parent = nullptr,
    Color dot = 0xff6f8298,
    Color marker = 0xff115fcc,
    float slot = 88.f,
    float radius = 8.f,
    float duration = 360.f
  );

  /** 取消圆点动画。 */
  ~PageDots() override;

  /**
   * 设置页数并重建圆点宽度。
   * @param count 总页数
   */
  void set_pages(int count);

  /**
   * 选中指定页。
   * @param active 页下标
   */
  void set_active(int active);

  /**
   * 设置圆点与胶囊颜色，例如随主题切换。
   * @param idle 未选中圆点颜色
   * @param active 选中胶囊颜色
   */
  void set_colors(Color idle, Color active);

  /**
   * 是否为切换页面播放滑动动画。
   * @param animated 为假时直接到达终态
   */
  void set_animated(bool animated);

  /**
   * 设置点击圆点后的回调。
   * @param selected 接收目标页下标
   */
  void set_selected(std::function<void(int)> selected);

  /**
   * 绘制未选中的圆点和选中胶囊。
   * @param canvas 已切换到本地坐标的画布
   */
  void paint(Canvas *canvas) override;

protected:

  /** 记录按下的圆点。 */
  bool on_mouse_press(MouseButton button, float x, float y) override;

  /** 在同一圆点上松开时切换到该页。 */
  bool on_mouse_release(MouseButton button, float x, float y) override;

  /** 取消按压状态。 */
  void on_mouse_cancel(MouseButton button) override;

private:
  /** 推进胶囊位置动画。 */
  void advance_marker(float position);

  int count_ = 0;                        // 总页数
  int active_ = 0;                       // 当前页下标
  int pressed_ = -1;                     // 按下的圆点下标
  float marker_ = 0.f;                   // 选中胶囊的动画位置
  Color dot_color_;                      // 未选中圆点颜色
  Color marker_color_;                    // 选中胶囊颜色
  float slot_;                           // 每个页码的触控宽度
  float radius_;                         // 未选中圆点半径
  float duration_;                       // 胶囊滑动时长，ms
  bool animated_ = true;                 // 是否播放滑动动画
  std::function<void(int)> selected_;    // 点击圆点回调
};

} // namespace yuri::ui::components

namespace yuri::ui::components {

PageDots::PageDots(
  Widget *parent,
  const Color dot,
  const Color marker,
  const float slot,
  const float radius,
  const float duration
) :
  MouseWidget(parent), dot_color_(dot), marker_color_(marker), slot_(slot), radius_(radius), duration_(duration) {
  set_preferred_size(0.f, slot_);
}

PageDots::~PageDots() {
  animation_manager->cancel(this);
}

void PageDots::set_pages(const int count) {
  count_ = std::max(0, count);
  active_ = std::clamp(active_, 0, std::max(0, count_ - 1));
  marker_ = static_cast<float>(active_);
  pressed_ = -1;
  animation_manager->cancel(this);
  set_preferred_size(static_cast<float>(count_) * slot_, slot_);
  request_repaint();
}

void PageDots::set_active(const int active) {
  if (count_ <= 0) {
    return;
  }
  const int next = std::clamp(active, 0, count_ - 1);
  if (next == active_ && marker_ == static_cast<float>(next)) {
    return;
  }
  active_ = next;
  if (!animated_) {
    animation_manager->cancel(this);
    advance_marker(static_cast<float>(active_));
    return;
  }
  start_animation<&PageDots::advance_marker>(
    marker_, static_cast<float>(active_), duration_, CubicBezier(.2f, 1.34f, .34f, 1.f)
  );
}

void PageDots::set_colors(const Color dot, const Color marker) {
  dot_color_ = dot;
  marker_color_ = marker;
  request_repaint();
}

void PageDots::set_animated(const bool animated) {
  animated_ = animated;
}

void PageDots::set_selected(std::function<void(int)> selected) {
  selected_ = std::move(selected);
}

void PageDots::advance_marker(const float position) {
  marker_ = position;
  request_repaint();
}

void PageDots::paint(Canvas *const canvas) {
  if (count_ <= 0) {
    return;
  }
  Paint idle;
  idle.set_color(dot_color_);
  Paint active;
  active.set_color(marker_color_);
  const float center_y = height() * 0.5f;
  for (int index = 0; index < count_; ++index) {
    const float center_x = static_cast<float>(index) * slot_ + slot_ * 0.5f;
    canvas->draw_circle(center_x, center_y, radius_, idle);
  }
  const float marker_x = marker_ * slot_ + slot_ * 0.5f;
  canvas->draw_round_rect(
    Rect::make_xywh(marker_x - 3.f * radius_, center_y - radius_, 6.f * radius_, radius_ * 2.f),
    radius_, radius_, active
  );
}

bool PageDots::on_mouse_press(const MouseButton button, const float x, const float y) {
  (void)y;
  if (button != MouseButton::Left || count_ <= 0) {
    return false;
  }
  const int index = static_cast<int>(std::floor(x / slot_));
  if (index < 0 || index >= count_) {
    return false;
  }
  pressed_ = index;
  return true;
}

bool PageDots::on_mouse_release(const MouseButton button, const float x, const float y) {
  (void)y;
  if (button != MouseButton::Left) {
    return false;
  }
  const int pressed = std::exchange(pressed_, -1);
  if (pressed < 0) {
    return true;
  }
  const int index = static_cast<int>(std::floor(x / slot_));
  if (index == pressed && selected_) {
    selected_(index);
  }
  return true;
}

void PageDots::on_mouse_cancel(const MouseButton button) {
  (void)button;
  pressed_ = -1;
}

} // namespace yuri::ui::components
