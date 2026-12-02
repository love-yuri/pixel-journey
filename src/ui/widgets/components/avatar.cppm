export module yuri.ui.widgets:avatar;

import std;
import yuri.skia.api;
import yuri.ui.layout.core;
import :border;
import :image;
import :text;

using namespace skia;
using namespace ui::layout;

export namespace ui::widgets {

/** 带环形边缘和文字占位的圆形头像。 */
class Avatar final : public Widget {
public:
  /**
   * 创建固定尺寸的头像。
   * @param diameter 头像直径
   * @param ring_width 外环宽度
   * @param parent 父控件
   */
  Avatar(float diameter, float ring_width, Widget *parent = nullptr);

  /**
   * 设置图片或切回文字占位。
   * @param image 已解码的头像图像
   */
  void set_image(sk_sp<SkImage> image) const;

  /**
   * 设置没有图片时的占位文字。
   * @param text 占位文字
   */
  void set_fallback(std::string_view text) const;

  /**
   * 设置头像外环与占位区的颜色。
   * @param ring 外环颜色
   * @param background 占位背景色
   * @param foreground 占位文字颜色
   */
  void set_colors(SkColor ring, SkColor background, SkColor foreground) const;

  /** 将头像图片与占位区域重叠布局。 */
  void layout_children() override;

private:
  Border *ring_;    // 圆形外环
  Border *surface_; // 圆形内底
  Label *fallback_; // 没有图片时显示的文字
  Image *image_;    // 头像图片
};

Avatar::Avatar(const float diameter, const float ring_width, Widget *parent) :
  Widget(parent), ring_(new Border(this)), surface_(new Border(ring_)),
  fallback_(new Label("", surface_)), image_(new Image(this)) {
  set_fixed_size(diameter, diameter);
  ring_->set_radius(diameter * 0.5f);
  ring_->set_padding(ring_width);

  const float inner_radius = diameter * 0.5f - ring_width;
  surface_->set_radius(inner_radius);
  fallback_->set_context_alignment(Alignment::Center);
  fallback_->set_font_size(diameter * 0.4f);
  image_->set_radius(inner_radius);
  image_->set_visible(false);
}

void Avatar::set_image(sk_sp<SkImage> image) const {
  image_->set_visible(static_cast<bool>(image));
  image_->set_image(std::move(image));
}

void Avatar::set_fallback(const std::string_view text) const {
  fallback_->set_text(text);
}

void Avatar::set_colors(const SkColor ring, const SkColor background, const SkColor foreground
) const {
  ring_->set_background(ring);
  surface_->set_background(background);
  fallback_->set_color(foreground);
}

void Avatar::layout_children() {
  ring_->set_geometry(local_bounds());
  image_->set_geometry(ring_->content_bounds());
  Widget::layout_children();
}

} // namespace ui::widgets
