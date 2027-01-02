//
// 栅格图像对象、PNG/JPEG 解码与 mipmap 链生成（基于 libpng、libjpeg-turbo 模块屏障）
//
module;
#include <cstddef>
#include <cstdio>
#include <jpeglib.h>
#include <png.h>
export module yuri.graphics.types:image;

import std;

export namespace yuri::graphics {

/** CPU 端持有的不可变栅格图像（预乘 Alpha RGBA8 及其 mipmap 链），由渲染后端按需上传为 GPU 纹理。
 */
class Image final {
public:
#ifdef __ANDROID__
  /** Probe 等待首帧确认，DrawAndProbe 复查时继续显示已经出画的内容。 */
  struct External {
    enum class Frame { Skip, Draw, Probe, DrawAndProbe };
    std::function<Frame(std::uint32_t, bool, std::array<float, 16> &)> acquire;
    std::function<void(bool)> sampled;
    std::function<void()> request_frame; // 异步检测未完成时请求下一帧
  };

  /**
   * 包装外部纹理，普通栅格接口只暴露透明占位像素。
   * @param source 由渲染线程调用的帧源
   */
  static std::shared_ptr<Image> from_external(External source) {
    auto image = std::shared_ptr<Image>(new Image(1, 1, std::vector<std::uint8_t>(4)));
    image->external_ = std::make_unique<External>(std::move(source));
    return image;
  }

  /** 获取可选的外部帧源。 */
  [[nodiscard]] const External *external() const noexcept {
    return external_.get();
  }
#endif
  /** 单个 mipmap 层级在像素缓冲中的位置与尺寸。 */
  struct Level {
    std::size_t offset = 0;   // 该层像素在缓冲中的字节偏移
    std::uint32_t width = 0;  // 该层宽度
    std::uint32_t height = 0; // 该层高度
  };

  /**
   * 从已编码的图片数据解码图像，按文件头识别 PNG 与 JPEG。
   * @param data 编码字节流
   * @return 解码成功返回图像对象，失败返回空指针
   */
  [[nodiscard]] static std::shared_ptr<Image> from_encoded(std::string_view data);

  /**
   * 直接从 RGBA8 像素缓冲构造图像。
   * @param width 图像宽度
   * @param height 图像高度
   * @param rgba RGBA8 像素数据
   * @param premultiplied 输入是否已经预乘 Alpha
   * @return 构造好的图像对象，参数无效时返回空指针
   */
  [[nodiscard]] static std::shared_ptr<Image>
  from_rgba(int width, int height, std::span<const std::uint8_t> rgba, bool premultiplied = true);

  /** 接管预乘 RGBA 缓冲。原尺寸使用的截图和遮罩只需一个纹理层级。 */
  [[nodiscard]] static std::shared_ptr<Image> from_premultiplied_rgba(
    int width,
    int height,
    std::vector<std::uint8_t> &&pixels,
    bool mipmaps = false
  );

  /** 图像唯一标识。 */
  [[nodiscard]] inline std::uint64_t id() const noexcept {
    return id_;
  }

  /** 图像宽度（像素）。 */
  [[nodiscard]] int width() const noexcept {
    return width_;
  }

  /** 图像高度（像素）。 */
  [[nodiscard]] int height() const noexcept {
    return height_;
  }

  /** mipmap 层数，最小为 1（仅原始层）。 */
  [[nodiscard]] std::uint32_t level_count() const noexcept {
    return static_cast<std::uint32_t>(levels_.size());
  }

  /**
   * 获取指定 mipmap 层级的像素。
   * @param index 层级，越界时取最后一层
   * @param width 输出该层宽度，可为空
   * @param height 输出该层高度，可为空
   * @return 该层紧密排列的预乘 Alpha RGBA8 像素
   */
  [[nodiscard]] std::span<const std::uint8_t> level(
    std::uint32_t index,
    std::uint32_t *width = nullptr,
    std::uint32_t *height = nullptr
  ) const noexcept {
    const auto &entry = levels_[std::min<std::size_t>(index, levels_.size() - 1)];
    if (width != nullptr) {
      *width = entry.width;
    }
    if (height != nullptr) {
      *height = entry.height;
    }
    return std::span<const std::uint8_t>(
      pixels_.data() + entry.offset, static_cast<std::size_t>(entry.width) * entry.height * 4u
    );
  }

  /** 原始分辨率的预乘 Alpha RGBA8 像素只读视图。 */
  [[nodiscard]] std::span<const std::uint8_t> pixels() const noexcept {
    return level(0);
  }

  /**
   * 把原始分辨率的一层编码为 PNG。像素按直通 Alpha 写出，半透明处的预乘信息不保留。
   * @return PNG 字节流，编码失败时为空
   */
  [[nodiscard]] std::vector<std::uint8_t> encode_png() const;

  /**
   * 把原始分辨率的一层保存为 PNG，覆盖已存在的文件。
   * @param path 目标文件的 UTF-8 路径，父目录须已存在
   * @return 是否写入成功
   */
  [[nodiscard]] bool save_png(std::string_view path) const;

private:
#ifdef __ANDROID__
  std::unique_ptr<External> external_;
#endif
  Image(
    std::uint32_t width,
    std::uint32_t height,
    std::vector<std::uint8_t> pixels,
    bool mipmaps = true
  );

  std::uint64_t id_ = 0;             // 图像唯一标识
  int width_ = 0;                    // 图像宽度
  int height_ = 0;                   // 图像高度
  std::vector<Level> levels_;        // 各 mipmap 层级
  std::vector<std::uint8_t> pixels_; // 全部层级的预乘 Alpha RGBA8 像素
};

using ImagePtr = std::shared_ptr<Image>; // 图像共享指针别名

} // namespace yuri::graphics

namespace yuri::graphics {

/** 分配单调递增的图像唯一标识，供 GPU 纹理缓存索引。 */
std::uint64_t next_image_id() noexcept {
  static std::atomic<std::uint64_t> counter { 1 };
  return counter.fetch_add(1, std::memory_order_relaxed);
}

/**
 * 将直通 Alpha 的 RGBA 缓冲原地转换为预乘 Alpha。
 * @param rgba 像素缓冲
 * @param pixel_count 像素数量
 */
void premultiply_rgba(std::uint8_t *const rgba, const std::size_t pixel_count) noexcept {
  for (std::size_t i = 0; i < pixel_count; ++i) {
    std::uint8_t *px = rgba + i * 4;
    const unsigned a = px[3];
    if (a == 255u) {
      continue;
    }
    if (a == 0u) {
      px[0] = 0;
      px[1] = 0;
      px[2] = 0;
      continue;
    }
    px[0] = static_cast<std::uint8_t>((static_cast<unsigned>(px[0]) * a + 127u) / 255u);
    px[1] = static_cast<std::uint8_t>((static_cast<unsigned>(px[1]) * a + 127u) / 255u);
    px[2] = static_cast<std::uint8_t>((static_cast<unsigned>(px[2]) * a + 127u) / 255u);
  }
}

/**
 * 在缓冲末尾逐层追加 mipmap：每层由上一层 2x2 盒式平均得到，直到 1x1。
 * @param pixels 第 0 层在前的预乘 RGBA 像素缓冲，新层级追加到末尾
 * @param width 第 0 层宽度
 * @param height 第 0 层高度
 * @return 各层描述，下标即层级
 */
std::vector<Image::Level> build_mipmaps(
  std::vector<std::uint8_t> &pixels,
  const std::uint32_t width,
  const std::uint32_t height
) {
  // 提前算出精确容量，避免不断扩容并长期保留多余的像素空间。
  std::size_t bytes = pixels.size();
  for (auto w = width, h = height; w > 1u || h > 1u;) {
    w = std::max(1u, w / 2u);
    h = std::max(1u, h / 2u);
    bytes += static_cast<std::size_t>(w) * h * 4u;
  }
  pixels.reserve(bytes);
  std::vector<Image::Level> levels;
  levels.push_back(Image::Level { .offset = 0, .width = width, .height = height });
  std::uint32_t w = width;
  std::uint32_t h = height;
  while (w > 1u || h > 1u) {
    const auto next_w = std::max(1u, w / 2u);
    const auto next_h = std::max(1u, h / 2u);
    const auto &upper = levels.back();
    const Image::Level level {
      .offset = pixels.size(),
      .width = next_w,
      .height = next_h,
    };
    pixels.resize(pixels.size() + static_cast<std::size_t>(next_w) * next_h * 4u);
    // 扩容可能重新分配缓冲，源指针必须在扩容之后取
    const std::uint8_t *src = pixels.data() + upper.offset;
    std::uint8_t *dst = pixels.data() + level.offset;
    for (std::uint32_t y = 0; y < next_h; ++y) {
      const std::uint32_t y0 = std::min(y * 2u, h - 1u);
      const std::uint32_t y1 = std::min(y * 2u + 1u, h - 1u);
      for (std::uint32_t x = 0; x < next_w; ++x) {
        const std::uint32_t x0 = std::min(x * 2u, w - 1u);
        const std::uint32_t x1 = std::min(x * 2u + 1u, w - 1u);
        const std::uint8_t *p00 = src + (static_cast<std::size_t>(y0) * w + x0) * 4u;
        const std::uint8_t *p01 = src + (static_cast<std::size_t>(y0) * w + x1) * 4u;
        const std::uint8_t *p10 = src + (static_cast<std::size_t>(y1) * w + x0) * 4u;
        const std::uint8_t *p11 = src + (static_cast<std::size_t>(y1) * w + x1) * 4u;
        std::uint8_t *out = dst + (static_cast<std::size_t>(y) * next_w + x) * 4u;
        for (int c = 0; c < 4; ++c) {
          out[c] = static_cast<std::uint8_t>(
            (static_cast<unsigned>(p00[c]) + p01[c] + p10[c] + p11[c] + 2u) / 4u
          );
        }
      }
    }
    levels.push_back(level);
    w = next_w;
    h = next_h;
  }
  return levels;
}

/**
 * 把预乘 Alpha 的像素原地还原为直通 Alpha，供 PNG 编码使用。
 * @param rgba 像素缓冲
 * @param pixel_count 像素数量
 */
void unpremultiply_rgba(std::uint8_t *const rgba, const std::size_t pixel_count) noexcept {
  for (std::size_t i = 0; i < pixel_count; ++i) {
    std::uint8_t *px = rgba + i * 4;
    const unsigned a = px[3];
    if (a == 255u || a == 0u) {
      continue;
    }
    for (int c = 0; c < 3; ++c) {
      px[c] = static_cast<std::uint8_t>(
        std::min(255u, (static_cast<unsigned>(px[c]) * 255u + a / 2u) / a)
      );
    }
  }
}

/** 内存输出目标，供 libpng 自定义写回调使用。 */
struct PngMemorySink {
  std::vector<std::uint8_t> *bytes = nullptr; // 编码结果追加到的字节流
};

/** libpng 把编码数据追加到内存块的回调函数。 */
void png_write_to_memory(png_structp png_ptr, png_bytep input, const png_size_t count) {
  auto *const sink = static_cast<PngMemorySink *>(png_get_io_ptr(png_ptr));
  if (sink == nullptr || sink->bytes == nullptr) {
    png_error(png_ptr, "PNG 输出流未设置");
  }
  const auto *const first = reinterpret_cast<const std::uint8_t *>(input);
  sink->bytes->insert(sink->bytes->end(), first, first + count);
}

/** libpng 的刷新回调；内存流没有需要刷出的缓冲。 */
void png_flush_memory(png_structp) {
}

/** 内存读取状态，供 libpng 自定义读回调使用。 */
struct PngMemoryStream {
  const std::uint8_t *data = nullptr; // 输入字节起始地址
  std::size_t size = 0;               // 输入总字节数
  std::size_t offset = 0;             // 当前读取偏移
};

/** libpng 从内存块读取数据的回调函数。 */
void png_read_from_memory(png_structp png_ptr, png_bytep out, const png_size_t count) {
  auto *const stream = static_cast<PngMemoryStream *>(png_get_io_ptr(png_ptr));
  if (stream == nullptr || stream->offset + count > stream->size) {
    png_error(png_ptr, "PNG 内存流读取越界");
  }
  std::memcpy(out, stream->data + stream->offset, count);
  stream->offset += count;
}

/** libjpeg 的错误处理状态，把致命错误转换为跳转而不是终止进程。 */
struct JpegErrorManager {
  jpeg_error_mgr pub {}; // libjpeg 标准错误管理器，必须位于首位
  jmp_buf escape {};     // 致命错误的跳转点
};

/** libjpeg 致命错误回调，跳回解码入口。 */
void jpeg_error_exit(j_common_ptr info) {
  auto *const manager = reinterpret_cast<JpegErrorManager *>(info->err);
  longjmp(manager->escape, 1);
}

/**
 * 从内存中的 JPEG 数据解码出不透明 RGBA8 像素。
 * @param bytes 编码字节起始地址
 * @param size 编码字节数
 * @param width 输出图像宽度
 * @param height 输出图像高度
 * @return RGBA8 像素，失败时为空
 */
std::vector<std::uint8_t> decode_jpeg(
  const std::uint8_t *bytes,
  const std::size_t size,
  std::uint32_t &width,
  std::uint32_t &height
) {
  std::vector<std::uint8_t> pixels;
  width = 0;
  height = 0;

  jpeg_decompress_struct info {};
  JpegErrorManager error {};
  info.err = jpeg_std_error(&error.pub);
  error.pub.error_exit = jpeg_error_exit;
  if (setjmp(error.escape) != 0) {
    jpeg_destroy_decompress(&info);
    return {};
  }

  jpeg_create_decompress(&info);
  jpeg_mem_src(&info, const_cast<unsigned char *>(bytes), static_cast<unsigned long>(size));
  jpeg_read_header(&info, TRUE);
  info.out_color_space = JCS_RGB;
  jpeg_start_decompress(&info);

  width = info.output_width;
  height = info.output_height;
  if (width == 0u || height == 0u) {
    jpeg_destroy_decompress(&info);
    return {};
  }
  pixels.resize(static_cast<std::size_t>(width) * height * 4u);
  const auto row_bytes = static_cast<std::size_t>(width) * 3u;
  JSAMPARRAY row = (*info.mem->alloc_sarray)(
    reinterpret_cast<j_common_ptr>(&info), JPOOL_IMAGE, static_cast<JDIMENSION>(row_bytes), 1
  );

  while (info.output_scanline < info.output_height) {
    if (jpeg_read_scanlines(&info, row, 1) == 0) {
      break;
    }
    std::uint8_t *out =
      pixels.data() + static_cast<std::size_t>(info.output_scanline - 1) * width * 4u;
    for (std::size_t x = 0; x < width; ++x) {
      out[x * 4u] = row[0][x * 3u];
      out[x * 4u + 1u] = row[0][x * 3u + 1u];
      out[x * 4u + 2u] = row[0][x * 3u + 2u];
      out[x * 4u + 3u] = 255u;
    }
  }
  jpeg_finish_decompress(&info);
  jpeg_destroy_decompress(&info);
  return pixels;
}

} // namespace yuri::graphics

namespace yuri::graphics {

Image::Image(
  const std::uint32_t width,
  const std::uint32_t height,
  std::vector<std::uint8_t> pixels,
  const bool mipmaps
) :
  id_(next_image_id()), width_(static_cast<int>(width)), height_(static_cast<int>(height)),
  pixels_(std::move(pixels)) {
  if (mipmaps) {
    levels_ = build_mipmaps(pixels_, width, height);
  } else {
    levels_.push_back(Level { .offset = 0, .width = width, .height = height });
  }
}

std::shared_ptr<Image> Image::from_premultiplied_rgba(
  const int width,
  const int height,
  std::vector<std::uint8_t> &&pixels,
  const bool mipmaps
) {
  if (width <= 0 || height <= 0 || pixels.size() != static_cast<std::size_t>(width) * height * 4u) {
    return {};
  }
  return std::shared_ptr<Image>(new Image(
    static_cast<std::uint32_t>(width),
    static_cast<std::uint32_t>(height),
    std::move(pixels),
    mipmaps
  ));
}

std::shared_ptr<Image> Image::from_rgba(
  const int width,
  const int height,
  const std::span<const std::uint8_t> rgba,
  const bool premultiplied
) {
  if (width <= 0 || height <= 0) {
    return nullptr;
  }
  const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
  if (rgba.size() < count * 4u) {
    return nullptr;
  }
  std::vector<std::uint8_t> buffer(
    rgba.begin(), rgba.begin() + static_cast<std::ptrdiff_t>(count * 4u)
  );
  if (!premultiplied) {
    premultiply_rgba(buffer.data(), count);
  }
  return std::shared_ptr<Image>(new Image(
    static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), std::move(buffer)
  ));
}

std::shared_ptr<Image> Image::from_encoded(const std::string_view data) {
  if (data.size() < 8) {
    return nullptr;
  }
  const auto *const bytes = reinterpret_cast<const std::uint8_t *>(data.data());

  if (png_sig_cmp(bytes, 0, 8) == 0) {
    png_structp png = png_create_read_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
    if (png == nullptr) {
      return nullptr;
    }
    png_infop info = png_create_info_struct(png);
    if (info == nullptr) {
      png_destroy_read_struct(&png, nullptr, nullptr);
      return nullptr;
    }

    std::vector<std::uint8_t> pixels;
    std::vector<png_bytep> row_ptrs;

    if (setjmp(png_jmpbuf(png)) != 0) {
      png_destroy_read_struct(&png, &info, nullptr);
      return nullptr;
    }

    PngMemoryStream stream { .data = bytes, .size = data.size(), .offset = 0 };
    png_set_read_fn(png, &stream, png_read_from_memory);
    png_read_info(png, info);

    int width = static_cast<int>(png_get_image_width(png, info));
    int height = static_cast<int>(png_get_image_height(png, info));
    const auto color_type = png_get_color_type(png, info);
    const auto bit_depth = png_get_bit_depth(png, info);

    if (width <= 0 || height <= 0) {
      png_destroy_read_struct(&png, &info, nullptr);
      return nullptr;
    }

    if (bit_depth == 16) {
      png_set_strip_16(png);
    }
    if (color_type == PNG_COLOR_TYPE_PALETTE) {
      png_set_palette_to_rgb(png);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY && bit_depth < 8) {
      png_set_expand_gray_1_2_4_to_8(png);
    }
    if (png_get_valid(png, info, PNG_INFO_tRNS) != 0) {
      png_set_tRNS_to_alpha(png);
    }
    if (
      color_type == PNG_COLOR_TYPE_RGB || color_type == PNG_COLOR_TYPE_GRAY
      || color_type == PNG_COLOR_TYPE_PALETTE
    ) {
      png_set_filler(png, 0xFF, PNG_FILLER_AFTER);
    }
    if (color_type == PNG_COLOR_TYPE_GRAY || color_type == PNG_COLOR_TYPE_GRAY_ALPHA) {
      png_set_gray_to_rgb(png);
    }

    png_read_update_info(png, info);

    const auto stride = static_cast<std::size_t>(width) * 4u;
    pixels.resize(stride * static_cast<std::size_t>(height));
    row_ptrs.resize(static_cast<std::size_t>(height));
    for (int y = 0; y < height; ++y) {
      row_ptrs[static_cast<std::size_t>(y)] = pixels.data() + static_cast<std::size_t>(y) * stride;
    }

    png_read_image(png, row_ptrs.data());
    png_read_end(png, nullptr);
    png_destroy_read_struct(&png, &info, nullptr);

    premultiply_rgba(
      pixels.data(), static_cast<std::size_t>(width) * static_cast<std::size_t>(height)
    );
    return std::shared_ptr<Image>(new Image(
      static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height), std::move(pixels)
    ));
  }

  if (bytes[0] == 0xFFu && bytes[1] == 0xD8u && bytes[2] == 0xFFu) {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    auto pixels = decode_jpeg(bytes, data.size(), width, height);
    if (pixels.empty()) {
      return nullptr;
    }
    return std::shared_ptr<Image>(new Image(width, height, std::move(pixels)));
  }

  return nullptr;
}

std::vector<std::uint8_t> Image::encode_png() const {
  if (width_ <= 0 || height_ <= 0) {
    return {};
  }
  const auto count = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_);
  const auto width = static_cast<png_uint_32>(width_);
  const auto height = static_cast<png_uint_32>(height_);

  // 局部变量都声明在 setjmp 之前：libpng 出错时 longjmp 回这里，不能跳过带析构的初始化。
  std::vector<std::uint8_t> bytes;
  std::vector<std::uint8_t> straight;
  std::vector<png_bytep> row_ptrs(static_cast<std::size_t>(height_));
  PngMemorySink sink { .bytes = &bytes };
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  if (png == nullptr) {
    return {};
  }
  png_infop info = png_create_info_struct(png);
  if (info == nullptr) {
    png_destroy_write_struct(&png, nullptr);
    return {};
  }
  if (setjmp(png_jmpbuf(png)) != 0) {
    png_destroy_write_struct(&png, &info);
    return {};
  }

  // PNG 存直通 Alpha；画面全不透明时直接引用原像素，避免整帧复制。
  const std::uint8_t *source = pixels_.data();
  bool opaque = true;
  for (std::size_t i = 3; i < count * 4u && opaque; i += 4) {
    opaque = source[i] == 255u;
  }
  if (!opaque) {
    straight.assign(source, source + count * 4u);
    unpremultiply_rgba(straight.data(), count);
    source = straight.data();
  }
  const auto stride = static_cast<std::size_t>(width_) * 4u;
  for (int y = 0; y < height_; ++y) {
    row_ptrs[static_cast<std::size_t>(y)] =
      const_cast<png_bytep>(source + static_cast<std::size_t>(y) * stride);
  }

  png_set_write_fn(png, &sink, png_write_to_memory, png_flush_memory);
  png_set_IHDR(
    png,
    info,
    width,
    height,
    8,
    PNG_COLOR_TYPE_RGBA,
    PNG_INTERLACE_NONE,
    PNG_COMPRESSION_TYPE_DEFAULT,
    PNG_FILTER_TYPE_DEFAULT
  );
  png_write_info(png, info);
  png_write_image(png, row_ptrs.data());
  png_write_end(png, nullptr);
  png_destroy_write_struct(&png, &info);
  return bytes;
}

bool Image::save_png(const std::string_view path) const {
  const auto bytes = encode_png();
  if (bytes.empty()) {
    return false;
  }
  // 路径按 UTF-8 解释；Windows 的窄字符构造会改用本地代码页，中文目录会打开失败。
  const std::filesystem::path target(
    std::u8string_view(reinterpret_cast<const char8_t *>(path.data()), path.size())
  );
  std::ofstream file(target, std::ios::binary | std::ios::trunc);
  if (!file) {
    return false;
  }
  file.write(
    reinterpret_cast<const char *>(bytes.data()), static_cast<std::streamsize>(bytes.size())
  );
  return static_cast<bool>(file);
}

} // namespace yuri::graphics
