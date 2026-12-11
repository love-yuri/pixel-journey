//
// Created by yuri on 2026/11/29.
//

export module yuri.ui.components:image;

import std;
import yuri.ui.core;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.render;

using namespace skia;
using namespace ui::layout;
using namespace ui::render;

export namespace ui::components {

/**
 * 图片控件
 */
class Image : public Widget {
public:
  /**
   * 创建图片控件。
   * @param parent 父控件
   */
  explicit Image(Widget *parent);

  /**
   * 从二进制数据中加载图片
   * @param data 图片二进制数据
   * @param size 图片大小
   */
  void load_from_data(const void *data, std::size_t size);

  /**
   * 设置已解码的图片，供多个控件复用。
   * @param image 图片，空指针清除内容
   */
  void set_image(sk_sp<SkImage> image);

  /**
   * 将图片绘制到圆角裁剪区域。
   * @param canvas 目标画布
   */
  void render(SkCanvas *canvas) override;

  /**
   * 设置图片圆角
   */
  void set_radius(float radius);

protected:
  std::optional<RenderSvg> render_svg_; // svg 节点
  sk_sp<SkImage> image_;                // 最终渲染image
  float radius_ = 0;                    // 图片圆角

  /**
   * 根据图片的原始宽高测量期望尺寸。
   * @return 图片尺寸，无图片时为空
   */
  SkSize measure_content() const override;
};

Image::Image(Widget *parent) : Widget(parent) {
}

void Image::load_from_data(const void *data, const std::size_t size) {
  const auto sk_data = SkData::MakeWithCopy(data, size);
  set_image(images::DeferredFromEncodedData(sk_data));
}

void Image::set_image(sk_sp<SkImage> image) {
  image_ = std::move(image);
  clear_preferred_size();
  mark_layout_dirty();
}

void Image::render(SkCanvas *canvas) {
  if (!image_) {
    return;
  }
  canvas->save();
  canvas->translate(x_, y_);
  canvas->clipRRect(SkRRect::MakeRectXY(local_bounds(), radius_, radius_), true);
  canvas->drawImageRect(
    image_, local_bounds(), SkSamplingOptions(SkFilterMode::kLinear, SkMipmapMode::kLinear), nullptr
  );
  canvas->restore();
}

void Image::set_radius(const float radius) {
  radius_ = radius;
}

SkSize Image::measure_content() const {
  if (!image_) {
    return SkSize::MakeEmpty();
  }

  return {
    .fWidth = static_cast<float>(image_->width()),
    .fHeight = static_cast<float>(image_->height()),
  };
}

} // namespace ui::components
