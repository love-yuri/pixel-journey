//
// FreeType 字体面、Font 度量与预烘焙 TextBlob
//

export module yuri.graphics.text:font;

import :freetype;
import :atlas;
import yuri.graphics.types;
import yuri.log;
import std;

namespace yuri::graphics {

/** FreeType 全局库生命周期守卫。 */
class FreeTypeLibrary final {
public:
  FreeTypeLibrary() {
    if (ft::FT_Init_FreeType(&lib_) != 0) {
      throw std::runtime_error("初始化 FreeType2 失败");
    }
  }

  ~FreeTypeLibrary() {
    if (lib_ != nullptr) {
      ft::FT_Done_FreeType(lib_);
    }
  }

  FreeTypeLibrary(const FreeTypeLibrary &) = delete;
  FreeTypeLibrary &operator=(const FreeTypeLibrary &) = delete;

  [[nodiscard]] ft::FT_Library handle() const noexcept {
    return lib_;
  }

private:
  ft::FT_Library lib_ = nullptr; // FreeType 库句柄
};

/** 获取全局唯一 FreeType 库实例。 */
FreeTypeLibrary &freetype_library() {
  static FreeTypeLibrary library;
  return library;
}

/** 分配字体面唯一 ID。 */
std::uint32_t next_typeface_id() noexcept {
  static std::atomic<std::uint32_t> counter { 1 };
  return counter.fetch_add(1, std::memory_order_relaxed);
}

/** 从 UTF-8 字符串解码下一个 Unicode 码点并推进索引。 */
std::uint32_t decode_utf8_next(const std::string_view text, std::size_t &index) noexcept {
  const auto b0 = static_cast<unsigned char>(text[index]);
  if (b0 < 0x80u) {
    ++index;
    return b0;
  }
  if ((b0 & 0xE0u) == 0xC0u && index + 1 < text.size()) {
    const auto b1 = static_cast<unsigned char>(text[index + 1]);
    index += 2;
    return ((static_cast<std::uint32_t>(b0 & 0x1Fu) << 6u) | (b1 & 0x3Fu));
  }
  if ((b0 & 0xF0u) == 0xE0u && index + 2 < text.size()) {
    const auto b1 = static_cast<unsigned char>(text[index + 1]);
    const auto b2 = static_cast<unsigned char>(text[index + 2]);
    index += 3;
    return (
      (static_cast<std::uint32_t>(b0 & 0x0Fu) << 12u)
      | (static_cast<std::uint32_t>(b1 & 0x3Fu) << 6u) | (b2 & 0x3Fu)
    );
  }
  if ((b0 & 0xF8u) == 0xF0u && index + 3 < text.size()) {
    const auto b1 = static_cast<unsigned char>(text[index + 1]);
    const auto b2 = static_cast<unsigned char>(text[index + 2]);
    const auto b3 = static_cast<unsigned char>(text[index + 3]);
    index += 4;
    return (
      (static_cast<std::uint32_t>(b0 & 0x07u) << 18u)
      | (static_cast<std::uint32_t>(b1 & 0x3Fu) << 12u)
      | (static_cast<std::uint32_t>(b2 & 0x3Fu) << 6u) | (b3 & 0x3Fu)
    );
  }
  ++index;
  return 0xFFFDu;
}

/** 把 UTF-8 文本解码为码点列表。 */
std::vector<std::uint32_t> decode_utf8(const std::string_view text) {
  std::vector<std::uint32_t> codepoints;
  codepoints.reserve(text.size());
  std::size_t index = 0;
  while (index < text.size()) {
    codepoints.push_back(decode_utf8_next(text, index));
  }
  return codepoints;
}

} // namespace yuri::graphics

export namespace yuri::graphics {

/** 字形请求：码点与全部影响栅格化结果的参数。 */
struct GlyphRequest {
  std::uint16_t pixel_size = 16; // 像素字号
  std::uint32_t codepoint = 0;   // Unicode 码点
  std::uint8_t stroke = 0;       // 描边宽度，单位为 1/4 像素，0 表示仅填充
  std::uint8_t phase = 0;        // 水平亚像素相位，单位为 1/4 像素
  bool hinted = true;            // 是否启用 hinting
};

/** 字体行度量，ascent 与 descent 均为正值。 */
struct FontMetrics {
  float ascent = 0.0f;  // 基线到行顶部的距离
  float descent = 0.0f; // 基线到行底部的距离
  float leading = 0.0f; // 行间额外间距
  float height = 0.0f;  // 推荐行高，等于 ascent + descent + leading
};

class TextBlob; // 预烘焙文本块，需要直接请求描边字形

/** 字体文件对应的 FreeType 字体面封装。 */
class Typeface final {
public:
  /**
   * 从磁盘路径加载字体文件。
   * @param path 字体文件路径
   * @return 成功返回字体面指针，失败返回空指针
   */
  [[nodiscard]] static std::shared_ptr<Typeface> load_from_file(std::string_view path);

  /** 释放 FreeType 字体面资源。 */
  ~Typeface();

  Typeface(const Typeface &) = delete;
  Typeface &operator=(const Typeface &) = delete;

  /** 字体面唯一 ID。 */
  [[nodiscard]] std::uint32_t id() const noexcept {
    return id_;
  }

  /**
   * 获取指定字号下的行度量。
   * @param pixel_size 像素字号
   * @param hinted 是否按 hinting 后的取整度量计算，否则返回线性度量
   * @return 行度量
   */
  [[nodiscard]] FontMetrics line_metrics(std::uint16_t pixel_size, bool hinted = true);

  /**
   * 查询或按需栅格化一个字形并缓存至全局字形图集。
   * @param request 字形请求
   * @return 图集字形条目引用
   */
  [[nodiscard]] const GlyphEntry &glyph(const GlyphRequest &request);

private:
  explicit Typeface(ft::FT_Face face) noexcept;

  /** 切换当前 FreeType 字号缓存，仅在字号改变时调用 FT_Set_Pixel_Sizes。 */
  void ensure_pixel_size(std::uint16_t pixel_size);

  friend class TextBlob; // 文本块直接调用描边字形接口

  /** 以线性度量重新计算当前字号的行度量。 */
  void refresh_linear_metrics();

  /** 只加载字形轮廓，返回是否成功。 */
  [[nodiscard]] bool load_outline(std::uint16_t pixel_size, std::uint32_t codepoint, bool hinted);

  /** 栅格化一个带描边的字形并把位图写入图集。 */
  const GlyphEntry &stroke_glyph(const GlyphRequest &request, float advance_x);

  ft::FT_Face face_ = nullptr;     // FreeType 字体面句柄
  std::uint32_t id_ = 0;           // 字体面唯一 ID
  std::uint16_t current_size_ = 0; // 当前激活的像素字号
  FontMetrics hinted_metrics_ {};  // 当前字号按 hinting 取整的行度量
  FontMetrics linear_metrics_ {};  // 当前字号的线性行度量
};

using TypefacePtr = std::shared_ptr<Typeface>; // 字体面共享指针别名

/** 轻量级字体配置（字体面、字号与渲染开关）。 */
class Font {
public:
  Font() = default;

  /**
   * 由字体面和字号构造字体对象。
   * @param typeface 字体面
   * @param size 像素字号
   */
  Font(TypefacePtr typeface, float size) noexcept : typeface_(std::move(typeface)), size_(size) {
  }

  /** 获取当前像素字号。 */
  [[nodiscard]] float size() const noexcept {
    return size_;
  }

  /** 设置像素字号。 */
  void set_size(const float size) noexcept {
    size_ = std::max(1.0f, size);
  }

  /** 获取量化后的整数字号（供 FreeType 与图集键使用）。 */
  [[nodiscard]] std::uint16_t pixel_size() const noexcept {
    return static_cast<std::uint16_t>(std::clamp(std::lround(size_), 1l, 4095l));
  }

  /** 获取字符间距（逻辑像素）。 */
  [[nodiscard]] float letter_spacing() const noexcept {
    return letter_spacing_;
  }

  /** 设置字符间距（逻辑像素）。 */
  void set_letter_spacing(const float spacing) noexcept {
    letter_spacing_ = spacing;
  }

  /** 获取字体面指针。 */
  [[nodiscard]] const TypefacePtr &typeface() const noexcept {
    return typeface_;
  }

  /** 替换字体面。 */
  void set_typeface(TypefacePtr typeface) noexcept {
    typeface_ = std::move(typeface);
  }

  /** 是否启用 hinting。 */
  [[nodiscard]] bool hinted() const noexcept {
    return hinted_;
  }

  /**
   * 设置是否启用 hinting，关闭后使用线性度量和无 hinting 的字形。
   * @param enabled 是否启用
   */
  void set_hinting(const bool enabled) noexcept {
    hinted_ = enabled;
  }

  /** 是否启用水平亚像素定位（字形按 1/4 像素相位缓存）。 */
  [[nodiscard]] inline bool subpixel() const noexcept {
    return subpixel_;
  }

  /**
   * 设置是否启用水平亚像素定位。
   * @param enabled 是否启用
   */
  void set_subpixel(const bool enabled) noexcept {
    subpixel_ = enabled;
  }

  /** 获取当前字号的行度量。 */
  [[nodiscard]] FontMetrics metrics() const;

  /** 获取当前字号的推荐行距（像素）。 */
  [[nodiscard]] float spacing() const;

  /**
   * 测量 UTF-8 单行文本的水平步进和基线相对可见边界。
   * @param text UTF-8 文本
   * @param out_bounds 可选输出可见墨水边界（相对基线原点，top 通常为负值）
   * @return 水平总步进宽度（像素）
   */
  [[nodiscard]] float measure_text(std::string_view text, Rect *out_bounds = nullptr) const;

private:
  TypefacePtr typeface_;        // 底层字体面
  float size_ = 14.0f;          // 字号（像素）
  float letter_spacing_ = 0.0f; // 字符间距（逻辑像素）
  bool hinted_ = true;          // 是否启用 hinting
  bool subpixel_ = false;       // 是否启用水平亚像素定位
};

/** 预排版好的单个字形图元（直接包含图集 UV，绘制时零查表）。 */
struct PositionedGlyph {
  float x = 0.0f;  // 相对文本基线原点的左边界偏移
  float y = 0.0f;  // 相对文本基线原点的上边界偏移
  float w = 0.0f;  // 位图宽度
  float h = 0.0f;  // 位图高度
  float u0 = 0.0f; // 图集左上 U
  float v0 = 0.0f; // 图集左上 V
  float u1 = 0.0f; // 图集右下 U
  float v1 = 0.0f; // 图集右下 V
};

/** 预烘焙单行字形缓存，绘制时跳过 UTF-8 解码与字形查表。 */
class TextBlob final {
public:
  /**
   * 从 UTF-8 文本与字体构建预烘焙 TextBlob。
   * @param text UTF-8 文本
   * @param font 字体配置
   * @return 构建完成的 TextBlob，文本为空或字体无效时返回空指针
   */
  [[nodiscard]] static std::shared_ptr<TextBlob> make(std::string_view text, const Font &font);

  /** 若图集被清空重建，按原始文本与字体重新烘焙 UV。 */
  void ensure_fresh() const;

  /**
   * 按目标像素密度获取填充字形。
   * @param phase 水平亚像素相位，单位为 1/4 像素
   * @param scale 每个逻辑像素对应的物理像素数
   * @return 相对物理基线的字形序列
   */
  [[nodiscard]] const std::vector<PositionedGlyph> &
  glyphs(int phase = 0, float scale = 1.f) const noexcept;

  /**
   * 获取描边字形序列，描边沿字形轮廓居中展开。
   * @param stroke_width 描边总宽度（逻辑像素）
   * @param phase 水平亚像素相位，单位为 1/4 像素
   * @param scale 每个逻辑像素对应的物理像素数
   * @return 相对物理基线的描边字形序列
   */
  [[nodiscard]] const std::vector<PositionedGlyph> &
  stroked_glyphs(float stroke_width, int phase = 0, float scale = 1.f) const noexcept;

  /** 获取文本总步进宽度。 */
  [[nodiscard]] float advance() const noexcept {
    return advance_;
  }

  /** 获取烘焙时的图集纪元版本号。 */
  [[nodiscard]] std::uint32_t atlas_epoch() const noexcept {
    return atlas_epoch_;
  }

  /** 获取烘焙使用的字体。 */
  [[nodiscard]] inline const Font &font() const noexcept {
    return font_;
  }

private:
  TextBlob(std::string text, Font font);

  /**
   * 按物理字号栅格化字形，保持逻辑排版的步进。
   * @param stroke 描边宽度，单位为 1/4 物理像素
   * @param phase 水平亚像素相位
   * @param out 输出字形序列
   * @param scale 目标像素密度
   * @return 物理像素步进宽度
   */
  [[nodiscard]] float bake(
    std::uint8_t stroke,
    std::uint8_t phase,
    std::vector<PositionedGlyph> &out,
    float scale = 1.f
  ) const;

  std::vector<std::uint32_t> codepoints_;       // 解码后的码点序列
  std::string text_;                            // 原始 UTF-8 文本
  Font font_;                                   // 字体配置
  mutable std::vector<PositionedGlyph> plain_;  // 填充字形缓存
  mutable std::vector<PositionedGlyph> stroke_; // 描边字形缓存
  mutable float plain_scale_ = 1.f;             // 填充字形缓存的像素密度
  mutable float stroke_scale_ = 1.f;            // 描边字形缓存的像素密度
  mutable std::uint8_t plain_phase_ = 255;      // 填充字形缓存的亚像素相位
  mutable std::uint8_t stroke_width_ = 255;     // 描边字形缓存的描边宽度
  mutable std::uint8_t stroke_phase_ = 255;     // 描边字形缓存的亚像素相位
  mutable float advance_ = 0.0f;                // 总水平步进
  mutable std::uint32_t atlas_epoch_ = 0;       // 烘焙时的图集纪元
};

using TextBlobPtr = std::shared_ptr<TextBlob>; // 文本块共享指针别名

/** 字体资源入口（默认字体与粗体字体，按需延迟加载）。 */
namespace font {

#ifdef _WIN32
constexpr std::string_view kDefaultFontPath =
  R"(C:\Users\love-yuri\AppData\Local\Microsoft\Windows\Fonts\MapleMono-NF-CN-Medium.ttf)";
constexpr std::string_view kBoldFontPath =
  R"(C:\Users\love-yuri\AppData\Local\Microsoft\Windows\Fonts\MapleMono-NF-CN-SemiBold.ttf)";
#elifdef __ANDROID__
constexpr std::string_view kDefaultFontPath = "/system/fonts/NotoSansSC-Regular.otf";
constexpr std::string_view kBoldFontPath = "/system/fonts/NotoSansSC-Bold.otf";
#else
constexpr std::string_view kDefaultFontPath = "/usr/share/fonts/maple/MapleMonoNL-NF-CN-Medium.ttf";
constexpr std::string_view kBoldFontPath = "/usr/share/fonts/maple/MapleMonoNL-NF-CN-SemiBold.ttf";
#endif

/** 从文件加载字体面，失败时尝试系统字体回退。 */
[[nodiscard]] TypefacePtr load_from_file(std::string_view path, bool prefer_bold_fallback = false);

/** 获取全局默认界面字体（24px）。 */
[[nodiscard]] const Font &default_font();

/** 获取全局粗体界面字体（24px）。 */
[[nodiscard]] const Font &bold_font();

} // namespace font

} // namespace yuri::graphics

namespace yuri::graphics {

Typeface::Typeface(const ft::FT_Face face) noexcept : face_(face), id_(next_typeface_id()) {
}

Typeface::~Typeface() {
  if (face_ != nullptr) {
    ft::FT_Done_Face(face_);
    face_ = nullptr;
  }
}

std::shared_ptr<Typeface> Typeface::load_from_file(const std::string_view path) {
  if (path.empty()) {
    return nullptr;
  }
  const std::string owned(path);
  ft::FT_Face face = nullptr;
  if (ft::FT_New_Face(freetype_library().handle(), owned.c_str(), 0, &face) != 0) {
    return nullptr;
  }
  return std::shared_ptr<Typeface>(new Typeface(face));
}

void Typeface::ensure_pixel_size(const std::uint16_t pixel_size) {
  if (current_size_ == pixel_size) {
    return;
  }
  current_size_ = pixel_size;
  ft::FT_Set_Pixel_Sizes(face_, 0, pixel_size);
  refresh_linear_metrics();
}

void Typeface::refresh_linear_metrics() {
  const auto &metrics = face_->size->metrics;
  const auto scale = [&](const std::int64_t design) {
    // x_scale 为 16.16 定点，先把字体单位换算成 26.6 再折算为像素
    return static_cast<float>((design * metrics.x_scale + 0x8000) >> 16) / 64.0f;
  };
  const float ascender = scale(face_->ascender);
  const float descender = scale(-face_->descender);
  const float line_gap = scale(face_->height - face_->ascender + face_->descender);

  hinted_metrics_.ascent = static_cast<float>(metrics.ascender) / 64.0f;
  hinted_metrics_.descent = static_cast<float>(-metrics.descender) / 64.0f;
  // 三个值各自取整，行高可能比上升与下降之和小 1 像素，此时行间距取 0
  hinted_metrics_.leading = std::max(
    0.0f,
    static_cast<float>(metrics.height) / 64.0f - hinted_metrics_.ascent - hinted_metrics_.descent
  );
  hinted_metrics_.height =
    hinted_metrics_.ascent + hinted_metrics_.descent + hinted_metrics_.leading;
  if (hinted_metrics_.height <= 0.0f) {
    hinted_metrics_.height = static_cast<float>(current_size_) * 1.2f;
    hinted_metrics_.leading =
      hinted_metrics_.height - hinted_metrics_.ascent - hinted_metrics_.descent;
  }

  linear_metrics_.ascent = ascender;
  linear_metrics_.descent = descender;
  linear_metrics_.leading = std::max(0.0f, line_gap);
  linear_metrics_.height = ascender + descender + linear_metrics_.leading;
  if (linear_metrics_.descent < 0.0f) {
    linear_metrics_.descent = 0.0f;
  }
  if (linear_metrics_.ascent <= 0.0f) {
    linear_metrics_.ascent = linear_metrics_.height;
  }
  if (linear_metrics_.height <= 0.0f) {
    linear_metrics_.height = static_cast<float>(current_size_) * 1.2f;
    linear_metrics_.leading = linear_metrics_.height - ascender - descender;
  }
}

FontMetrics Typeface::line_metrics(const std::uint16_t pixel_size, const bool hinted) {
  ensure_pixel_size(pixel_size);
  return hinted ? hinted_metrics_ : linear_metrics_;
}

bool Typeface::load_outline(
  const std::uint16_t pixel_size,
  const std::uint32_t codepoint,
  const bool hinted
) {
  ensure_pixel_size(pixel_size);
  // 清除上一次描边或亚像素相位遗留的平移
  ft::FT_Vector reset {};
  ft::FT_Set_Transform(face_, nullptr, &reset);
  const auto index = ft::FT_Get_Char_Index(face_, codepoint);
  const auto flags = (hinted ? ft::kLoadDefault : ft::kLoadNoHinting) | ft::kLoadNoBitmap;
  return ft::FT_Load_Glyph(face_, index, flags) == 0
         && face_->glyph->format == ft::kGlyphFormatOutline;
}

const GlyphEntry &Typeface::stroke_glyph(const GlyphRequest &request, const float advance_x) {
  auto &atlas = global_glyph_atlas();
  const auto key = GlyphAtlas::make_key(
    id_, request.pixel_size, request.codepoint, request.stroke, 0, request.hinted
  );
  const auto empty = [&]() -> const GlyphEntry & {
    return atlas.insert(key, nullptr, 0, 0, 0, advance_x, 0.0f, 0.0f);
  };
  if (!load_outline(request.pixel_size, request.codepoint, request.hinted)) {
    return empty();
  }

  ft::FT_Glyph glyph = nullptr;
  if (ft::FT_Get_Glyph(face_->glyph, &glyph) != 0 || glyph == nullptr) {
    return empty();
  }
  ft::FT_Stroker stroker = nullptr;
  bool ok = ft::FT_Stroker_New(freetype_library().handle(), &stroker) == 0 && stroker != nullptr;
  if (ok) {
    // 半径为线宽的一半，线宽以 1/4 像素为单位，换算为 26.6 定点
    ft::FT_Stroker_Set(
      stroker,
      static_cast<ft::FT_Pos>(request.stroke) * 8,
      ft::kStrokerCapRound,
      ft::kStrokerJoinRound,
      4 << 16
    );
    ok = ft::FT_Glyph_StrokeBorder(&glyph, stroker, 0, 1) == 0;
    ft::FT_Stroker_Done(stroker);
  }
  if (ok) {
    ok = ft::FT_Glyph_To_Bitmap(&glyph, ft::kRenderModeNormal, nullptr, 1) == 0 && glyph != nullptr;
  }
  if (!ok) {
    ft::FT_Done_Glyph(glyph);
    return empty();
  }

  const auto *const bitmap_glyph = reinterpret_cast<ft::FT_BitmapGlyph>(glyph);
  const ft::FT_Bitmap &bitmap = bitmap_glyph->bitmap;
  const auto pitch = static_cast<std::uint32_t>(bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch);
  const GlyphEntry &entry = atlas.insert(
    key,
    bitmap.buffer,
    pitch,
    bitmap.width,
    bitmap.rows,
    advance_x,
    static_cast<float>(bitmap_glyph->left),
    static_cast<float>(bitmap_glyph->top)
  );
  ft::FT_Done_Glyph(glyph);
  return entry;
}

const GlyphEntry &Typeface::glyph(const GlyphRequest &request) {
  auto &atlas = global_glyph_atlas();
  const auto key = GlyphAtlas::make_key(
    id_, request.pixel_size, request.codepoint, request.stroke, request.phase, request.hinted
  );
  if (const auto *const cached = atlas.find(key); cached != nullptr) {
    return *cached;
  }

  ensure_pixel_size(request.pixel_size);
  // 亚像素相位通过 26.6 定点的平移交给 FreeType
  ft::FT_Vector delta { .x = static_cast<ft::FT_Pos>(request.phase & 0x7u) * 16, .y = 0 };
  ft::FT_Set_Transform(face_, nullptr, &delta);
  const auto index = ft::FT_Get_Char_Index(face_, request.codepoint);
  const auto flags = (request.hinted ? ft::kLoadDefault : ft::kLoadNoHinting) | ft::kLoadRender
                     | ft::kLoadTargetNormal;
  if (ft::FT_Load_Glyph(face_, index, flags) != 0) {
    return atlas.insert(
      key, nullptr, 0, 0, 0, static_cast<float>(request.pixel_size) * 0.5f, 0.0f, 0.0f
    );
  }

  const ft::FT_GlyphSlot slot = face_->glyph;
  const ft::FT_Bitmap &bitmap = slot->bitmap;
  // 关闭 hinting 后推进量取线性值，保留小数部分
  const float advance_x = request.hinted ? static_cast<float>(slot->advance.x) / 64.0f :
                                           static_cast<float>(slot->linearHoriAdvance) / 65536.0f;
  const auto pitch = static_cast<std::uint32_t>(bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch);

  return atlas.insert(
    key,
    bitmap.buffer,
    pitch,
    bitmap.width,
    bitmap.rows,
    advance_x,
    static_cast<float>(slot->bitmap_left),
    static_cast<float>(slot->bitmap_top)
  );
}

FontMetrics Font::metrics() const {
  if (!typeface_) {
    return FontMetrics {
      .ascent = size_ * 0.8f, .descent = size_ * 0.2f, .leading = 0.0f, .height = size_
    };
  }
  return typeface_->line_metrics(pixel_size(), hinted_);
}

float Font::spacing() const {
  return metrics().height;
}

float Font::measure_text(const std::string_view text, Rect *const out_bounds) const {
  if (!typeface_ || text.empty()) {
    if (out_bounds != nullptr) {
      *out_bounds = Rect::make_empty();
    }
    return 0.0f;
  }

  const auto px = pixel_size();
  float pen_x = 0.0f;
  float min_x = std::numeric_limits<float>::max();
  float min_y = std::numeric_limits<float>::max();
  float max_x = std::numeric_limits<float>::lowest();
  float max_y = std::numeric_limits<float>::lowest();
  bool has_ink = false;

  GlyphRequest request { .pixel_size = px, .hinted = hinted_ };
  std::size_t idx = 0;
  while (idx < text.size()) {
    request.codepoint = decode_utf8_next(text, idx);
    const auto &g = typeface_->glyph(request);
    if (g.has_bitmap) {
      const float gx0 = pen_x + g.bearing_x;
      const float gy0 = -g.bearing_y;
      const float gx1 = gx0 + g.width;
      const float gy1 = gy0 + g.height;
      min_x = std::min(min_x, gx0);
      min_y = std::min(min_y, gy0);
      max_x = std::max(max_x, gx1);
      max_y = std::max(max_y, gy1);
      has_ink = true;
    }
    pen_x += g.advance_x + letter_spacing_;
  }

  if (out_bounds != nullptr) {
    if (has_ink) {
      *out_bounds = Rect::make_ltrb(min_x, min_y, max_x, max_y);
    } else {
      const FontMetrics metrics = typeface_->line_metrics(px, hinted_);
      *out_bounds = Rect::make_ltrb(0.0f, -metrics.ascent, pen_x, metrics.descent);
    }
  }
  return pen_x;
}

TextBlob::TextBlob(std::string text, Font font) :
  codepoints_(decode_utf8(text)), text_(std::move(text)), font_(std::move(font)) {
  atlas_epoch_ = global_glyph_atlas().epoch();
  advance_ = bake(0, 0, plain_);
  plain_phase_ = 0;
}

std::shared_ptr<TextBlob> TextBlob::make(const std::string_view text, const Font &font) {
  if (text.empty() || !font.typeface()) {
    return nullptr;
  }
  return std::shared_ptr<TextBlob>(new TextBlob(std::string(text), font));
}

float TextBlob::bake(
  const std::uint8_t stroke,
  const std::uint8_t phase,
  std::vector<PositionedGlyph> &out,
  const float scale
) const {
  out.clear();
  const auto &face = font_.typeface();
  if (!face || codepoints_.empty()) {
    return 0.0f;
  }
  const bool subpixel = font_.subpixel();
  const auto logical_size = font_.pixel_size();
  const auto pixel_size =
    static_cast<std::uint16_t>(std::clamp(std::round(font_.size() * scale), 1.f, 4095.f));
  GlyphRequest request {
    .pixel_size = pixel_size,
    .codepoint = 0,
    .stroke = stroke,
    .phase = 0,
    .hinted = font_.hinted(),
  };
  float pen = phase * 0.25f;
  out.reserve(codepoints_.size());
  for (const auto codepoint : codepoints_) {
    request.codepoint = codepoint;
    request.phase = 0;
    float base = pen;
    // 填充字形按 1/4 像素相位取不同位图，位图放在整数像素位置
    if (subpixel && stroke == 0) {
      base = std::floor(pen);
      request.phase = static_cast<std::uint8_t>(std::lround((pen - base) * 4.0f)) & 0x7u;
    } else {
      base = std::round(pen);
    }
    const GlyphEntry &entry = stroke > 0 ? face->stroke_glyph(request, 0.0f) : face->glyph(request);
    if (entry.has_bitmap) {
      out.push_back(
        PositionedGlyph {
          .x = base + entry.bearing_x,
          .y = -entry.bearing_y,
          .w = entry.width,
          .h = entry.height,
          .u0 = entry.u0,
          .v0 = entry.v0,
          .u1 = entry.u1,
          .v1 = entry.v1 }
      );
    }
    // 物理字号的 hinting 会逐字累积宽度误差，沿用测量时的逻辑步进，保持省略与对齐位置。
    if (stroke == 0 && scale == 1.f) {
      pen += entry.advance_x;
    } else {
      const GlyphRequest logical {
        .pixel_size = logical_size, .codepoint = codepoint, .hinted = request.hinted
      };
      pen += face->glyph(logical).advance_x * scale;
    }
    pen += font_.letter_spacing() * scale;
  }
  return pen;
}

void TextBlob::ensure_fresh() const {
  if (atlas_epoch_ != global_glyph_atlas().epoch()) {
    atlas_epoch_ = global_glyph_atlas().epoch();
    advance_ = bake(0, 0, plain_);
    plain_phase_ = 0;
    plain_scale_ = 1.f;
    stroke_width_ = 255;
    stroke_phase_ = 255;
  }
}

inline const std::vector<PositionedGlyph> &
TextBlob::glyphs(const int phase, const float scale) const noexcept {
  const auto quantized = static_cast<std::uint8_t>(phase) & 0x7u;
  if (quantized != plain_phase_ || scale != plain_scale_) {
    void(bake(0, quantized, plain_, scale));
    plain_phase_ = quantized;
    plain_scale_ = scale;
  }
  return plain_;
}

inline const std::vector<PositionedGlyph> &TextBlob::stroked_glyphs(
  const float stroke_width,
  const int phase,
  const float scale
) const noexcept {
  const auto quantized =
    static_cast<std::uint8_t>(std::clamp(std::lround(stroke_width * scale * 4.0f), 1l, 255l));
  const auto quantized_phase = static_cast<std::uint8_t>(phase) & 0x7u;
  if (quantized != stroke_width_ || quantized_phase != stroke_phase_ || scale != stroke_scale_) {
    void(bake(quantized, quantized_phase, stroke_, scale));
    stroke_scale_ = scale;
    stroke_width_ = quantized;
    stroke_phase_ = quantized_phase;
  }
  return stroke_;
}

namespace font {

TypefacePtr load_from_file(const std::string_view path, const bool prefer_bold_fallback) {
  if (auto face = Typeface::load_from_file(path)) {
    return face;
  }
  yuri::warn("字体 {} 加载失败，尝试回退系统字体", path);
  const auto fallback = ft::find_system_font_path(prefer_bold_fallback);
  if (!fallback.empty()) {
    if (auto face = Typeface::load_from_file(fallback)) {
      return face;
    }
  }
  yuri::error("未找到任何可用字体");
  return nullptr;
}

const Font &default_font() {
  static const Font kDefault(load_from_file(kDefaultFontPath, false), 24.0f);
  return kDefault;
}

const Font &bold_font() {
  static const Font kBold(load_from_file(kBoldFontPath, true), 24.0f);
  return kBold;
}

} // namespace font

} // namespace yuri::graphics
