//
// Created by love-yuri on 2026/1/12.
//

export module yuri.skia.resource:font;

import yuri.log;
import yuri.skia.api;
import std;

using namespace skia;

export namespace skia::font {

/** 获取默认字体管理器，首次调用时构造。 */
sk_sp<SkFontMgr> load_default_mgr();

} // namespace skia::font

sk_sp<SkFontMgr> skia::font::load_default_mgr() {
#ifdef _WIN32
  static const auto default_font_mgr = SkFontMgr_New_DirectWrite();
#else
  static const auto default_font_mgr =
    SkFontMgr_New_FontConfig(nullptr, SkFontScanner_Make_FreeType());
#endif
  return default_font_mgr;
}

export namespace skia::font {

#ifdef _WIN32
constexpr auto default_font_path = R"(C:\Users\love-yuri\AppData\Local\Microsoft\Windows\Fonts\MapleMono-NF-CN-Medium.ttf)";
constexpr auto bold_font_path = R"(C:\Users\love-yuri\AppData\Local\Microsoft\Windows\Fonts\MapleMono-NF-CN-SemiBold.ttf)";
#else
constexpr auto default_font_path = "/usr/share/fonts/maple/MapleMonoNL-NF-CN-Medium.ttf";
constexpr auto bold_font_path = "/usr/share/fonts/maple/MapleMonoNL-NF-CN-SemiBold.ttf";
#endif

/**
 * 从文件中加载字体
 * @param path 字体文件路径
 * @return sk_sp<SkTypeface>
 */
sk_sp<SkTypeface> load_from_file(const std::string_view path) {
  auto typeface = load_default_mgr()->makeFromFile(path.data(), 0);
  if (!typeface) {
    yuri::error("typeface is null! 字体： {} 加载失败!", path);
    return nullptr;
  }
  return typeface;
}

} // namespace skia::font

static sk_sp<SkTypeface> typeface = font::load_from_file(font::default_font_path);
static sk_sp<SkTypeface> bold_typeface = font::load_from_file(font::bold_font_path);
export namespace skia::font {

SkFont default_font(typeface, 24);
SkFont bold_font(bold_typeface, 24);

}
