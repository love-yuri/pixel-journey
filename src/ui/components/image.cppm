//
// 图片控件
//

export module yuri.ui.components:image;

import std;
import yuri.ui.core;
import yuri.graphics;
import yuri.ui.layout.core;
import yuri.ui.render;

using namespace yuri::ui::layout;
using namespace yuri::ui::render;

export namespace yuri::ui::components {

/** 图片控件。 */
class Image : public Widget {
public:
  /**
   * 创建图片控件。
   * @param parent 父控件
   */
  explicit Image(Widget *parent);

  /**
   * 从二进制数据中加载图片。
   * @param data 图片二进制数据
   * @param size 图片字节大小
   */
  void load_from_data(const void *data, std::size_t size);

  /**
   * 设置已解码的图片，供多个控件复用。
   * @param image 图片，空指针清除内容
   */
  void set_image(graphics::ImagePtr image);

  /**
   * 替换绑定图片，保留显式指定的期望尺寸。
   * @param image 新图片或空指针
   */
  void set_source(graphics::ImagePtr image);

  /**
   * 将图片绘制到圆角裁剪区域。
   * @param canvas 目标画布
   */
  void render(graphics::Canvas *canvas) override;

  /**
   * 设置图片圆角半径。
   * @param radius 圆角半径
   */
  void set_radius(float radius);

  /**
   * 调整图片的不透明度。
   * @param opacity 不透明度，限制在 0 到 1 之间
   */
  void set_opacity(float opacity);

protected:
  std::optional<RenderSvg> render_svg_; // SVG 节点预留
  graphics::ImagePtr image_;            // 最终渲染图像
  float radius_ = 0.0f;                 // 图片圆角
  float opacity_ = 1.0f;                // 图片不透明度

  /**
   * 根据图片的原始宽高测量期望尺寸。
   * @return 图片尺寸，无图片时为空
   */
  [[nodiscard]] graphics::Size measure_content() const override;
};

/**
 * 生成顶部到底部颜色的窄幅渐变纹理，由 GPU 采样插值并保留透明度。
 * @param start 顶部颜色
 * @param end 底部颜色
 * @return 共享的 1x256 渐变纹理
 */
[[nodiscard]] graphics::ImagePtr
vertical_gradient(const graphics::Color start, const graphics::Color end) {
  struct Entry {
    graphics::Color start = 0; // 顶部颜色
    graphics::Color end = 0;   // 底部颜色
    graphics::ImagePtr image;  // 缓存的渐变纹理
  };

  constexpr std::size_t kCacheSize = 16;                      // 固定缓存容量，避免无界增长
  static thread_local std::array<Entry, kCacheSize> cache {}; // 线程内复用渐变纹理
  static thread_local std::size_t next = 0;                   // 下一个替换槽位
  for (const auto &entry : cache) {
    if (entry.image && entry.start == start && entry.end == end) {
      return entry.image;
    }
  }
  std::array<std::uint8_t, 256 * 4> ramp {}; // 直通 Alpha 的 RGBA8 像素列
  for (int row = 0; row < 256; ++row) {
    const auto blend = [row](const graphics::Channel first, const graphics::Channel last) {
      return static_cast<std::uint8_t>(
        (static_cast<int>(first) * (255 - row) + static_cast<int>(last) * row + 127) / 255
      );
    };
    const auto offset = static_cast<std::size_t>(row) * 4;
    ramp[offset] = blend(graphics::color_red(start), graphics::color_red(end));
    ramp[offset + 1] = blend(graphics::color_green(start), graphics::color_green(end));
    ramp[offset + 2] = blend(graphics::color_blue(start), graphics::color_blue(end));
    ramp[offset + 3] = blend(graphics::color_alpha(start), graphics::color_alpha(end));
  }
  auto image = graphics::Image::from_rgba(1, 256, ramp, false);
  cache[next] = Entry { start, end, image };
  next = (next + 1) % kCacheSize;
  return image;
}

Image::Image(Widget *parent) : Widget(parent) {
}

void Image::load_from_data(const void *const data, const std::size_t size) {
  if (data == nullptr || size == 0) {
    set_image(nullptr);
    return;
  }
  const std::string_view bytes(static_cast<const char *>(data), size);
  set_image(graphics::Image::from_encoded(bytes));
}

void Image::set_image(graphics::ImagePtr image) {
  clear_preferred_size();
  set_source(std::move(image));
}

void Image::set_source(graphics::ImagePtr image) {
  image_ = std::move(image);
  mark_layout_dirty();
}

void Image::render(graphics::Canvas *canvas) {
  if (!image_) {
    return;
  }
  canvas->save();
  canvas->translate(x_, y_);
  if (radius_ > 0.0f) {
    canvas->clip_rrect(graphics::RRect::make_rect_xy(local_bounds(), radius_, radius_));
  }
  canvas->draw_image_rect(image_, local_bounds(), opacity_);
  canvas->restore();
}

void Image::set_radius(const float radius) {
  if (radius_ == radius) {
    return;
  }
  radius_ = radius;
  request_repaint();
}

void Image::set_opacity(const float opacity) {
  const float value = std::clamp(opacity, 0.f, 1.f);
  if (opacity_ == value) {
    return;
  }
  opacity_ = value;
  request_repaint();
}

graphics::Size Image::measure_content() const {
  if (!image_) {
    return graphics::Size::make_empty();
  }

  return graphics::Size::make(
    static_cast<float>(image_->width()), static_cast<float>(image_->height())
  );
}

} // namespace yuri::ui::components
