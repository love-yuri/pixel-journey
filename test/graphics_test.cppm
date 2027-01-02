//
// 渲染器功能测试：图像解码与
// mipmap、路径填充与描边、旋转、椭圆、描边文字、图层与模糊、SVG、字体度量 像素断言通过离屏 GPU
// 目标读回，需要可用的 Vulkan 设备和显示会话。
//

export module yuri.test.graphics;

import std;
import yuri.graphics;
import yuri.ui.components;
import yuri.ui.style;
import yuri.ui.render;
import yuri.core;

using namespace yuri;

using namespace yuri::graphics;

namespace {

/** 检查测试条件，失败时抛出带源码位置的异常。 */
void require(
  const bool condition,
  const std::string_view message,
  const std::source_location location = std::source_location::current()
) {
  if (!condition) {
    throw std::runtime_error(
      std::format("{}:{} {}", location.file_name(), location.line(), message)
    );
  }
}

/** 离屏测试表面：渲染一帧后可按 0xAARRGGBB 读取像素。 */
class Surface final {
public:
  explicit Surface(const std::uint32_t width, const std::uint32_t height) :
    width_(width), height_(height),
    target_(rhi::default_device().create_offscreen_target(width, height, 1)) {
  }

  /**
   * 录制一帧并提交。
   * @param fn 本帧的绘制
   * @param clear 清屏颜色，真实窗口的背景色是不透明的
   */
  template <typename Draw>
  void draw(Draw &&fn, const Color clear = colors::transparent) {
    auto *const canvas = target_->begin_frame();
    canvas->clear(clear);
    fn(canvas);
    target_->submit(false);
  }

  /** 读回整帧像素。 */
  void readback() {
    pixels_.assign(static_cast<std::size_t>(width_) * height_, 0);
    require(
      target_->readback_bgra(pixels_.data(), static_cast<std::size_t>(width_) * 4u), "读回像素"
    );
  }

  /** 读取 0xAARRGGBB 像素。 */
  [[nodiscard]] std::uint32_t pixel(const std::uint32_t x, const std::uint32_t y) const noexcept {
    return pixels_[static_cast<std::size_t>(y) * width_ + x];
  }

  /** 读取像素透明度。 */
  [[nodiscard]] std::uint32_t alpha(const std::uint32_t x, const std::uint32_t y) const noexcept {
    return pixel(x, y) >> 24u;
  }

  /** 统计透明度超过阈值的像素数量。 */
  [[nodiscard]] std::size_t ink(const std::uint32_t threshold = 0u) const noexcept {
    return static_cast<std::size_t>(
      std::ranges::count_if(pixels_, [threshold](const std::uint32_t value) {
        return (value >> 24u) > threshold;
      })
    );
  }

  /** 透明度总和，用于检查模糊前后的能量守恒。 */
  [[nodiscard]] double alpha_sum() const noexcept {
    double total = 0.0;
    for (const auto value : pixels_) {
      total += static_cast<double>(value >> 24u);
    }
    return total;
  }

  /** 统计一块区域里三个颜色通道都低于阈值的像素数量，即深色笔迹的像素数。 */
  [[nodiscard]] std::size_t dark(
    const std::uint32_t x0,
    const std::uint32_t y0,
    const std::uint32_t x1,
    const std::uint32_t y1,
    const std::uint32_t threshold = 128u
  ) const noexcept {
    std::size_t count = 0;
    for (std::uint32_t y = y0; y < y1; ++y) {
      for (std::uint32_t x = x0; x < x1; ++x) {
        const std::uint32_t value = pixel(x, y);
        if (
          (value & 0xFFu) < threshold && ((value >> 8u) & 0xFFu) < threshold
          && ((value >> 16u) & 0xFFu) < threshold
        ) {
          ++count;
        }
      }
    }
    return count;
  }

  /** 写入临时 SVG 文件并返回路径。 */
  [[nodiscard]] static std::filesystem::path write_svg(const std::string_view content) {
    const auto path = std::filesystem::temp_directory_path()
                      / std::format("pixel-journey-render-{}.svg", yuri::uuid::generate());
    std::ofstream(path) << content;
    return path;
  }

private:
  std::uint32_t width_;                          // 表面宽度
  std::uint32_t height_;                         // 表面高度
  std::unique_ptr<rhi::OffscreenTarget> target_; // 离屏渲染目标
  std::vector<std::uint32_t> pixels_;            // 读回的像素
};

// 共 457 字节：4x2，第一行红绿蓝白，第二行全黑，质量 100、无色度抽样
constexpr std::array<std::uint8_t, 457> kJpeg {
  0xFF, 0xD8, 0xFF, 0xE0, 0x00, 0x10, 0x4A, 0x46, 0x49, 0x46, 0x00, 0x01, 0x01, 0x00, 0x00, 0x01,
  0x00, 0x01, 0x00, 0x00, 0xFF, 0xDB, 0x00, 0x43, 0x00, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xFF, 0xDB, 0x00, 0x43, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01,
  0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0x01, 0xFF, 0xC0,
  0x00, 0x11, 0x08, 0x00, 0x02, 0x00, 0x04, 0x03, 0x01, 0x11, 0x00, 0x02, 0x11, 0x01, 0x03, 0x11,
  0x01, 0xFF, 0xC4, 0x00, 0x14, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0A, 0xFF, 0xC4, 0x00, 0x1B, 0x10, 0x00, 0x02, 0x03, 0x01,
  0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x05, 0x06, 0x03, 0x04,
  0x07, 0x08, 0x02, 0x09, 0xFF, 0xC4, 0x00, 0x14, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xC4, 0x00, 0x1D, 0x11, 0x00,
  0x03, 0x01, 0x00, 0x02, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x04,
  0x05, 0x06, 0x03, 0x02, 0x23, 0x11, 0x12, 0x24, 0x22, 0xFF, 0xDA, 0x00, 0x0C, 0x03, 0x01, 0x00,
  0x02, 0x11, 0x03, 0x11, 0x00, 0x3F, 0x00, 0x17, 0xD9, 0xD7, 0xD0, 0x9E, 0xFA, 0xC8, 0x05, 0x11,
  0x05, 0x92, 0xF7, 0x0F, 0x5F, 0xE5, 0xC0, 0xCB, 0x93, 0x80, 0xD1, 0x60, 0xD9, 0xD7, 0x4B, 0x6D,
  0x09, 0x22, 0x89, 0x99, 0xAA, 0xBE, 0x09, 0x4E, 0xB1, 0x62, 0x23, 0x96, 0x9D, 0x46, 0x54, 0xBA,
  0x4E, 0xB2, 0xAA, 0xBA, 0xCA, 0xCC, 0x17, 0xEC, 0xC3, 0x2D, 0xA8, 0x57, 0xD7, 0x41, 0x06, 0x8E,
  0x5F, 0x23, 0x84, 0x0F, 0xAD, 0x5D, 0x87, 0xCA, 0xA9, 0x32, 0x11, 0x7E, 0x64, 0x73, 0x82, 0x1E,
  0x04, 0xF2, 0x6C, 0x3A, 0x55, 0x21, 0x05, 0xA5, 0x03, 0xAA, 0xC6, 0x61, 0x26, 0x5D, 0x9F, 0xA8,
  0x6A, 0xC4, 0x63, 0x53, 0x47, 0x43, 0x4A, 0x78, 0xC0, 0xE3, 0x86, 0x26, 0x50, 0x3E, 0x74, 0xE4,
  0x8E, 0x1A, 0x31, 0x68, 0x71, 0x3B, 0xB4, 0xEE, 0x3D, 0xD3, 0x5D, 0xBB, 0x5A, 0x52, 0x50, 0x3E,
  0xAC, 0xA2, 0x65, 0xA7, 0xEC, 0xF7, 0xF5, 0x55, 0x4D, 0xCC, 0x7F, 0x51, 0x4C, 0xE8, 0xCE, 0x5E,
  0x48, 0x69, 0x41, 0x48, 0xF9, 0x81, 0xEE, 0xDF, 0x39, 0x3B, 0x4D, 0xD8, 0xB8, 0x6E, 0x71, 0x8C,
  0x98, 0x12, 0x41, 0x84, 0xED, 0xB7, 0x3F, 0xFF, 0xD9,
};

/** 验证 JPEG 解码与无法识别数据的处理。 */
void test_jpeg_decode() {
  const std::string_view bytes(reinterpret_cast<const char *>(kJpeg.data()), kJpeg.size());
  const auto image = Image::from_encoded(bytes);
  require(image && image->width() == 4 && image->height() == 2, "解码出 4x2 的 JPEG");
  const auto pixels = image->pixels();
  require(pixels[0] > 230 && pixels[1] < 30 && pixels[2] < 30, "第一个像素为红色");
  require(pixels[4] < 30 && pixels[5] > 220 && pixels[6] < 30, "第二个像素为绿色");
  require(pixels[8] < 30 && pixels[9] < 30 && pixels[10] > 220, "第三个像素为蓝色");
  require(pixels[15] == 255 && pixels[19] == 255, "白色与黑色像素不透明");
  require(Image::from_encoded("not an image") == nullptr, "无法识别的数据返回空");
}

/** 验证 mipmap 链的层数、尺寸、降采样结果与缩小绘制时的采样。 */
void test_mipmap_chain() {
  std::vector<std::uint8_t> rgba(4 * 4 * 4);
  for (int y = 0; y < 4; ++y) {
    for (int x = 0; x < 4; ++x) {
      const bool red = x < 2;
      std::uint8_t *const px = rgba.data() + (y * 4 + x) * 4;
      px[0] = red ? 255 : 0;
      px[1] = 0;
      px[2] = red ? 0 : 255;
      px[3] = 255;
    }
  }
  const auto image = Image::from_rgba(4, 4, rgba, true);
  require(image->level_count() == 3, "4x4 图像有 3 级 mipmap");
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  const auto second = image->level(1, &width, &height);
  require(width == 2 && height == 2, "第二级为 2x2");
  require(second[0] > 240 && second[2] < 16, "第二级在纯色区块内保持原色");
  const auto third = image->level(2, &width, &height);
  require(width == 1 && height == 1 && third[0] > 120 && third[0] < 136, "第三级为 1x1 的紫色");
  require(image->level(9).size() == 4, "越界层级取最后一层");

  // 缩小到 1x1 时应取到平均色，而不是红蓝中的某一种
  Surface surface(1, 1);
  surface.draw([&](Canvas *canvas) {
    canvas->draw_image_rect(image, Rect::make_wh(1.0f, 1.0f));
  });
  surface.readback();
  const auto color = surface.pixel(0, 0);
  const auto red = (color >> 16u) & 0xFFu;
  const auto blue = color & 0xFFu;
  require(red > 118 && red < 138 && blue > 118 && blue < 138, "缩小绘制使用 mipmap 得到平均色");
}

/** 图像圆形遮罩中心在裁剪区外时仍使用完整半径。 */
void test_image_mask() {
  const auto image = Image::from_rgba(4, 4, std::vector<std::uint8_t>(64, 255), true);
  Surface s(50, 32);
  s.draw([&](Canvas *c) {
    c->clip_rect(Rect::make_xywh(2, 3, 34, 26));
    c->draw_masked_image(
      image, Rect::make_wh(50, 32), RRect::make_rect_xy(Rect::make_xywh(12, -10, 52, 52), 26, 26)
    );
  });
  s.readback();
  require(
    s.alpha(13, 16) > 230 && s.alpha(13, 4) < 15 && s.alpha(23, 16) == 255,
    "圆形揭示遮罩保持原始圆心"
  );
  require(
    s.alpha(38, 16) == 0 && s.alpha(26, 1) == 0 && s.alpha(5, 16) == 0, "图像遮罩与原裁剪区域取交集"
  );
  Surface circles(100, 32);
  circles.draw([&](Canvas *c) {
    for (int n = 0; n < 2; ++n) {
      c->save();
      c->translate(n * 50.f, 0);
      c->clip_rect(Rect::make_xywh(2, 1, 46, 30));
      c->draw_radial_image(image, Rect::make_wh(50, 32), { 46.f, 4.f }, 25.f, n != 0);
      c->restore();
    }
  });
  circles.readback();
  require(
    circles.alpha(45, 5) == 255 && circles.alpha(95, 5) == 0 && circles.alpha(52, 30) == 255
      && circles.alpha(49, 20) == 0 && circles.alpha(99, 20) == 0,
    "圆内与圆外均保留视口裁剪"
  );
  for (int i = 2; i < 48; ++i) {
    const auto sum = circles.alpha(i, 12) + circles.alpha(i + 50, 12);
    require(sum >= 254 && sum <= 256, "正向和反向圆形遮罩应当互补");
  }
  auto single = Image::from_premultiplied_rgba(4, 4, std::vector<std::uint8_t>(64, 255));
  require(
    single && single->level_count() == 1 && image->level_count() == 3, "原尺寸纹理无需额外 mip 层级"
  );
}

/** 放大卡片的阴影时，边缘与四角应保持原来的半径与模糊宽度，拼接处不能透出底色。 */
void test_shadow_slices() {
  ui::style::Style style;
  style.normal().radius(12.f).box_shadow({ { .blur = 10.f, .color = 0xffffffff } });
  ui::style::StyleBox full, compact, strip;
  for (auto *box : { &full, &compact, &strip }) {
    box->set_style(style);
  }
  full.set_geometry(20, 20, 270, 114);
  compact.set_geometry(20, 174, 128, 78);
  strip.set_geometry(20, 290, 270, 18);
  Surface surface(320, 336);
  surface.draw([&](Canvas *c) {
    for (auto *box : { &full, &compact, &strip }) {
      box->update_layout();
      box->render(c);
    }
  });
  surface.readback();
  auto alpha = [&](int x, int y) {
    return static_cast<int>(surface.alpha(x, y));
  };
  require(
    alpha(110, 75) == 255 && alpha(110, 19) > 65 && alpha(110, 19) < 160
      && alpha(20, 20) < alpha(110, 19),
    "卡片阴影的圆角和模糊过渡"
  );
  for (int y = 4; y < 54; ++y) {
    for (int x = 4; x < 54; ++x) {
      require(std::abs(alpha(x, y) - alpha(x, y + 154)) <= 1, "放大后圆角形状不变");
      require(std::abs(alpha(x, y) - alpha(309 - x, 153 - y)) <= 1, "九切片对角对称");
    }
  }
  for (int x = 48; x <= 261; ++x) {
    require(alpha(x, 76) == 255 && std::abs(alpha(x, 19) - alpha(120, 19)) <= 1, "九切片横向无缝");
    require(
      alpha(x, 299) > 190 && std::abs(alpha(x, 299) - alpha(120, 299)) <= 1,
      "仅拉伸水平方向的短条阴影"
    );
  }
  for (int y = 48; y <= 105; ++y) {
    require(std::abs(alpha(19, y) - alpha(19, 75)) <= 1, "九切片纵向无缝");
  }
}

/** CSS opacity 对整个容器合成一次，内部不透明元素应盖住宿主背景。 */
void test_style_group_opacity() {
  ui::style::Style style;
  style.normal().background(0xffff0000).opacity(.5f);
  ui::style::StyleBox host;
  host.set_style(style);
  auto *child = new ui::components::Border(&host);
  child->set_background(0xff0000ff);
  host.set_geometry(0, 0, 32, 32);
  host.update_layout();
  Surface surface(32, 32);
  surface.draw([&](Canvas *c) {
    host.render(c);
  });
  surface.readback();
  auto p = surface.pixel(16, 16);
  require(
    surface.alpha(16, 16) >= 126 && surface.alpha(16, 16) <= 129 && (p & 0xff0000) == 0,
    "宿主合成透明度不会遗漏子控件或透出底色"
  );
}

/** 平移、换色与裁剪复用网格，缩放、描边或路径变化后必须重建。 */
void test_cached_path() {
  auto path =
    PathBuilder().move_to(3, 3).line_to(16, 3).line_to(16, 16).line_to(3, 16).close().detach();
  CachedPath cache(path);
  Paint paint;
  paint.set_color(0xffe32165);
  Surface s(64, 36);
  s.draw([&](Canvas *c) {
    c->draw_path(cache, paint);
    c->save();
    c->translate(21, 0);
    c->clip_rect(Rect::make_xywh(0, 0, 10, 26));
    paint.set_color(0xff3162ad);
    c->draw_path(cache, paint);
    c->restore();
    c->translate(35, 0);
    c->scale(1.5f, 1.5f);
    c->draw_path(cache, paint);
  });
  s.readback();
  require(s.pixel(8, 8) == 0xffe32165 && s.pixel(28, 8) == 0xff3162ad, "网格平移与换色");
  require(s.alpha(33, 8) == 0 && s.alpha(56, 21) == 255, "缓存遵守裁剪并响应缩放");
  s.draw([&](Canvas *c) {
    paint.set_style(PaintStyle::Stroke);
    paint.set_stroke_width(4);
    c->draw_path(cache, paint);
    paint.set_stroke_width(1);
    c->translate(22, 0);
    c->draw_path(cache, paint);
    cache.reset(PathBuilder().move_to(20, 27).line_to(40, 27).detach());
    paint.set_stroke_width(3);
    c->draw_path(cache, paint);
  });
  s.readback();
  require(
    s.alpha(8, 8) == 0 && s.alpha(4, 8) > 220 && s.alpha(26, 8) < 10, "填充切换描边并调整线宽"
  );
  require(s.alpha(51, 27) > 220, "显式重置路径会更换网格");
}

/** 验证路径填充的抗锯齿，以及半透明折线描边在拐角处不叠加变深。 */
void test_path_fill_and_stroke() {
  PathBuilder triangle_builder;
  triangle_builder.move_to(2, 2).line_to(30, 2).line_to(2, 30).close();
  Surface fill(32, 32);
  fill.draw([&](Canvas *canvas) {
    Paint paint;
    paint.set_color(colors::white);
    canvas->draw_path(triangle_builder.detach(), paint);
  });
  fill.readback();
  require(fill.alpha(4, 4) == 255, "三角形内部被填充");
  require(fill.alpha(28, 28) == 0, "三角形外部保持透明");
  require(fill.ink(20) - fill.ink(235) > 10, "斜边存在抗锯齿过渡像素");

  PathBuilder line_builder;
  line_builder.move_to(4, 16).line_to(16, 6).line_to(28, 16);
  Surface stroke(32, 32);
  stroke.draw([&](Canvas *canvas) {
    Paint paint;
    paint.set_color(from_argb(128, 255, 0, 0));
    paint.set_style(PaintStyle::Stroke);
    paint.set_stroke_width(4.0f);
    paint.set_stroke_cap(StrokeCap::Round);
    paint.set_stroke_join(StrokeJoin::Round);
    canvas->draw_path(line_builder.detach(), paint);
  });
  stroke.readback();
  // 该像素同时落在两条线段的圆头范围之内，是描边片段的接缝处
  {
    std::string row;
    for (std::uint32_t x = 11; x <= 20; ++x) {
      row += std::format(" {:3}", stroke.alpha(x, 7));
    }
    const auto joint = stroke.alpha(15, 7);
    require(
      joint >= 120 && joint <= 136,
      std::format("拐角处透明度不被叠加，实际 {}，第 7 行{}", joint, row)
    );
  }
  require(stroke.alpha(10, 12) >= 120 && stroke.alpha(10, 12) <= 136, "线段中部透明度正确");
  require(stroke.alpha(16, 20) == 0 && stroke.alpha(16, 30) == 0, "折线之外没有像素");
}

/** 验证旋转变换下的矩形，以及椭圆的范围。 */
void test_rotate_and_oval() {
  Surface surface(40, 40);
  surface.draw([&](Canvas *canvas) {
    canvas->save();
    canvas->translate(20, 20);
    canvas->rotate(90.0f);
    Paint paint;
    paint.set_color(colors::white);
    // 竖长条旋转 90 度后成为横长条
    canvas->draw_rect(Rect::make_xywh(-4, -14, 8, 28), paint);
    canvas->restore();
    Paint red;
    red.set_color(colors::red);
    canvas->draw_oval(Rect::make_xywh(2, 2, 8, 16), red);
  });
  surface.readback();
  require(surface.pixel(20, 20) == 0xFFFFFFFFu, "旋转矩形中心被填充");
  require(surface.alpha(32, 20) == 255 && surface.alpha(8, 20) == 255, "旋转后矩形横向延伸");
  require(surface.alpha(20, 26) == 0 && surface.alpha(20, 13) == 0, "旋转后矩形纵向只有 8 像素");
  require(surface.pixel(6, 10) == 0xFFFF0000u, "椭圆内部为红色");
  require(surface.alpha(8, 10) == 255, "椭圆右侧内部被填充");
  require(surface.alpha(2, 2) == 0, "椭圆外接矩形角落透明");
}

/** 验证描边文字沿字形轮廓展开，而不是同色重复填充。 */
void test_stroked_text() {
  const auto blob = TextBlob::make("国A", font::default_font());
  require(blob != nullptr, "创建文本块");
  Surface plain(120, 48);
  Surface outlined(120, 48);
  plain.draw([&](Canvas *canvas) {
    Paint paint;
    paint.set_color(colors::white);
    canvas->draw_text_blob(blob, 8, 36, paint);
  });
  outlined.draw([&](Canvas *canvas) {
    Paint paint;
    paint.set_color(colors::white);
    paint.set_style(PaintStyle::Stroke);
    paint.set_stroke_width(4.0f);
    canvas->draw_text_blob(blob, 8, 36, paint);
  });
  plain.readback();
  outlined.readback();
  require(plain.ink() > 200, "填充文字有输出");
  require(outlined.ink() > plain.ink() * 13 / 10, "描边显著扩大字形的覆盖范围");
}

/** 验证模糊图层：中心保持不透明，边缘外侧出现过渡，总不透明度守恒。 */
void test_blur_layer() {
  Surface surface(64, 64);
  surface.draw([&](Canvas *canvas) {
    const Rect bounds = Rect::make_xywh(8, 8, 48, 48);
    Paint layer;
    layer.set_blur_sigma(4.0f);
    canvas->save_layer(&bounds, &layer);
    Paint white;
    white.set_color(colors::white);
    canvas->draw_rect(Rect::make_xywh(24, 24, 16, 16), white);
    canvas->restore();
  });
  surface.readback();
  // 16x16 的方块用 sigma 4 模糊后，中心仍接近不透明：两个方向各剩约 95.4%
  const auto center = surface.alpha(32, 32);
  require(center > 220 && center < 245, std::format("模糊图层中心接近不透明，实际 {}", center));
  const auto edge = surface.alpha(41, 32);
  require(edge > 20 && edge < 235, std::format("矩形边缘外侧出现模糊过渡，实际 {}", edge));
  require(surface.alpha(56, 32) == 0 && surface.alpha(2, 2) == 0, "远离矩形处透明");
  require(
    std::abs(surface.alpha_sum() - 16.0 * 16.0 * 255.0) < 0.12 * 16.0 * 16.0 * 255.0,
    std::format("模糊前后总不透明度守恒，实际 {}", surface.alpha_sum())
  );
}

/** 验证大半径模糊按模糊半径降低图层分辨率后，结果与高斯公式一致。 */
void test_blur_downscaled() {
  Surface surface(160, 160);
  surface.draw([&](Canvas *canvas) {
    const Rect bounds = Rect::make_xywh(24, 24, 112, 112);
    Paint layer;
    layer.set_blur_sigma(16.0f);
    canvas->save_layer(&bounds, &layer);
    Paint white;
    white.set_color(colors::white);
    canvas->draw_rect(Rect::make_xywh(72, 72, 16, 16), white);
    canvas->restore();
  });
  surface.readback();
  // 两个方向各剩 2 * Φ(0.5) - 1 ≈ 38.3%，乘积约 14.7%
  const auto center = surface.alpha(80, 80);
  require(
    center > 25 && center < 50, std::format("降采样模糊的中心亮度符合高斯公式，实际 {}", center)
  );
  require(surface.alpha(28, 80) == 0, "超出核半径的位置没有输出");
  require(
    std::abs(surface.alpha_sum() - 16.0 * 16.0 * 255.0) < 0.12 * 16.0 * 16.0 * 255.0,
    std::format("降采样模糊前后总不透明度守恒，实际 {}", surface.alpha_sum())
  );
}

/** 验证同一帧内先后打开尺寸不同的两个模糊图层，各自的输出都保留在目标上。 */
void test_blur_layer_sequence() {
  Surface surface(360, 250);
  surface.draw([&](Canvas *canvas) {
    Paint background;
    background.set_color(0xFF1E2228);
    canvas->draw_rect(Rect::make_wh(360.0f, 250.0f), background);

    const Rect glow_bounds = Rect::make_xywh(30, 10, 320, 230);
    Paint glow_layer;
    glow_layer.set_blur_sigma(16.0f);
    canvas->save_layer(&glow_bounds, &glow_layer);
    Paint glow;
    glow.set_color(from_argb(255, 255, 76, 119));
    canvas->draw_oval(Rect::make_xywh(40, 20, 140, 90), glow);
    canvas->restore();

    const Rect shadow_bounds = Rect::make_xywh(30, 30, 320, 220);
    Paint shadow_layer;
    shadow_layer.set_blur_sigma(6.0f);
    canvas->save_layer(&shadow_bounds, &shadow_layer);
    Paint shadow;
    shadow.set_color(0xFF000000);
    canvas->draw_round_rect(Rect::make_xywh(50, 46, 280, 170), 14.0f, 14.0f, shadow);
    canvas->restore();
  });
  surface.readback();
  const auto above = surface.pixel(100, 26);
  require(
    (above >> 16u & 0xFFu) > (above & 0xFFu) + 40,
    std::format("第一个图层的粉色辉光保留在目标上，实际 {:08X}", above)
  );
}

/**
 * 验证路径抗锯齿的边缘覆盖率以真实轮廓为中心：形状不会被撑粗或在平滑拐角处发虚，
 * 被切成两个三角形的细描边梯形两侧都参与覆盖计算。
 */
void test_stroke_edge_coverage() {
  const auto check =
    [&](
      const std::uint32_t actual,
      const std::uint32_t low,
      const std::uint32_t high,
      const std::string_view what
    ) {
      require(
        actual >= low && actual <= high,
        std::format("{}，实际 {}，应在 [{}, {}]", what, actual, low, high)
      );
    };
  {
    // 整数坐标上的 2px 直线恰好覆盖两行像素，相邻行完全透明
    Surface surface(16, 16);
    surface.draw([&](Canvas *canvas) {
      PathBuilder line;
      line.move_to(2, 4).line_to(14, 4);
      Paint paint;
      paint.set_color(colors::red);
      paint.set_style(PaintStyle::Stroke);
      paint.set_stroke_width(2.0f);
      canvas->draw_path(line.detach(), paint);
    });
    surface.readback();
    check(surface.alpha(8, 2), 0, 0, "直线上方一行应透明");
    check(surface.alpha(8, 3), 255, 255, "直线第一行应不透明");
    check(surface.alpha(8, 4), 255, 255, "直线第二行应不透明");
    check(surface.alpha(8, 5), 0, 0, "直线下方一行应透明");
  }
  {
    // 半透明 1px 圆环：顶部内外各一行约半覆盖，圆心空洞透明
    Surface surface(16, 16);
    surface.draw([&](Canvas *canvas) {
      PathBuilder circle;
      circle.move_to(14, 8);
      circle.cubic_to(14, 11.3f, 11.3f, 14, 8, 14);
      circle.cubic_to(4.7f, 14, 2, 11.3f, 2, 8);
      circle.cubic_to(2, 4.7f, 4.7f, 2, 8, 2);
      circle.cubic_to(11.3f, 2, 14, 4.7f, 14, 8);
      circle.close();
      Paint paint;
      paint.set_color(from_argb(128, 0, 255, 0));
      paint.set_style(PaintStyle::Stroke);
      paint.set_stroke_width(1.0f);
      canvas->draw_path(circle.detach(), paint);
    });
    surface.readback();
    check(surface.alpha(8, 0), 0, 0, "圆环外侧应透明");
    check(surface.alpha(8, 1), 35, 95, "圆环顶部外行半覆盖");
    check(surface.alpha(8, 2), 35, 95, "圆环顶部内行半覆盖");
    check(surface.alpha(8, 3), 0, 0, "圆环内侧应透明");
    check(surface.alpha(8, 8), 0, 0, "圆环圆心应透明");
  }
  {
    // 显式正 64 边形：顶点在 (8,2)，外偏移线在 x=7.5 与 8.5 处均距像素中心约 0.02px
    Surface surface(16, 16);
    surface.draw([&](Canvas *canvas) {
      PathBuilder polygon;
      constexpr int kSides = 64;
      for (int i = 0; i < kSides; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / static_cast<float>(kSides);
        const float x = 8.0f + 6.0f * std::cos(angle);
        const float y = 8.0f + 6.0f * std::sin(angle);
        if (i == 0) {
          polygon.move_to(x, y);
        } else {
          polygon.line_to(x, y);
        }
      }
      polygon.close();
      Paint paint;
      paint.set_color(from_argb(128, 0, 255, 0));
      paint.set_style(PaintStyle::Stroke);
      paint.set_stroke_width(1.0f);
      canvas->draw_path(polygon.detach(), paint);
    });
    surface.readback();
    check(surface.alpha(7, 1), 50, 72, "64 边形顶部左侧半覆盖");
    check(surface.alpha(8, 1), 50, 72, "64 边形顶部右侧半覆盖");
    check(surface.alpha(6, 2), 80, 100, "64 边形左上内缘");
    check(surface.alpha(9, 2), 80, 100, "64 边形右上内缘");
    check(surface.alpha(8, 8), 0, 0, "64 边形圆心应透明");
  }
}

/** 验证透明度图层把内容作为整体合成，重叠部分不叠加变深。 */
void test_alpha_layer() {
  Surface surface(32, 32);
  surface.draw([&](Canvas *canvas) {
    canvas->save_layer_alpha(0.5f);
    Paint red;
    red.set_color(colors::red);
    canvas->save();
    canvas->draw_rect(Rect::make_xywh(2, 2, 12, 12), red);
    canvas->restore(); // 模拟第一个子控件返回；后续兄弟仍在同一个透明图层中。
    canvas->draw_rect(Rect::make_xywh(8, 8, 12, 12), red);
    canvas->restore();
    Paint white;
    white.set_color(colors::white);
    canvas->draw_rect(Rect::make_xywh(20, 2, 8, 8), white);
  });
  surface.readback();
  require(surface.alpha(4, 4) >= 127 && surface.alpha(4, 4) <= 129, "图层内单层像素为半透明");
  require(surface.alpha(10, 10) >= 127 && surface.alpha(10, 10) <= 129, "图层内重叠区域不叠加变深");
  require(surface.pixel(24, 6) == 0xFFFFFFFFu, "图层外的绘制不受影响");
}

/** 快照接管原离屏目标后仍可采样，BGRA 采样颜色和方向需与 CPU 读回一致。 */
void test_texture_snapshot() {
  const auto capture = [](Color base, unsigned slots) {
    auto target = rhi::default_device().create_offscreen_target(90, 40, slots);
    auto *c = target->begin_frame();
    c->clear(base);
    Paint p;
    p.set_color(colors::blue);
    c->draw_rect(Rect::make_xywh(0, 0, 30, 16), p);
    target->submit(false);
    return rhi::OffscreenTarget::into_texture(std::move(target));
  };
  auto first = capture(colors::red, 1);
  auto second = capture(colors::white, 2);
  require(first && second, "单帧和多缓冲快照均可绘制");
  Surface surface(180, 40);
  surface.draw([&](Canvas *c) {
    c->draw_image_rect(first, Rect::make_wh(90, 40));
    c->draw_image_rect(second, Rect::make_xywh(90, 0, 90, 40));
  });
  first.reset();
  second.reset();
  surface.readback();
  require(
    surface.pixel(5, 5) == colors::blue && surface.pixel(95, 5) == colors::blue
      && surface.pixel(75, 25) == colors::red && surface.pixel(165, 25) == colors::white,
    "快照纹理相互独立，创建目标销毁后保持可用"
  );
}

/** 全屏首层可省去离屏透明度合成，其他情况保留正常的图层语义。 */
void test_root_fade() {
  Surface surface(90, 48);
  auto draw = [](Canvas *c) {
    c->save_layer_alpha(.5f);
    Paint p;
    p.set_color(colors::red);
    c->draw_rect(Rect::make_xywh(0, 0, 50, 40), p);
    c->save();
    c->translate(24, 0);
    p.set_color(colors::blue);
    c->draw_rect(Rect::make_xywh(0, 0, 48, 40), p);
    c->restore();
    c->restore();
  };
  auto layered = [](Canvas *c) {
    return std::ranges::contains(c->draw_list().batches(), BatchKind::BeginLayer, &DrawBatch::kind);
  };
  surface.draw(
    [&](Canvas *c) {
      draw(c);
      require(!layered(c), "纯色窗口首个全屏淡入不分配离屏图层");
    },
    colors::white
  );
  surface.readback();
  auto center = surface.pixel(33, 22);
  require(
    center == surface.pixel(60, 22) && (center & 255) == 255 && ((center >> 16) & 255) >= 126
      && ((center >> 16) & 255) <= 129 && surface.pixel(85, 43) == colors::white,
    "重叠处只淡入一次，不会透出下层红色"
  );
  surface.draw([&](Canvas *c) {
    draw(c);
    require(layered(c), "透明窗口保留图层合成");
  });
  surface.draw(
    [&](Canvas *c) {
      c->save_layer_alpha(.5f);
      c->erase_round_rect(Rect::make_wh(18, 18), 3);
      c->restore();
      require(layered(c), "含擦除的批次保留原图层");
    },
    colors::white
  );
  surface.draw(
    [&](Canvas *c) {
      c->clip_rect(Rect::make_wh(72, 32));
      draw(c);
      require(layered(c), "局部裁剪保留图层");
    },
    colors::white
  );
}

/**
 * 验证不透明清屏下图层之前的内容仍然保留。真实窗口的背景色不透明；图层若跟着用它清屏，
 * 合成时就会把图层范围内之前画好的内容整片盖掉。
 */
void test_layer_over_opaque_clear() {
  Surface surface(300, 60);
  surface.draw(
    [&](Canvas *canvas) {
      Paint black;
      black.set_color(colors::black);
      canvas->draw_rect(Rect::make_xywh(0, 0, 40, 40), black); // 图层之前
      canvas->save_layer_alpha(0.5f);
      Paint blue;
      blue.set_color(colors::blue);
      canvas->draw_rect(Rect::make_xywh(120, 5, 30, 30), blue); // 图层之内
      canvas->restore();
      canvas->draw_rect(Rect::make_xywh(240, 0, 40, 40), black); // 图层之后
    },
    colors::white
  );
  surface.readback();
  require(surface.dark(5, 5, 35, 35) == 900u, "图层之前绘制的内容在不透明清屏下保留");
  require(surface.dark(245, 5, 275, 35) == 900u, "图层之后绘制的内容保留");
  require(
    surface.pixel(10, 50) == 0xFFFFFFFFu && surface.pixel(290, 50) == 0xFFFFFFFFu,
    "图层没有画过的位置仍是清屏色"
  );
}

/**
 * 验证网格之后继续绘制的四边形。网格与四边形管线共用顶点绑定点，
 * 切换后不重新绑定实例缓冲的话，其后的矩形和文字都会消失。
 */
void test_quads_after_mesh() {
  const auto blob = TextBlob::make("国A", font::default_font());
  require(blob != nullptr, "创建文本块");
  Surface surface(320, 60);
  surface.draw(
    [&](Canvas *canvas) {
      Paint black;
      black.set_color(colors::black);
      canvas->draw_rect(Rect::make_xywh(0, 10, 30, 30), black); // 先绑定四边形实例缓冲
      PathBuilder triangle;
      triangle.move_to(70, 5).line_to(110, 5).line_to(90, 50).close();
      canvas->draw_path(triangle.detach(), black);                // 切换到网格顶点缓冲
      canvas->draw_rect(Rect::make_xywh(140, 10, 30, 30), black); // 网格之后的矩形
      canvas->draw_text_blob(blob, 200, 40, black);               // 网格之后的文字
      canvas->draw_circle(300, 25, 12, black);                    // 再往后的圆
    },
    colors::white
  );
  surface.readback();
  require(surface.dark(3, 13, 27, 37) == 576u, "网格之前的矩形");
  require(surface.dark(73, 10, 107, 44) > 400u, "网格本身");
  require(surface.dark(143, 13, 167, 37) == 576u, "网格之后的矩形保留");
  require(surface.dark(200, 16, 280, 44) > 100u, "网格之后的文字保留");
  require(surface.dark(292, 17, 308, 33) > 150u, "网格之后的圆保留");
}

/**
 * 验证嵌套图层逐层合成：内层图层的不透明度作用在外层图层之内，外层在内层之后的内容同样受外层约束。
 * 直接写到主目标的错误合成会让内层的透明度与外层之后的绘制都不受外层影响。
 */
void test_nested_alpha_layer() {
  Surface surface(32, 32);
  surface.draw([&](Canvas *canvas) {
    canvas->save_layer_alpha(0.5f);
    Paint red;
    red.set_color(colors::red);
    canvas->draw_rect(Rect::make_xywh(2, 2, 8, 8), red);
    canvas->save_layer_alpha(0.5f);
    Paint green;
    green.set_color(colors::green);
    canvas->draw_rect(Rect::make_xywh(16, 16, 8, 8), green);
    canvas->restore();
    Paint blue;
    blue.set_color(colors::blue);
    canvas->draw_rect(Rect::make_xywh(4, 20, 8, 8), blue);
    canvas->restore();
  });
  surface.readback();
  require(surface.alpha(5, 5) >= 127 && surface.alpha(5, 5) <= 129, "外层图层内的像素为半透明");
  // 内层叠在外层之内：0.5 × 0.5 = 0.25
  const auto inner = surface.alpha(20, 20);
  require(
    inner >= 62 && inner <= 66,
    std::format("内层图层的不透明度与外层相乘，实际 {}，应约为 64", inner)
  );
  const auto after = surface.alpha(6, 24);
  require(
    after >= 127 && after <= 129,
    std::format("外层图层在内层结束之后的内容仍受外层不透明度约束，实际 {}", after)
  );
  // 预乘的纯绿色：红蓝通道为零，绿通道等于透明度
  const auto inner_pixel = surface.pixel(20, 20);
  require(
    (inner_pixel & 0x00FF00FFu) == 0u && ((inner_pixel >> 8u) & 0xFFu) == (inner_pixel >> 24u),
    std::format("内层像素是预乘的纯绿色，实际 {:08X}", inner_pixel)
  );
}

/** 验证 SVG 的描边、不透明度、圆弧路径、currentColor，以及加载失败的处理。 */
void test_svg_rendering() {
  using yuri::ui::render::RenderSvg;
  const auto path = Surface::write_svg(
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16" viewBox="0 0 16 16">
    <path d="M2 4 H14" stroke="#ff0000" stroke-width="2"/>
    <circle cx="8" cy="8" r="6" fill="none" stroke="#00ff00" stroke-width="1" opacity="0.5"/>
    <path d="M3 13 A 5 5 0 0 1 13 13 Z" fill="currentColor"/>
  </svg>)"
  );
  RenderSvg icon(path.string());
  const auto missing = yuri::ui::render::load_svg(
    (std::filesystem::temp_directory_path() / "pixel-journey-missing.svg").string()
  );
  std::filesystem::remove(path);
  require(missing == nullptr, "不存在的 SVG 返回空文档");
  require(icon.valid() && icon.width() == 16.0f && icon.height() == 16.0f, "加载 SVG 及其尺寸");
  icon.set_color(colors::blue);

  Surface surface(16, 16);
  surface.draw([&](Canvas *canvas) {
    icon.draw(canvas);
  });
  surface.readback();
  require(surface.pixel(8, 4) == 0xFFFF0000u, "红色横线不透明");
  {
    const auto top = surface.alpha(8, 2);
    require(top > 40 && top < 90, std::format("半透明圆周在顶部，实际 {}", top));
  }
  require(surface.alpha(0, 0) == 0, "角落透明");
  require(surface.pixel(8, 10) == 0xFF0000FFu, "填充路径使用 currentColor");

  const auto asym = Surface::write_svg(
    R"(<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16">
         <rect x="1" y="2" width="5" height="8" fill="currentColor"/>
       </svg>)"
  );
  const auto doc = yuri::ui::render::load_svg(asym.string());
  std::filesystem::remove(asym);
  require(doc != nullptr, "加载非对称图标");
  Surface pair(32, 16);
  pair.draw([&](Canvas *c) {
    c->draw_svg(*doc, Rect::make_wh(16, 16), colors::blue);
    c->translate(32, 0);
    c->scale(-1, 1);
    c->draw_svg(*doc, Rect::make_wh(16, 16), colors::red, .5f);
  });
  pair.readback();
  require(pair.pixel(3, 5) == 0xFF0000FFu, "首个图标保持原始颜色");
  require(
    pair.alpha(20, 5) == 0 && pair.alpha(28, 5) >= 127 && pair.alpha(28, 5) <= 128
      && (pair.pixel(28, 5) & 0x00FFFFu) == 0,
    "相同缩放的翻转图标独立平移、着色和透明度"
  );

  // 兼容直接取三角网格的调用方。平移和换色复用几何，等面积的非均匀拉伸需要重建。
  std::vector<geometry::FillVertex> mesh;
  doc->emit(Matrix::identity(), colors::blue, 1.f, mesh);
  const auto count = mesh.size();
  require(count > 0, "SVG 输出三角网格");
  doc->emit(Matrix::make_translate(9, 4), colors::red, 1.f, mesh);
  require(
    mesh.size() == count * 2 && mesh[0].color == colors::blue && mesh[count].color == colors::red
      && std::abs(mesh[count].x - mesh[0].x - 9) < .001f
      && std::abs(mesh[count].y - mesh[0].y - 4) < .001f,
    "输出网格追加并单独应用颜色和平移"
  );
  mesh.clear();
  doc->emit(Matrix::make_scale(2.f, .5f), colors::blue, 1.f, mesh);
  require(
    !mesh.empty() && std::ranges::max_element(mesh, {}, &geometry::FillVertex::x)->x > 10.f,
    "等面积变换时按 X 与 Y 两个轴重建几何"
  );
}

/** 同一份矢量文档平移、换色、镜像和旋转后不能复用错误的几何或颜色。 */
void test_svg_transform_cache() {
  const auto document = svg::SvgDocument::parse(
    R"(<svg width="16" height="16" viewBox="0 0 16 16">
    <rect x="1" y="2" width="5" height="6" fill="currentColor" stroke="#00ff00"/>
    </svg>)"
  );
  require(document != nullptr, "加载非对称 SVG");
  Surface target(32, 24);
  const auto draw = [&](const Matrix &matrix, const Color color, const float opacity) {
    target.draw([&](Canvas *canvas) {
      canvas->concat(matrix);
      canvas->draw_svg(*document, Rect::make_wh(16, 16), color, opacity);
    });
    target.readback();
  };
  draw(Matrix::identity(), 0xffff0000u, 1.f);
  require(target.pixel(3, 5) == 0xffff0000u, "初次绘制使用红色");
  draw(Matrix::make_translate(8, 0), 0xff0000ffu, 1.f);
  require(target.pixel(11, 5) == 0xff0000ffu && !target.alpha(3, 5), "平移与换色独立生效");
  draw(Matrix::make_translate(4, 3), 0xff0000ffu, .5f);
  require(std::abs(int(target.alpha(7, 8)) - 128) <= 1, "透明度改变时更新顶点颜色");
  auto mirror = Matrix::make_scale(-1, 1);
  mirror.trans_x = 16;
  draw(mirror, 0xffff0000u, 1.f);
  require(target.pixel(13, 5) == 0xffff0000u && !target.alpha(3, 5), "镜像与原图不能混用");
  auto rotation = Matrix::make_rotate(90);
  rotation.trans_x = 16;
  draw(rotation, 0xffff0000u, 1.f);
  require(target.pixel(10, 3) == 0xffff0000u && !target.alpha(3, 5), "旋转后位置正确");
  draw(Matrix::make_scale(2, .5f), 0xffff0000u, 1.f);
  require(target.pixel(9, 2) == 0xffff0000u && !target.alpha(3, 6), "非等比缩放独立缓存");
}

/** 验证字体度量接口，以及关闭 hinting 后的线性度量和亚像素相位。 */
void test_font_metrics() {
  Font font = font::default_font();
  font.set_size(20.0f);
  const FontMetrics hinted = font.metrics();
  require(
    hinted.ascent > 0.0f && hinted.descent > 0.0f
      && hinted.height >= hinted.ascent + hinted.descent,
    "行度量有效"
  );
  require(std::abs(hinted.height - font.spacing()) < 1.0e-3f, "行高等于推荐行距");

  Font smooth = font;
  smooth.set_hinting(false);
  smooth.set_subpixel(true);
  const FontMetrics linear = smooth.metrics();
  require(linear.ascent > 0.0f && linear.height > 0.0f, "线性度量有效");
  const auto blob = TextBlob::make("首页 A", smooth);
  require(blob && blob->glyphs(2).size() == blob->glyphs(0).size(), "亚像素相位不改变字形数量");

  require(
    std::abs(line_height(font) - (hinted.ascent + hinted.descent)) < 1.0e-3f,
    "行高等于上升与下降之和"
  );
  const auto width = measure_text_width(font, "首页 Music 123");
  require(width > 0.0f && measure_text_size(font, "首页 Music 123").width >= width, "布局宽度有效");
  require(text_bounds(font, "首页").width() > 0.0f, "可见边界有效");
  require(measure_text_width(font, "  abc") > measure_text_width(font, "abc"), "保留代码行首缩进");
  const auto ellipsized = ellipsize_text(font, "首页 Music 123", measure_text_width(font, "首页"));
  require(ellipsized.ends_with("…"), "超宽文字截断后以省略号结尾");
  require(
    measure_text_width(font, ellipsized) <= measure_text_width(font, "首页") + 1.0e-3f,
    "截断后的文字不超过可用宽度"
  );
  require(ellipsize_text(font, "首页", 1000.0f) == "首页", "放得下的文字保持原样");
  require(ellipsize_text(font, "首页", 0.0f).empty(), "可用宽度为零时返回空文字");
}

/** 验证非整数缩放时字形与物理字号直接绘制的结果一致。 */
void test_scaled_text() {
  Font font = font::default_font();
  font.set_size(16);
  const auto blob = TextBlob::make("国", font);
  Surface scaled(64, 64);
  Surface native(64, 64);
  for (const bool stroke : { false, true }) {
    for (const float scale : { 1.25f, 1.5f, 2.f, 1.f }) {
      Paint paint;
      paint.set_color(colors::black);
      if (stroke) {
        paint.set_style(PaintStyle::Stroke);
        paint.set_stroke_width(2.f);
      }
      scaled.draw([&](Canvas *canvas) {
        canvas->scale(scale, scale);
        canvas->draw_text_blob(blob, 4.2f, 24.2f, paint);
      });
      scaled.readback();
      font.set_size(16 * scale);
      if (stroke) {
        paint.set_stroke_width(2.f * scale);
      }
      native.draw([&](Canvas *canvas) {
        canvas->draw_text_blob(TextBlob::make("国", font), 4 * scale, 24 * scale, paint);
      });
      native.readback();
      require(native.ink() > 0, "参考字形有可见像素");
      for (unsigned y = 0; y < 64; ++y) {
        for (unsigned x = 0; x < 64; ++x) {
          require(scaled.alpha(x, y) == native.alpha(x, y), "缩放字形按物理像素栅格化并对齐");
        }
      }
    }
  }
}

/** 验证同尺寸封面逐帧加入、滚动换位后仍使用各自的纹理。 */
void test_image_rows() {
  Surface surface(64, 256);
  std::array<ImagePtr, 8> images;
  for (unsigned i = 0; i < images.size(); ++i) {
    const std::array<std::uint8_t, 4> color { static_cast<std::uint8_t>(20 * i), 60, 90, 255 };
    std::vector<std::uint8_t> pixels(128 * 128 * 4);
    for (std::size_t j = 0; j < pixels.size(); j += 4) {
      std::ranges::copy(color, pixels.begin() + j);
    }
    images[i] = Image::from_rgba(128, 128, pixels, true);
  }
  for (unsigned frame = 0; frame < images.size(); ++frame) {
    surface.draw([&](Canvas *canvas) {
      for (unsigned row = 0; row <= frame; ++row) {
        const auto rect = Rect::make_xywh(0, 32.f * row, 32, 32);
        canvas->save();
        canvas->clip_rrect(RRect::make_rect_xy(rect, 6, 6));
        canvas->draw_image_rect(images[frame - row], rect);
        canvas->restore();
      }
    });
    surface.readback();
    for (unsigned row = 0; row <= frame; ++row) {
      require(
        ((surface.pixel(16, 32 * row + 16) >> 16) & 255) == 20 * (frame - row), "每行显示对应图片"
      );
    }
  }
}

/** 同帧混合不同尺寸的新纹理、重复引用和局部透明图层，确保扩容不会影响早先的命令。 */
void test_multi_upload() {
  Surface surface(128, 32);
  std::array<ImagePtr, 3> images;
  for (unsigned i = 0; i < images.size(); ++i) {
    const unsigned edge = 32u << (2 * i);
    std::vector<std::uint8_t> pixels(edge * edge * 4, 255);
    for (std::size_t j = 0; j < pixels.size(); j += 4) {
      pixels[j] = 20 + 80 * i;
    }
    images[i] = Image::from_rgba(edge, edge, pixels, true);
  }
  surface.draw([&](Canvas *canvas) {
    for (unsigned i = 0; i < 4; ++i) {
      const auto rect = Rect::make_xywh(32.f * i, 0, 32, 32);
      canvas->draw_image_rect(images[i % 3], rect);
      canvas->save_layer_alpha(rect, 0.5f);
      canvas->draw_image_rect(images[i % 3], rect);
      canvas->restore();
    }
  });
  surface.readback();
  for (unsigned i = 0; i < 4; ++i) {
    const auto red = static_cast<int>((surface.pixel(32 * i + 16, 16) >> 16) & 255);
    require(
      std::abs(red - (20 + 80 * static_cast<int>(i % 3))) <= 1, "同帧纹理和合成实例各自保留上传内容"
    );
  }
}

/** 圆角图片在小数坐标下仍要保留轮廓外侧的部分覆盖，圆弧也要覆盖擦过的像素。 */
void test_rounded_image_coverage() {
  Surface surface(64, 32);
  const std::array<std::uint8_t, 4> white { 255, 255, 255, 255 };
  const auto image = Image::from_rgba(1, 1, white, true);
  surface.draw([&](Canvas *canvas) {
    const auto draw_image = [&](const Rect &rect, const float radius) {
      canvas->save();
      canvas->clip_rrect(RRect::make_rect_xy(rect, radius, radius));
      canvas->draw_image_rect(image, rect);
      canvas->restore();
    };
    draw_image(Rect::make_xywh(3.75f, 3.75f, 24.5f, 24.5f), 12.25f);
    draw_image(Rect::make_xywh(36, 4, 24, 24), 6.0f);
  });
  surface.readback();
  for (const auto edge : { 3u, 28u }) {
    const auto alpha = surface.alpha(15, edge);
    require(alpha >= 58 && alpha <= 65, "圆形头像的上下边缘保留约四分之一像素的覆盖");
    require(surface.alpha(edge, 15) == alpha, "圆形头像的四边覆盖一致");
  }
  require(surface.alpha(15, 2) == 0 && surface.alpha(15, 4) == 255, "仅轮廓边缘部分透明");
  // 半径 6 的左上圆弧在局部像素 (2, 0) 内占约 3.18% 的面积。
  const auto corner = surface.alpha(38, 4);
  require(corner >= 6 && corner <= 10, "圆弧擦过像素角时仍有覆盖");
}

/** 在系统缩放下检查设计区域的留白、铺满裁剪和画布恢复。 */
void test_view_box() {
  Surface surface(96, 64);
  ui::components::ViewBox box;
  box.set_geometry(4, 4, 40, 24);
  box.set_design_size(12, 12);
  auto *content = new ui::components::Border(&box);
  content->set_background(colors::white);
  const auto draw = [&] {
    box.update_layout();
    surface.draw([&](Canvas *canvas) {
      canvas->scale(2, 2);
      box.render(canvas);
      canvas->draw_rect(Rect::make_xywh(0, 0, 2, 2), Paint {});
    });
    surface.readback();
  };
  draw();
  require(surface.alpha(20, 32) == 0 && surface.alpha(24, 32) == 255, "等比适应水平居中");
  require(surface.alpha(71, 32) == 255 && surface.alpha(72, 32) == 0, "设计区域右侧留白");
  box.set_stretch(ui::components::Stretch::UniformToFill);
  draw();
  require(surface.alpha(8, 8) == 255 && surface.alpha(87, 55) == 255, "等比铺满整个容器");
  require(surface.alpha(48, 7) == 0 && surface.alpha(48, 56) == 0, "裁剪上下溢出的内容");
  require(surface.alpha(1, 1) == 255, "后续绘制不受容器缩放和裁剪影响");
}

/** 头像加载后，白色图片边缘应直接与黑色外环混合，不应透出红色占位底。 */
void test_avatar_edge() {
  Surface surface(28, 28);
  ui::components::Avatar avatar(28, 2);
  avatar.set_geometry(0, 0, 28, 28);
  avatar.set_colors(colors::black, 0xFFFF0000, colors::white);
  const auto draw = [&] {
    avatar.update_layout();
    surface.draw([&](Canvas *canvas) {
      avatar.render(canvas);
    });
    surface.readback();
  };
  const std::array<std::uint8_t, 4> white { 255, 255, 255, 255 };
  avatar.set_image(Image::from_rgba(1, 1, white, true));
  draw();
  const auto edge = surface.pixel(6, 4);
  require(
    color_red(edge) == color_green(edge) && color_red(edge) > 0 && color_red(edge) < 255,
    "头像轮廓没有占位色残留"
  );
  avatar.set_image(nullptr);
  draw();
  require(surface.pixel(14, 14) == 0xFFFF0000, "清空头像后恢复占位底");
}

/** 外层矩形裁掉的边保持直线，未受影响的角仍保持圆角。 */
void test_clipped_round_clip() {
  Surface surface(40, 40);
  std::vector<std::uint8_t> pixels(20 * 20 * 4);
  for (std::size_t index = 0; index < pixels.size(); index += 4) {
    pixels[index] = 255;
    pixels[index + 3] = 255;
  }
  const auto image = Image::from_rgba(20, 20, pixels, true);
  surface.draw([&](Canvas *canvas) {
    canvas->clip_rect(Rect::make_xywh(0, 15, 40, 25));
    const auto rect = Rect::make_xywh(10, 10, 20, 20);
    canvas->clip_rrect(RRect::make_rect_xy(rect, 6, 6));
    canvas->draw_image_rect(image, rect);
  });
  surface.readback();
  require(surface.alpha(11, 15) == 255, "被裁掉的顶角不能按新切口圆角化");
  require(surface.alpha(20, 29) == 255, "底部中间仍绘制图片");
  require(surface.alpha(11, 29) == 0, "未受外层裁剪影响的底角仍保持圆角");

  surface.draw([&](Canvas *canvas) {
    canvas->clip_rect(Rect::make_xywh(15.75f, 0, 24, 40));
    const auto rect = Rect::make_xywh(10, 10, 20, 20);
    canvas->clip_rrect(RRect::make_rect_xy(rect, 6, 6));
    canvas->draw_image_rect(image, rect);
  });
  surface.readback();
  require(surface.alpha(15, 20) == 0, "抗锯齿不能越过外层矩形的硬切口");
  require(surface.alpha(16, 29) == 255 && surface.alpha(29, 29) == 0, "只保留右下圆角");
}

/** 新字形写入图集后，已上传的字形仍保持逐像素一致。 */
void test_glyph_updates() {
  Surface surface(128, 64);
  Font font = font::default_font();
  font.set_size(24);
  const auto fixed = TextBlob::make("A", font);
  Paint paint;
  std::vector<std::uint32_t> baseline;
  for (int frame = 0; frame < 8; ++frame) {
    font.set_size(21.f + frame);
    surface.draw([&](Canvas *canvas) {
      canvas->draw_text_blob(fixed, 4, 36, paint);
      canvas->draw_text_blob(TextBlob::make(std::to_string(frame), font), 68, 36, paint);
    });
    surface.readback();
    std::vector<std::uint32_t> pixels;
    for (unsigned y = 0; y < 64; ++y) {
      for (unsigned x = 0; x < 48; ++x) {
        pixels.push_back(surface.alpha(x, y));
      }
    }
    if (frame == 0) {
      baseline = pixels;
    }
    require(std::ranges::max(pixels) > 0 && pixels == baseline, "旧字形在增量上传后保持稳定");
  }
}

/** 线性渐变由 GPU 计算：水平色标、圆角裁剪与斜切仿射覆盖。 */
void test_linear_gradient() {
  const std::array<GradientStop, 2> stops {
    GradientStop { .position = 0.0f, .color = 0xffff0000u },
    GradientStop { .position = 1.0f, .color = 0xff0000ffu },
  };
  Surface horizontal(64, 32);
  horizontal.draw([&](Canvas *canvas) {
    canvas->draw_linear_gradient(Rect::make_wh(64, 32), 0.0f, 0.0f, 90.0f, stops);
  });
  horizontal.readback();
  const auto left = horizontal.pixel(1, 16);
  const auto middle = horizontal.pixel(32, 16);
  const auto right = horizontal.pixel(62, 16);
  require(color_red(left) > 220 && color_blue(left) < 40, "左端接近红色");
  require(color_blue(right) > 220 && color_red(right) < 40, "右端接近蓝色");
  require(
    color_red(middle) > 80 && color_red(middle) < 175 && color_blue(middle) > 80
      && color_blue(middle) < 175,
    "中间为红蓝混合"
  );

  Surface rounded(64, 32);
  rounded.draw([&](Canvas *canvas) {
    canvas->draw_linear_gradient(Rect::make_wh(64, 32), 12.0f, 12.0f, 90.0f, stops);
  });
  rounded.readback();
  require(rounded.alpha(0, 0) == 0 && rounded.alpha(63, 31) == 0, "圆角外裁掉");
  require(rounded.alpha(32, 16) == 255, "中心保持不透明");

  Surface skewed(64, 64);
  skewed.draw([&](Canvas *canvas) {
    canvas->translate(32, 32);
    Matrix shear {};
    shear.skew_x = 0.5f;
    canvas->concat(shear);
    canvas->translate(-32, -32);
    canvas->draw_linear_gradient(Rect::make_xywh(16, 16, 32, 32), 0.0f, 0.0f, 0.0f, stops);
  });
  skewed.readback();
  require(skewed.alpha(30, 20) == 255, "斜切后内部仍然覆盖");
  require(skewed.alpha(12, 20) == 255, "斜切后左中部仍在平行四边形内");
  require(skewed.alpha(56, 46) == 0, "平行四边形外的包围盒角落透明");
  require(skewed.alpha(8, 46) == 0, "斜切左下方外部透明");
}

/** 图片着色按预乘 Alpha 调制，供阴影遮罩复用。 */
void test_image_tint() {
  const std::vector<std::uint8_t> white(4 * 4 * 4, 255);
  const auto image = Image::from_rgba(4, 4, white, true);
  require(image != nullptr, "创建白色遮罩");
  Surface opaque(32, 32);
  opaque.draw([&](Canvas *canvas) {
    canvas->draw_image_rect(image, Rect::make_wh(32, 32), 0xffff0000u, 1.0f);
  });
  opaque.readback();
  const auto red = opaque.pixel(16, 16);
  require(color_red(red) > 250 && color_green(red) < 10 && color_blue(red) < 10, "着色为纯红");

  Surface translucent(32, 32);
  translucent.draw([&](Canvas *canvas) {
    canvas->draw_image_rect(image, Rect::make_wh(32, 32), 0x800000ffu, 1.0f);
  });
  translucent.readback();
  const auto blue = translucent.pixel(16, 16);
  require(color_alpha(blue) >= 120 && color_alpha(blue) <= 136, "半透明色调保留 Alpha 调制");
  require(color_blue(blue) > 110 && color_red(blue) < 10, "半透明蓝色预乘输出正确");
}

/** 用例入口。 */
using TestFn = void (*)(); // 测试函数

/** 单个测试用例。 */
struct TestCase {
  std::string_view id;  // 用例标识
  TestFn run = nullptr; // 用例入口
};

constexpr std::array kTestCases {
  TestCase { "jpeg_decode", test_jpeg_decode },
  TestCase { "mipmap_chain", test_mipmap_chain },
  TestCase { "image_rows", test_image_rows },
  TestCase { "rounded_image_coverage", test_rounded_image_coverage },
  TestCase { "avatar_edge", test_avatar_edge },
  TestCase { "view_box", test_view_box },
  TestCase { "clipped_round_clip", test_clipped_round_clip },
  TestCase { "multi_upload", test_multi_upload },
  TestCase { "glyph_updates", test_glyph_updates },
  TestCase { "scaled_text", test_scaled_text },
  TestCase { "image_mask", test_image_mask },
  TestCase { "shadow_slices", test_shadow_slices },
  TestCase { "style_group_opacity", test_style_group_opacity },
  TestCase { "cached_path", test_cached_path },
  TestCase { "path_fill_and_stroke", test_path_fill_and_stroke },
  TestCase { "rotate_and_oval", test_rotate_and_oval },
  TestCase { "stroked_text", test_stroked_text },
  TestCase { "blur_layer", test_blur_layer },
  TestCase { "blur_downscaled", test_blur_downscaled },
  TestCase { "stroke_edge_coverage", test_stroke_edge_coverage },
  TestCase { "blur_layer_sequence", test_blur_layer_sequence },
  TestCase { "alpha_layer", test_alpha_layer },
  TestCase { "texture_snapshot", test_texture_snapshot },
  TestCase { "root_fade", test_root_fade },
  TestCase { "layer_over_opaque_clear", test_layer_over_opaque_clear },
  TestCase { "quads_after_mesh", test_quads_after_mesh },
  TestCase { "nested_alpha_layer", test_nested_alpha_layer },
  TestCase { "svg_rendering", test_svg_rendering },
  TestCase { "svg_transform_cache", test_svg_transform_cache },
  TestCase { "font_metrics", test_font_metrics },
  TestCase { "linear_gradient", test_linear_gradient },
  TestCase { "image_tint", test_image_tint },
};

} // namespace

/**
 * 运行全部渲染器测试。
 * @return 全部通过时为 0，有用例失败为 1
 */
extern "C++" int main(const int argc, const char **argv) {
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
    if (i + 1 < argc && option == "--backend") {
      const std::string_view backend = argv[++i];
      if (backend == "dx11" || backend == "d3d11") {
        rhi::set_default_backend(rhi::BackendType::Direct3D11);
      } else if (backend == "vulkan" || backend == "vk") {
        rhi::set_default_backend(rhi::BackendType::Vulkan);
      }
    }
  }
  const rhi::RenderDevice *device = nullptr;
  try {
    device = &rhi::default_device();
  } catch (const std::exception &error) {
    std::println("无法创建渲染设备：{}", error.what());
    return 1;
  }
  const auto &dev = *device;
  const std::string_view backend_name =
    dev.backend_type() == rhi::BackendType::Direct3D11 ? "Direct3D11" : "Vulkan";
  std::println("渲染器测试后端：{} ({})", backend_name, dev.adapter_name());

  std::vector<TestCase> cases(kTestCases.begin(), kTestCases.end());

  std::size_t failed = 0;
  for (const auto &test : cases) {
    const auto start = std::chrono::steady_clock::now();
    try {
      test.run();
      const auto elapsed =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start);
      std::println("[通过] {} ({:.1f} ms)", test.id, elapsed.count());
    } catch (const std::exception &error) {
      ++failed;
      std::println("[失败] {}：{}", test.id, error.what());
    }
  }
  std::println(
    "渲染器测试：通过 {}，失败 {}，总计 {}", cases.size() - failed, failed, cases.size()
  );
  return failed == 0 ? 0 : 1;
}
