export module yuri.ui.theme;

import std;
import yuri.core;
import yuri.graphics.types;
import yuri.ui.layout.core;

using namespace yuri::graphics;
using namespace yuri::ui::layout;

export namespace yuri::ui::theme {

constexpr Color kPage = 0x68ffffff;           // 浅色主题页面半透明底色
constexpr Color kCard = 0xbaffffff;           // 浅色主题资料卡底色
constexpr Color kInset = 0xbfedf1f7;          // 浅色主题内嵌信息底色
constexpr Color kTitle = 0xff141a24;          // 浅色主题标题和主要文字
constexpr Color kBody = 0xff536175;           // 浅色主题正文文字
constexpr Color kMuted = 0xff536175;          // 浅色主题辅助文字
constexpr Color kAccent = 0xffc52a55;         // 浅色主题主操作颜色
constexpr Color kAccentHover = 0xffae2148;    // 浅色主题主操作悬停颜色
constexpr Color kAccentPressed = 0xff96203e;  // 浅色主题主操作按下颜色
constexpr Color kAccentFg = 0xffffffff;       // 浅色主题主操作前景颜色
constexpr Color kSurface = 0xaaffffff;        // 浅色主题次操作表面颜色
constexpr Color kSurfaceHover = 0xeeffffff;   // 浅色主题次操作表面悬停颜色
constexpr Color kSurfacePressed = 0xffe0e7ef; // 浅色主题次操作表面按下颜色
constexpr Color kSurfaceSolid = 0xffffffff;   // 浅色主题实心底色
constexpr Color kTrack = 0xffd6deea;          // 浅色主题进度轨道颜色
constexpr Color kAvatarRing = 0xffe0e7f0;     // 浅色主题头像外环颜色
constexpr Color kAvatarSurface = 0xffeaf0f7;  // 浅色主题头像占位底色
constexpr Color kBorder = 0xffd9e1eb;         // 浅色主题边框颜色
constexpr Color kDisabledBg = 0xffe6eaf0;     // 浅色主题禁用背景颜色
constexpr Color kDisabledFg = 0xff536175;     // 浅色主题禁用前景颜色
constexpr Color kSuccess = 0xff2f9e6e;        // 浅色主题成功颜色
constexpr Color kWarning = 0xffd08a1e;        // 浅色主题警告颜色
constexpr Color kDanger = 0xffd6455d;         // 浅色主题危险颜色
constexpr Color kChartLine = 0xff2f9ecc;      // 浅色主题图表曲线颜色
constexpr Color kChartFill = 0x1a2f9ecc;      // 浅色主题图表填充颜色
constexpr Color kChartGrid = 0x143a526e;      // 浅色主题图表网格颜色
constexpr Color kChartReference = 0x66d08a1e; // 浅色主题图表参考线颜色

/** 主题颜色令牌，界面颜色只从这里取值。 */
struct ColorTokens {
  Color page = kPage;                      // 页面半透明底色
  Color card = kCard;                      // 资料卡底色
  Color inset = kInset;                    // 内嵌信息底色
  Color text_title = kTitle;               // 标题和主要文字
  Color text_body = kBody;                 // 正文文字
  Color text_muted = kMuted;               // 辅助文字
  Color accent = kAccent;                  // 主操作颜色
  Color accent_hover = kAccentHover;       // 主操作悬停颜色
  Color accent_pressed = kAccentPressed;   // 主操作按下颜色
  Color accent_fg = kAccentFg;             // 主操作前景颜色
  Color surface = kSurface;                // 次操作表面颜色
  Color surface_hover = kSurfaceHover;     // 次操作表面悬停颜色
  Color surface_pressed = kSurfacePressed; // 次操作表面按下颜色
  Color surface_solid = kSurfaceSolid;     // 实心底色
  Color track = kTrack;                    // 进度轨道颜色
  Color avatar_ring = kAvatarRing;         // 头像外环颜色
  Color avatar_surface = kAvatarSurface;   // 头像占位底色
  Color border = kBorder;                  // 边框颜色
  Color disabled_bg = kDisabledBg;         // 禁用背景颜色
  Color disabled_fg = kDisabledFg;         // 禁用前景颜色
  Color success = kSuccess;                // 成功颜色
  Color warning = kWarning;                // 警告颜色
  Color danger = kDanger;                  // 危险颜色
  Color chart_line = kChartLine;           // 图表曲线颜色
  Color chart_fill = kChartFill;           // 图表填充颜色
  Color chart_grid = kChartGrid;           // 图表网格颜色
  Color chart_reference = kChartReference; // 图表参考线颜色
};

/** 主题度量令牌，控件尺寸和字号只从这里取值。 */
struct Metrics {
  float radius = 12.0f;               // 控件圆角
  float control_h = 42.0f;            // 控件标准高度
  Insets pad_control { 12.0f, 6.0f }; // 控件内容内边距
  float radius_card = 24.0f;          // 资料卡圆角
  Insets pad_card { 24.0f, 22.0f };   // 资料卡内边距
  float radius_inset = 16.0f;         // 内嵌信息圆角
  Insets pad_inset { 16.0f, 14.0f };  // 内嵌信息内边距
  float font_display = 28.0f;         // 展示字号
  float font_title = 22.0f;           // 标题字号
  float font_body = 15.0f;            // 正文字号
  float font_caption = 13.0f;         // 辅助字号
  float font_heading_1 = 32.0f;       // 一级标题字号
  float font_heading_2 = 26.0f;       // 二级标题字号
  float font_heading_3 = 22.0f;       // 三级标题字号
  float font_heading_4 = 18.0f;       // 四级标题字号
  float font_heading_5 = 16.0f;       // 五级标题字号
  float font_heading_6 = 14.0f;       // 六级标题字号
};

/** 主题描述，颜色与度量令牌的组合。 */
struct Theme {
  ColorTokens colors {}; // 颜色令牌
  Metrics metrics {};    // 度量令牌
  bool dark = false;     // 对应 CSS prefers-color-scheme 和 Tailwind dark: 变体
};

/**
 * 创建浅色主题，数值与既有界面样式一致。
 * @return 浅色主题
 */
Theme light_theme() {
  return {};
}

/**
 * 创建深色主题，用于工具类和监控类窗口。
 * @return 深色主题
 */
Theme dark_theme();

/**
 * 获取当前主题。
 * @return 当前主题引用
 */
const Theme &theme();

/**
 * 获取主题变更信号，主题替换后触发。
 * @return 主题变更信号
 */
Signal<const Theme &> &theme_changed();

/**
 * 设置全局主题并通知订阅者。
 * @param next 新主题
 */
void set_theme(Theme next);

} // namespace yuri::ui::theme

namespace yuri::ui::theme {

Theme dark_theme() {
  Theme result;
  result.dark = true;
  result.colors.page = 0xff0d131e;
  result.colors.card = 0xff182131;
  result.colors.inset = 0xff111a27;
  result.colors.text_title = 0xffecf3fd;
  result.colors.text_body = 0xff98aac2;
  result.colors.text_muted = 0xff6a7e98;
  result.colors.accent = 0xff56ccf2;
  result.colors.accent_hover = 0xff7ad9fa;
  result.colors.accent_pressed = 0xff3fb4d8;
  result.colors.accent_fg = 0xff0d131e;
  result.colors.surface = 0xff172231;
  result.colors.surface_hover = 0xff1e2c3f;
  result.colors.surface_pressed = 0xff24344a;
  result.colors.surface_solid = 0xff0f1722;
  result.colors.track = 0xff29354b;
  result.colors.avatar_ring = 0xff2a3a50;
  result.colors.avatar_surface = 0xff1a2636;
  result.colors.border = 0xff2a3850;
  result.colors.disabled_bg = 0xff1a2432;
  result.colors.disabled_fg = 0xff5d6f87;
  result.colors.success = 0xff5cd6a0;
  result.colors.warning = 0xfff5bf69;
  result.colors.danger = 0xfff27090;
  result.colors.chart_line = 0xff56ccf2;
  result.colors.chart_fill = 0x1a56ccf2;
  result.colors.chart_grid = 0x1296aac3;
  result.colors.chart_reference = 0x78f5bf69;
  return result;
}

/** 获取可写的当前主题状态。 */
Theme &mutable_theme() {
  static Theme current = light_theme(); // 当前全局主题
  return current;
}

const Theme &theme() {
  return mutable_theme();
}

Signal<const Theme &> &theme_changed() {
  static Signal<const Theme &> changed; // 主题变更信号
  return changed;
}

void set_theme(Theme next) {
  mutable_theme() = std::move(next);
  theme_changed().emit(theme());
}

} // namespace yuri::ui::theme
