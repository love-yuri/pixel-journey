//
// FreeType2 与 Fontconfig（Linux）C 库模块屏障
//
module;
#include <ft2build.h>
#include FT_FREETYPE_H
#include FT_GLYPH_H
#include FT_STROKER_H
#if defined(__linux__) && !defined(__ANDROID__)
#include <fontconfig/fontconfig.h>
#endif
export module yuri.graphics.text:freetype;

import std;

export namespace yuri::graphics::ft {

using ::FT_Bitmap;
using ::FT_BitmapGlyph;
using ::FT_Error;
using ::FT_Face;
using ::FT_Glyph;
using ::FT_Glyph_Format;
using ::FT_GlyphSlot;
using ::FT_Library;
using ::FT_Long;
using ::FT_Pos;
using ::FT_Stroker;
using ::FT_UInt;
using ::FT_ULong;
using ::FT_Vector;

using ::FT_Done_Face;
using ::FT_Done_FreeType;
using ::FT_Done_Glyph;
using ::FT_Get_Char_Index;
using ::FT_Get_Glyph;
using ::FT_Glyph_StrokeBorder;
using ::FT_Glyph_To_Bitmap;
using ::FT_Init_FreeType;
using ::FT_Load_Glyph;
using ::FT_New_Face;
using ::FT_Render_Glyph;
using ::FT_Set_Pixel_Sizes;
using ::FT_Set_Transform;
using ::FT_Stroker_Done;
using ::FT_Stroker_New;
using ::FT_Stroker_Set;

constexpr std::int32_t kLoadDefault = FT_LOAD_DEFAULT;            // 默认加载标志（开启 hinting）
constexpr std::int32_t kLoadNoHinting = FT_LOAD_NO_HINTING;       // 关闭 hinting，使用线性度量
constexpr std::int32_t kLoadNoBitmap = FT_LOAD_NO_BITMAP;         // 只加载轮廓，不栅格化
constexpr std::int32_t kLoadRender = FT_LOAD_RENDER;              // 加载并直接栅格化
constexpr std::int32_t kLoadTargetNormal = FT_LOAD_TARGET_NORMAL; // 标准全网格拟合目标
constexpr auto kRenderModeNormal = FT_RENDER_MODE_NORMAL;         // 8 位灰度抗锯齿栅格化
constexpr FT_Glyph_Format kGlyphFormatOutline = FT_GLYPH_FORMAT_OUTLINE; // 矢量轮廓字形
constexpr auto kStrokerCapRound = FT_STROKER_LINECAP_ROUND;              // 描边器圆头端点
constexpr auto kStrokerJoinRound = FT_STROKER_LINEJOIN_ROUND;            // 描边器圆角拐角

/**
 * 查找系统默认可用字体路径（Linux 使用 Fontconfig，其他平台返回空串）。
 * @param prefer_bold 是否偏好粗体
 * @return 字体文件路径，未找到时返回空字符串
 */
[[nodiscard]] std::string find_system_font_path(bool prefer_bold = false);

} // namespace yuri::graphics::ft

namespace yuri::graphics::ft {

std::string find_system_font_path(const bool prefer_bold) {
#ifdef __ANDROID__
  const std::array<const char *, 5> bold_candidates = {
    "/system/fonts/NotoSansSC-Bold.otf",
    "/system/fonts/NotoSansCJK-Bold.ttc",
    "/system/fonts/NotoSansCJKsc-Bold.otf",
    "/system/fonts/NotoSansCJK-Regular.ttc",
    "/system/fonts/Roboto-Bold.ttf"
  };
  const std::array<const char *, 5> regular_candidates = {
    "/system/fonts/NotoSansSC-Regular.otf",
    "/system/fonts/NotoSansCJK-Regular.ttc",
    "/system/fonts/NotoSansCJKsc-Regular.otf",
    "/system/fonts/Roboto-Regular.ttf",
    "/system/fonts/NotoSansCJK-Regular.ttc"
  };
  for (const auto *const candidate : prefer_bold ? bold_candidates : regular_candidates) {
    if (std::filesystem::exists(candidate)) {
      return candidate;
    }
  }
  return {};
#elifdef __linux__
  FcConfig *const config = FcInitLoadConfigAndFonts();
  if (config == nullptr) {
    return {};
  }
  FcPattern *const pattern =
    FcNameParse(reinterpret_cast<const FcChar8 *>(prefer_bold ? "sans-serif:bold" : "sans-serif"));
  if (pattern == nullptr) {
    FcConfigDestroy(config);
    return {};
  }

  FcConfigSubstitute(config, pattern, FcMatchPattern);
  FcDefaultSubstitute(pattern);

  std::string result_path;
  FcResult match_result = FcResultNoMatch;
  if (FcPattern *const matched = FcFontMatch(config, pattern, &match_result); matched != nullptr) {
    FcChar8 *file = nullptr;
    if (FcPatternGetString(matched, FC_FILE, 0, &file) == FcResultMatch && file != nullptr) {
      result_path = reinterpret_cast<const char *>(file);
    }
    FcPatternDestroy(matched);
  }
  FcPatternDestroy(pattern);
  FcConfigDestroy(config);
  return result_path;
#elif defined(_WIN32)
  const std::array<const char *, 4> candidates =
    prefer_bold ?
      std::array<const char *, 4> { R"(C:\Windows\Fonts\msyhbd.ttc)",
                                    R"(C:\Windows\Fonts\segoeuib.ttf)",
                                    R"(C:\Windows\Fonts\arialbd.ttf)",
                                    R"(C:\Windows\Fonts\simhei.ttf)" } :
      std::array<const char *, 4> { R"(C:\Windows\Fonts\msyh.ttc)",
                                    R"(C:\Windows\Fonts\segoeui.ttf)",
                                    R"(C:\Windows\Fonts\arial.ttf)",
                                    R"(C:\Windows\Fonts\simhei.ttf)" };
  for (const auto *const candidate : candidates) {
    if (std::filesystem::exists(candidate)) {
      return candidate;
    }
  }
  return {};
#else
  static_cast<void>(prefer_bold);
  return {};
#endif
}

} // namespace yuri::graphics::ft
