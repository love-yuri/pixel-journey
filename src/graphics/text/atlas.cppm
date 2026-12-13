//
// R8 单通道字形图集：行架装箱、脏行带追踪与高命中字形缓存
//

export module yuri.graphics.text:atlas;

import std;

export namespace yuri::graphics {

/** 单个缓存字形的图集坐标与排版度量。 */
struct GlyphEntry {
  float u0 = 0.0f;         // 图集左上 U
  float v0 = 0.0f;         // 图集左上 V
  float u1 = 0.0f;         // 图集右下 U
  float v1 = 0.0f;         // 图集右下 V
  float advance_x = 0.0f;  // 水平步进宽度（像素）
  float bearing_x = 0.0f;  // 水平左偏移（像素）
  float bearing_y = 0.0f;  // 基线向上的顶部偏移（像素）
  float width = 0.0f;      // 位图宽度（像素）
  float height = 0.0f;     // 位图高度（像素）
  std::uint32_t epoch = 0; // 写入时的图集纪元，重置后会递增
  bool has_bitmap = false; // 是否包含非空位图像素
};

/** 待上传到 GPU 图集纹理的脏行带范围。 */
struct AtlasDirtyBand {
  std::uint32_t y = 0;      // 起始行
  std::uint32_t height = 0; // 脏行高度
};

/**
 * 2048x2048 R8 字形图集（行架装箱 + 增量脏行带上传）。
 * 像素格式与 Vulkan R8_UNORM 及 DX11 DXGI_FORMAT_R8_UNORM 一一对应。
 */
class GlyphAtlas final {
public:
  static constexpr std::uint32_t kAtlasWidth = 2048;  // 图集宽度（像素）
  static constexpr std::uint32_t kAtlasHeight = 2048; // 图集高度（像素）
  static constexpr std::uint32_t kPadding = 1;        // 字形间保护边距，防止采样渗色

  /** 初始化图集阴影缓冲与保护白像素。 */
  GlyphAtlas();

  /** 获取图集宽度。 */
  [[nodiscard]] std::uint32_t width() const noexcept {
    return kAtlasWidth;
  }

  /** 获取图集高度。 */
  [[nodiscard]] std::uint32_t height() const noexcept {
    return kAtlasHeight;
  }

  /** 获取当前图集纪元（清空重建时递增，供 TextBlob 快速校验缓存）。 */
  [[nodiscard]] inline std::uint32_t epoch() const noexcept {
    return epoch_;
  }

  /** 获取完整 CPU 阴影像素缓冲（R8，每像素 1 字节）。 */
  [[nodiscard]] std::span<const std::uint8_t> pixels() const noexcept {
    return pixels_;
  }

  /**
   * 构造字形缓存键，把所有影响栅格化结果的参数压进 64 位。
   * @param typeface_id 字体面唯一 ID，取低 12 位
   * @param pixel_size 像素字号，取低 12 位
   * @param codepoint Unicode 码点，取低 21 位
   * @param stroke 描边宽度，单位为 1/4 像素，0 表示仅填充
   * @param phase 水平亚像素相位，单位为 1/4 像素
   * @param hinted 是否启用 hinting
   * @return 64 位压缩键
   */
  [[nodiscard]] static constexpr std::uint64_t make_key(
    const std::uint32_t typeface_id,
    const std::uint16_t pixel_size,
    const std::uint32_t codepoint,
    const std::uint8_t stroke = 0,
    const std::uint8_t phase = 0,
    const bool hinted = true
  ) noexcept {
    return (static_cast<std::uint64_t>(typeface_id & 0xFFFu) << 52u)
           | (static_cast<std::uint64_t>(pixel_size & 0xFFFu) << 40u)
           | (static_cast<std::uint64_t>(stroke) << 32u)
           | (static_cast<std::uint64_t>(phase & 0x7u) << 29u)
           | (static_cast<std::uint64_t>(hinted ? 1u : 0u) << 28u)
           | static_cast<std::uint64_t>(codepoint & 0x1FFFFFu);
  }

  /**
   * 查询已缓存的字形条目。
   * @param key 64 位字形键
   * @return 命中返回指针，未命中返回空指针
   */
  [[nodiscard]] const GlyphEntry *find(std::uint64_t key) const noexcept;

  /**
   * 将一个栅格化后的字形写入图集并缓存。
   * @param key 64 位字形键
   * @param bitmap 源灰度位图（可为空，表示空格等不可见字符）
   * @param pitch 源位图行跨度（字节）
   * @param bmp_width 位图宽度
   * @param bmp_height 位图高度
   * @param advance_x 水平步进
   * @param bearing_x 水平偏移
   * @param bearing_y 垂直基线偏移
   * @return 新插入的字形条目引用
   */
  const GlyphEntry &insert(
    std::uint64_t key,
    const std::uint8_t *bitmap,
    std::uint32_t pitch,
    std::uint32_t bmp_width,
    std::uint32_t bmp_height,
    float advance_x,
    float bearing_x,
    float bearing_y
  );

  /** 图集是否有未上传至 GPU 的脏像素区域。 */
  [[nodiscard]] bool has_dirty_region() const noexcept {
    return dirty_max_y_ > dirty_min_y_;
  }

  /**
   * 取出并清除待上传的脏行带范围。
   * @return 脏行带，无脏区域时返回空
   */
  [[nodiscard]] std::optional<AtlasDirtyBand> take_dirty_band() noexcept;

  /** 标记整张图集需要重新上传（例如 GPU 设备重建后）。 */
  void mark_all_dirty() noexcept;

private:
  /** 清空图集并递增纪元，空间不足时触发。 */
  void reset_atlas();

  /** 标记指定行范围已更新。 */
  void mark_dirty_rows(std::uint32_t y_begin, std::uint32_t y_end) noexcept;

  std::vector<std::uint8_t> pixels_;                  // R8 阴影像素内存
  std::unordered_map<std::uint64_t, GlyphEntry> map_; // 字形键到条目的哈希表
  std::uint32_t cursor_x_ = kPadding;                 // 当前行架的 X 游标
  std::uint32_t cursor_y_ = kPadding;                 // 当前行架的 Y 起点
  std::uint32_t shelf_height_ = 0;                    // 当前行架最大高度
  std::uint32_t dirty_min_y_ = 0;                     // 脏行带上界
  std::uint32_t dirty_max_y_ = 0;                     // 脏行带下界（开区间）
  std::uint32_t epoch_ = 1;                           // 图集纪元版本号
};

/** 获取全局字形图集实例。 */
[[nodiscard]] inline GlyphAtlas &global_glyph_atlas();

} // namespace yuri::graphics

namespace yuri::graphics {

GlyphAtlas::GlyphAtlas() : pixels_(static_cast<std::size_t>(kAtlasWidth) * kAtlasHeight, 0u) {
  map_.reserve(4096);
  // 预留左上角 2x2 全白像素供纯色采样回退使用
  pixels_[0] = 255u;
  pixels_[1] = 255u;
  pixels_[kAtlasWidth] = 255u;
  pixels_[kAtlasWidth + 1] = 255u;
  cursor_x_ = 4;
  cursor_y_ = 1;
  shelf_height_ = 4;
  mark_dirty_rows(0, kAtlasHeight);
}

const GlyphEntry *GlyphAtlas::find(const std::uint64_t key) const noexcept {
  const auto it = map_.find(key);
  return it != map_.end() ? &it->second : nullptr;
}

const GlyphEntry &GlyphAtlas::insert(
  const std::uint64_t key,
  const std::uint8_t *const bitmap,
  const std::uint32_t pitch,
  const std::uint32_t bmp_width,
  const std::uint32_t bmp_height,
  const float advance_x,
  const float bearing_x,
  const float bearing_y
) {
  GlyphEntry entry {
    .advance_x = advance_x,
    .bearing_x = bearing_x,
    .bearing_y = bearing_y,
    .width = static_cast<float>(bmp_width),
    .height = static_cast<float>(bmp_height),
    .epoch = epoch_,
    .has_bitmap = bitmap != nullptr && bmp_width > 0 && bmp_height > 0,
  };

  if (entry.has_bitmap) {
    // 当前行架放不下则换行
    if (cursor_x_ + bmp_width + kPadding > kAtlasWidth) {
      cursor_x_ = kPadding;
      cursor_y_ += shelf_height_ + kPadding;
      shelf_height_ = 0;
    }
    // 整张图集放不下则重置图集并递增纪元
    if (cursor_y_ + bmp_height + kPadding > kAtlasHeight) {
      reset_atlas();
      entry.epoch = epoch_;
    }

    const std::uint32_t dst_x = cursor_x_;
    const std::uint32_t dst_y = cursor_y_;
    for (std::uint32_t row = 0; row < bmp_height; ++row) {
      std::memcpy(
        pixels_.data() + static_cast<std::size_t>(dst_y + row) * kAtlasWidth + dst_x,
        bitmap + static_cast<std::size_t>(row) * pitch,
        bmp_width
      );
    }

    cursor_x_ += bmp_width + kPadding;
    shelf_height_ = std::max(shelf_height_, bmp_height);
    mark_dirty_rows(dst_y, dst_y + bmp_height);

    constexpr float kInvW = 1.0f / static_cast<float>(kAtlasWidth);
    constexpr float kInvH = 1.0f / static_cast<float>(kAtlasHeight);
    entry.u0 = static_cast<float>(dst_x) * kInvW;
    entry.v0 = static_cast<float>(dst_y) * kInvH;
    entry.u1 = static_cast<float>(dst_x + bmp_width) * kInvW;
    entry.v1 = static_cast<float>(dst_y + bmp_height) * kInvH;
  }

  auto [it, _] = map_.insert_or_assign(key, entry);
  return it->second;
}

std::optional<AtlasDirtyBand> GlyphAtlas::take_dirty_band() noexcept {
  if (dirty_max_y_ <= dirty_min_y_) {
    return std::nullopt;
  }
  const AtlasDirtyBand band { .y = dirty_min_y_, .height = dirty_max_y_ - dirty_min_y_ };
  dirty_min_y_ = 0;
  dirty_max_y_ = 0;
  return band;
}

void GlyphAtlas::mark_all_dirty() noexcept {
  dirty_min_y_ = 0;
  dirty_max_y_ = kAtlasHeight;
}

void GlyphAtlas::reset_atlas() {
  std::ranges::fill(pixels_, std::uint8_t { 0 });
  pixels_[0] = 255u;
  pixels_[1] = 255u;
  pixels_[kAtlasWidth] = 255u;
  pixels_[kAtlasWidth + 1] = 255u;
  map_.clear();
  cursor_x_ = 4;
  cursor_y_ = 1;
  shelf_height_ = 4;
  ++epoch_;
  mark_dirty_rows(0, kAtlasHeight);
}

void GlyphAtlas::mark_dirty_rows(const std::uint32_t y_begin, const std::uint32_t y_end) noexcept {
  if (dirty_max_y_ <= dirty_min_y_) {
    dirty_min_y_ = y_begin;
    dirty_max_y_ = y_end;
  } else {
    dirty_min_y_ = std::min(dirty_min_y_, y_begin);
    dirty_max_y_ = std::max(dirty_max_y_, y_end);
  }
}

inline GlyphAtlas &global_glyph_atlas() {
  static GlyphAtlas atlas;
  return atlas;
}

} // namespace yuri::graphics
