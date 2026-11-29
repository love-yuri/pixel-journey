//
// Created by yuri on 2026/11/29.
//

export module yuri.ui.widgets:image;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.render;

using namespace skia;
using namespace ui::layout;
using namespace ui::render;

export namespace ui::widgets {

/**
 * 图片控件
 */
class Image : public Widget {
public:
  /**
   * 默认构造
   */
  explicit Image(Widget *parent);

  /**
   * 从uri中加载图片
   * @param uri 图片url
   */
  void load_from_uri(std::string_view uri, std::string_view data);

  /**
   * 重写render
   */
  void render(SkCanvas *canvas) override;

  /**
   * 设置图片圆角
   */
  void set_radius(float radius);

protected:
  std::optional<RenderSvg> render_svg_; // svg 节点
  sk_sp<SkImage> image_;                // 最终渲染image
  float radius_;                        // 图片圆角

  /**
   * image的计算size由图片提供
   */
  SkSize measure_content() const override;
};

Image::Image(Widget *parent) : Widget(parent) {
}

void Image::load_from_uri(std::string_view uri, std::string_view data) {
  const auto sk_data = SkData::MakeWithCopy(data.data(), data.size());
  const auto image = images::DeferredFromEncodedData(sk_data);
  yuri::info("size: w -> {}, h -> {}", image->width(), image->height());
  image_ = image;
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

} // namespace ui::widgets
