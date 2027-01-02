//
// SVG 子集渲染：解析 path/rect/circle/ellipse/line/polyline/polygon/g，输出抗锯齿三角形
// 支持 fill、stroke 及线宽/端点/拐角、不透明度、transform、currentColor 与 viewBox；
// 不支持渐变、裁剪路径、遮罩、滤镜、文本和 use 引用。
//
module;
#include <expat.h>
export module yuri.graphics.svg;

import yuri.graphics.types;
import yuri.graphics.geometry;
import std;

namespace yuri::graphics {

// 曲线展平、描边展开与三角化
using namespace geometry;

} // namespace yuri::graphics

export namespace yuri::graphics::svg {

/** SVG 图形解析后的样式，颜色为直通 Alpha。 */
struct Style {
  Color fill = colors::black;          // 填充颜色
  Color stroke = colors::transparent;  // 描边颜色
  Color current = colors::black;       // color 属性，作为 currentColor 的取值
  float stroke_width = 1.0f;           // 线宽
  float miter_limit = 4.0f;            // 尖角连接的最大斜切比
  float opacity = 1.0f;                // 整体不透明度
  float fill_opacity = 1.0f;           // 填充不透明度
  float stroke_opacity = 1.0f;         // 描边不透明度
  StrokeCap cap = StrokeCap::Butt;     // 端点样式
  StrokeJoin join = StrokeJoin::Miter; // 拐角样式
  bool has_fill = true;                // 是否填充
  bool has_stroke = false;             // 是否描边
  bool fill_current = false;           // 填充是否取 currentColor
  bool stroke_current = false;         // 描边是否取 currentColor
  bool visible = true;                 // 是否显示，display 为 none 时隐藏
  bool current_set = false;            // 是否显式指定了 color 属性
};

/** SVG 文档：解析一次，按线性变换缓存三角化结果，可重复绘制。 */
class SvgDocument final {
public:
  /**
   * 解析 SVG 文本。
   * @param xml SVG 文本
   * @return 解析成功且包含图形时返回文档，否则返回空指针
   */
  [[nodiscard]] static std::shared_ptr<SvgDocument> parse(std::string_view xml);

  /**
   * 从文件读取并解析 SVG。
   * @param path 文件路径
   * @return 解析成功且包含图形时返回文档，失败时返回空指针
   */
  [[nodiscard]] static std::shared_ptr<SvgDocument>
  load_from_file(const std::filesystem::path &path);

  /** 文档是否没有任何图形。 */
  [[nodiscard]] inline bool empty() const noexcept {
    return shapes_.empty();
  }

  /** 文档宽度，取自 width 属性，否则取 viewBox 的宽度。 */
  [[nodiscard]] inline float width() const noexcept {
    return width_;
  }

  /** 文档高度，取自 height 属性，否则取 viewBox 的高度。 */
  [[nodiscard]] inline float height() const noexcept {
    return height_;
  }

  /** 根元素的 viewBox，未声明时为 (0, 0, width, height)。 */
  [[nodiscard]] inline const Rect &view_box() const noexcept {
    return view_box_;
  }

  /**
   * 把文档的全部图形展开为带抗锯齿边距的三角形。
   * 只改变平移、颜色或透明度时复用三角化结果。
   * @param matrix 文档坐标到目标坐标的变换，原点为 viewBox 左上角
   * @param fallback_color 文档内未指定 color 属性时 currentColor 的取值
   * @param opacity 整体不透明度
   * @param out 输出的三角形顶点
   */
  void emit(
    const Matrix &matrix,
    Color fallback_color,
    float opacity,
    std::vector<FillVertex> &out
  ) const;

  /**
   * 获取已经着色、尚未平移的顶点，供画布直接写入绘制列表。
   * @param matrix 文档到画布的变换，平移由调用方应用
   * @param fallback_color 文档未指定的 currentColor
   * @param opacity 整体不透明度
   * @return 文档持有的顶点，在下次调用 triangles、visit_mesh 或 emit 前有效
   */
  [[nodiscard]] std::span<const FillVertex>
  triangles(const Matrix &matrix, Color fallback_color, float opacity) const;

  /**
   * 按文档顺序访问填充和描边，共用已着色的三角网格。
   * @param matrix 文档到画布的变换，平移由调用方应用
   * @param fallback_color 文档未指定的 currentColor
   * @param opacity 整体不透明度
   * @param visit 接收仅在回调期间有效的顶点区间和对应颜色
   */
  void visit_mesh(
    const Matrix &matrix,
    Color fallback_color,
    float opacity,
    const std::function<void(std::span<const FillVertex>, Color)> &visit
  ) const;

private:
  SvgDocument() = default;

  /** expat 解析器，作为嵌套类访问文档的私有成员。 */
  struct Parser;

  /** 一个图形的路径与样式。 */
  struct Shape {
    Path path;   // 路径
    Style style; // 样式
  };

  /** 缓存中一个图形对应的顶点区间。 */
  struct ShapeRange {
    std::size_t begin = 0;    // 区间起点
    std::size_t fill_end = 0; // 填充顶点结束、描边顶点开始的位置
    std::size_t end = 0;      // 区间终点
    Style style;              // 样式
  };

  /**
   * 重建不含平移的三角形和样式区间。
   * @param matrix 去除平移后的变换
   */
  void rebuild(const Matrix &matrix) const;

  std::vector<Shape> shapes_;              // 按文档顺序排列的图形
  Rect view_box_ = Rect::make_empty();     // 根元素的 viewBox
  float width_ = 0.0f;                     // 文档宽度
  float height_ = 0.0f;                    // 文档高度
  mutable std::vector<FillVertex> cache_;  // 缓存的三角形顶点
  mutable std::vector<ShapeRange> ranges_; // 缓存中各图形的区间
  mutable std::optional<Matrix> transform_; // 平移以外的完整变换，区分旋转、镜像与非等比缩放
  mutable Color color_ = 0;                 // 顶点使用的 currentColor
  mutable float opacity_ = 0;               // 顶点使用的整体透明度
};

/** SVG 文档共享指针别名。 */
using SvgDocumentPtr = std::shared_ptr<SvgDocument>;

} // namespace yuri::graphics::svg

namespace yuri::graphics::svg {

namespace {

constexpr float kCircleKappa = 0.5522847498307936f; // 用三次贝塞尔逼近圆的控制点系数
constexpr float kRadians = 0.017453292519943295f;   // 角度转弧度

/** 计算两点距离的平方。 */
float distance_squared(const Point a, const Point b) noexcept {
  const float dx = a.x - b.x;
  const float dy = a.y - b.y;
  return dx * dx + dy * dy;
}

/** 去掉首尾空白。 */
std::string_view trim(const std::string_view text) noexcept {
  std::string_view result = text;
  while (!result.empty() && std::isspace(static_cast<unsigned char>(result.front())) != 0) {
    result.remove_prefix(1);
  }
  while (!result.empty() && std::isspace(static_cast<unsigned char>(result.back())) != 0) {
    result.remove_suffix(1);
  }
  return result;
}

/** 跳过空白与逗号。 */
void skip_separators(const std::string_view text, std::size_t &index) noexcept {
  while (index < text.size()
         && (std::isspace(static_cast<unsigned char>(text[index])) != 0 || text[index] == ',')) {
    ++index;
  }
}

/**
 * 解析一个数字并推进索引。
 * @param text 文本
 * @param index 当前索引
 * @param value 输出数值
 */
bool read_number(const std::string_view text, std::size_t &index, float &value) noexcept {
  skip_separators(text, index);
  const auto *const first = text.data() + index;
  const auto [ptr, ec] = std::from_chars(first, text.data() + text.size(), value);
  if (ec != std::errc {} || ptr == first) {
    return false;
  }
  index = static_cast<std::size_t>(ptr - text.data());
  return true;
}

/**
 * 解析一个单字符标志（0 或 1）并推进索引。
 * @param text 文本
 * @param index 当前索引
 * @param flag 输出标志
 */
bool read_flag(const std::string_view text, std::size_t &index, bool &flag) noexcept {
  skip_separators(text, index);
  if (index >= text.size() || (text[index] != '0' && text[index] != '1')) {
    return false;
  }
  flag = text[index] == '1';
  ++index;
  return true;
}

/**
 * 解析带可选单位的长度，只接受无单位与 px。
 * @param text 长度文本
 * @return 像素值，无法识别时为空
 */
std::optional<float> parse_length(const std::string_view text) {
  std::size_t index = 0;
  float value = 0.0f;
  if (!read_number(text, index, value)) {
    return std::nullopt;
  }
  skip_separators(text, index);
  if (index < text.size() && text.substr(index) != "px") {
    return std::nullopt;
  }
  return value;
}

/**
 * 解析逗号或空白分隔的数值列表。
 * @param text 文本
 * @return 数值列表
 */
std::vector<float> parse_numbers(const std::string_view text) {
  std::vector<float> values;
  std::size_t index = 0;
  float value = 0.0f;
  while (read_number(text, index, value)) {
    values.push_back(value);
  }
  return values;
}

/** 解析两个十六进制字符。 */
Channel parse_hex_pair(const std::string_view text) {
  unsigned value = 0;
  std::from_chars(text.data(), text.data() + 2, value, 16);
  return static_cast<Channel>(value);
}

/** 解析 rgb() 与 rgba() 的函数体。 */
std::optional<Color> parse_rgb_function(const std::string_view body) {
  const auto values = parse_numbers(body);
  if (values.size() != 3 && values.size() != 4) {
    return std::nullopt;
  }
  const auto channel = [&values](const std::size_t i) {
    return static_cast<Channel>(std::clamp(values[i], 0.0f, 255.0f) + 0.5f);
  };
  const auto alpha = static_cast<Channel>(
    (values.size() == 4 ? std::clamp(values[3], 0.0f, 1.0f) : 1.0f) * 255.0f + 0.5f
  );
  return from_argb(alpha, channel(0), channel(1), channel(2));
}

/**
 * 解析 SVG 颜色。
 * @param text 颜色文本
 * @param color 输出颜色
 * @param state 输出 0 表示具体颜色，1 表示 none，2 表示 currentColor
 */
bool parse_color(const std::string_view text, Color &color, int &state) {
  state = 0;
  const std::string_view value = trim(text);
  if (value == "none") {
    state = 1;
    return true;
  }
  if (value == "currentColor") {
    state = 2;
    return true;
  }
  if (value.starts_with('#')) {
    const std::string_view digits = value.substr(1);
    char expanded[9] {};
    std::string_view hex = digits;
    if (digits.size() == 3 || digits.size() == 4) {
      for (std::size_t i = 0; i < digits.size(); ++i) {
        expanded[i * 2] = digits[i];
        expanded[i * 2 + 1] = digits[i];
      }
      hex = std::string_view(expanded, digits.size() * 2);
    }
    if (hex.size() != 6 && hex.size() != 8) {
      return false;
    }
    color = from_argb(
      hex.size() == 8 ? parse_hex_pair(hex.substr(6, 2)) : static_cast<Channel>(255),
      parse_hex_pair(hex.substr(0, 2)),
      parse_hex_pair(hex.substr(2, 2)),
      parse_hex_pair(hex.substr(4, 2))
    );
    return true;
  }
  if (value.starts_with("rgb(") && value.ends_with(')')) {
    const auto result = parse_rgb_function(value.substr(4, value.size() - 5));
    if (!result.has_value()) {
      return false;
    }
    color = *result;
    return true;
  }
  static const std::unordered_map<std::string_view, Color> kNamed = {
    { "black", colors::black },
    { "white", colors::white },
    { "red", colors::red },
    { "green", 0xFF008000u },
    { "lime", colors::green },
    { "blue", colors::blue },
    { "yellow", colors::yellow },
    { "cyan", colors::cyan },
    { "aqua", colors::cyan },
    { "magenta", colors::magenta },
    { "fuchsia", colors::magenta },
    { "orange", colors::orange },
    { "purple", 0xFF800080u },
    { "pink", colors::pink },
    { "gray", colors::gray },
    { "grey", colors::gray },
    { "silver", colors::light_gray },
    { "maroon", 0xFF800000u },
    { "navy", 0xFF000080u },
    { "teal", 0xFF008080u },
    { "olive", 0xFF808000u },
    { "brown", 0xFFA52A2Au },
    { "transparent", colors::transparent },
  };
  const auto it = kNamed.find(value);
  if (it == kNamed.end()) {
    return false;
  }
  color = it->second;
  return true;
}

/** 按比例调整颜色透明度。 */
Color scaled(Color color, const float factor) noexcept {
  return with_alpha_f(
    color, static_cast<float>(color_alpha(color)) / 255.0f * std::clamp(factor, 0.0f, 1.0f)
  );
}

/**
 * 把一个表现属性或 style 声明应用到样式上，无法识别的属性被忽略。
 * @param style 目标样式
 * @param name 属性名
 * @param value 属性值
 */
void apply_style_property(Style &style, const std::string_view name, const std::string_view value) {
  Color color = 0;
  int state = 0;
  if (name == "fill" && parse_color(value, color, state)) {
    style.has_fill = state != 1;
    style.fill_current = state == 2;
    if (state == 0) {
      style.fill = color;
    }
  } else if (name == "stroke" && parse_color(value, color, state)) {
    style.has_stroke = state != 1;
    style.stroke_current = state == 2;
    if (state == 0) {
      style.stroke = color;
    }
  } else if (name == "color" && parse_color(value, color, state) && state == 0) {
    style.current = color;
    style.current_set = true;
  } else if (name == "stroke-width" && parse_length(value).has_value()) {
    style.stroke_width = std::max(0.0f, *parse_length(value));
  } else if (name == "stroke-miterlimit" && parse_length(value).has_value()) {
    style.miter_limit = std::max(1.0f, *parse_length(value));
  } else if (name == "stroke-linecap") {
    if (value == "round") {
      style.cap = StrokeCap::Round;
    } else if (value == "square") {
      style.cap = StrokeCap::Square;
    }
  } else if (name == "stroke-linejoin") {
    if (value == "round" || value == "arcs") {
      style.join = StrokeJoin::Round;
    } else if (value == "bevel") {
      style.join = StrokeJoin::Bevel;
    }
  } else if (
    (name == "opacity" || name == "fill-opacity" || name == "stroke-opacity")
    && parse_length(value).has_value()
  ) {
    const float opacity = std::clamp(*parse_length(value), 0.0f, 1.0f);
    if (name == "opacity") {
      style.opacity = opacity;
    } else if (name == "fill-opacity") {
      style.fill_opacity = opacity;
    } else {
      style.stroke_opacity = opacity;
    }
  } else if (name == "display") {
    style.visible = trim(value) != "none";
  } else if (name == "style") {
    // 以分号分隔的键值对
    std::size_t start = 0;
    while (start < value.size()) {
      const auto finish = value.find(';', start);
      const auto length = finish == std::string_view::npos ? value.size() - start : finish - start;
      const std::string_view entry = trim(value.substr(start, length));
      const auto colon = entry.find(':');
      if (colon != std::string_view::npos) {
        apply_style_property(style, trim(entry.substr(0, colon)), trim(entry.substr(colon + 1)));
      }
      if (finish == std::string_view::npos) {
        break;
      }
      start = finish + 1;
    }
  }
}

/**
 * 解析一个 transform 函数并推进索引。
 * @param text transform 文本
 * @param index 当前索引
 */
std::optional<Matrix> parse_transform_step(const std::string_view text, std::size_t &index) {
  skip_separators(text, index);
  const std::size_t name_begin = index;
  while (index < text.size() && std::isalpha(static_cast<unsigned char>(text[index])) != 0) {
    ++index;
  }
  const std::string_view name = text.substr(name_begin, index - name_begin);
  skip_separators(text, index);
  if (name.empty() || index >= text.size() || text[index] != '(') {
    return std::nullopt;
  }
  ++index;
  std::vector<float> values;
  float item = 0.0f;
  while (read_number(text, index, item)) {
    values.push_back(item);
  }
  skip_separators(text, index);
  if (index >= text.size() || text[index] != ')') {
    return std::nullopt;
  }
  ++index;

  const auto count = values.size();
  Matrix result = Matrix::identity();
  if (name == "matrix" && count == 6) {
    result = Matrix { .scale_x = values[0],
                      .skew_x = values[2],
                      .trans_x = values[4],
                      .skew_y = values[1],
                      .scale_y = values[3],
                      .trans_y = values[5] };
  } else if (name == "translate" && (count == 1 || count == 2)) {
    result = Matrix::make_translate(values[0], count == 2 ? values[1] : 0.0f);
  } else if (name == "scale" && (count == 1 || count == 2)) {
    result = Matrix::make_scale(values[0], count == 2 ? values[1] : values[0]);
  } else if (name == "rotate" && (count == 1 || count == 3)) {
    result = Matrix::make_rotate(values[0]);
    if (count == 3) {
      // rotate(a cx cy)：先平移到旋转中心，旋转后平移回去
      result = Matrix::make_translate(values[1], values[2]);
      result.pre_concat(Matrix::make_rotate(values[0]));
      result.pre_concat(Matrix::make_translate(-values[1], -values[2]));
    }
  } else if (name == "skewX" && count == 1) {
    result.skew_x = std::tan(values[0] * kRadians);
  } else if (name == "skewY" && count == 1) {
    result.skew_y = std::tan(values[0] * kRadians);
  } else {
    return std::nullopt;
  }
  return result;
}

/** 解析 transform 属性，按书写顺序依次右乘，无法识别时返回空。 */
std::optional<Matrix> parse_transform(const std::string_view text) {
  Matrix total = Matrix::identity();
  std::size_t index = 0;
  while (index < text.size()) {
    const auto step = parse_transform_step(text, index);
    if (!step.has_value()) {
      return std::nullopt;
    }
    total.pre_concat(*step);
  }
  return total;
}

/** 把路径的全部控制点经矩阵变换后复制。 */
Path transform_path(const Path &path, const Matrix &matrix) {
  Path result;
  result.verbs() = path.verbs();
  result.points().reserve(path.points().size());
  for (const auto &point : path.points()) {
    result.points().push_back(matrix.map_point(point.x, point.y));
  }
  return result;
}

/**
 * 把一段椭圆弧追加为若干段三次贝塞尔曲线。
 * @param builder 路径构造器
 * @param from 弧起点
 * @param to 弧终点
 * @param radius_x x 方向半径
 * @param radius_y y 方向半径
 * @param rotation x 轴旋转角度（度）
 * @param large_arc 是否走大弧
 * @param sweep 是否沿正角度方向
 */
void append_arc(
  PathBuilder &builder,
  const Point from,
  const Point to,
  float radius_x,
  float radius_y,
  const float rotation,
  const bool large_arc,
  const bool sweep
) {
  radius_x = std::abs(radius_x);
  radius_y = std::abs(radius_y);
  if (radius_x < 1.0e-6f || radius_y < 1.0e-6f || distance_squared(from, to) < 1.0e-12f) {
    builder.line_to(to.x, to.y);
    return;
  }
  const float cos_phi = std::cos(rotation * kRadians);
  const float sin_phi = std::sin(rotation * kRadians);
  const float half_dx = (from.x - to.x) * 0.5f;
  const float half_dy = (from.y - to.y) * 0.5f;
  const float x1p = cos_phi * half_dx + sin_phi * half_dy;
  const float y1p = -sin_phi * half_dx + cos_phi * half_dy;

  // 半径不足以连接两端点时等比放大
  const float lambda = x1p * x1p / (radius_x * radius_x) + y1p * y1p / (radius_y * radius_y);
  if (lambda > 1.0f) {
    const float factor = std::sqrt(lambda);
    radius_x *= factor;
    radius_y *= factor;
  }
  const float rx2 = radius_x * radius_x;
  const float ry2 = radius_y * radius_y;
  const float numerator = rx2 * ry2 - rx2 * y1p * y1p - ry2 * x1p * x1p;
  const float denominator = std::max(rx2 * y1p * y1p + ry2 * x1p * x1p, 1.0e-12f);
  const float coefficient =
    (large_arc == sweep ? -1.0f : 1.0f) * std::sqrt(std::max(0.0f, numerator / denominator));
  const float center_xp = coefficient * radius_x * y1p / radius_y;
  const float center_yp = -coefficient * radius_y * x1p / radius_x;
  const float center_x = cos_phi * center_xp - sin_phi * center_yp + (from.x + to.x) * 0.5f;
  const float center_y = sin_phi * center_xp + cos_phi * center_yp + (from.y + to.y) * 0.5f;

  const float theta = std::atan2((y1p - center_yp) / radius_y, (x1p - center_xp) / radius_x);
  float delta = std::atan2((-y1p - center_yp) / radius_y, (-x1p - center_xp) / radius_x) - theta;
  if (!sweep && delta > 0.0f) {
    delta -= 2.0f * std::numbers::pi_v<float>;
  } else if (sweep && delta < 0.0f) {
    delta += 2.0f * std::numbers::pi_v<float>;
  }

  // 每段不超过 90 度
  const int count =
    std::max(1, static_cast<int>(std::ceil(std::abs(delta) / (std::numbers::pi_v<float> * 0.5f))));
  const float step = delta / static_cast<float>(count);
  const float kappa = 4.0f / 3.0f * std::tan(step * 0.25f);
  const auto point_at = [&](const float angle) {
    const float cos_a = std::cos(angle);
    const float sin_a = std::sin(angle);
    return Point { .x = center_x + radius_x * cos_a * cos_phi - radius_y * sin_a * sin_phi,
                   .y = center_y + radius_x * cos_a * sin_phi + radius_y * sin_a * cos_phi };
  };
  const auto derivative_at = [&](const float angle) {
    const float cos_a = std::cos(angle);
    const float sin_a = std::sin(angle);
    return Point { .x = -radius_x * sin_a * cos_phi - radius_y * cos_a * sin_phi,
                   .y = -radius_x * sin_a * sin_phi + radius_y * cos_a * cos_phi };
  };

  for (int i = 0; i < count; ++i) {
    const float a0 = theta + step * static_cast<float>(i);
    const float a1 = a0 + step;
    const Point p0 = point_at(a0);
    const Point p1 = point_at(a1);
    const Point d0 = derivative_at(a0);
    const Point d1 = derivative_at(a1);
    builder.cubic_to(
      p0.x + d0.x * kappa, p0.y + d0.y * kappa, p1.x - d1.x * kappa, p1.y - d1.y * kappa, p1.x, p1.y
    );
  }
}

/**
 * 解析路径数据 d。
 * @param data 路径数据
 * @param builder 输出的路径构造器
 */
bool parse_path_data(const std::string_view data, PathBuilder &builder) {
  std::size_t index = 0;
  char command = 0;  // 当前命令，0 表示尚未出现命令
  char previous = 0; // 上一个命令的大写形式
  Point current {};
  Point subpath_start {};
  Point last_control {};
  float v[7] {};

  const auto read = [&](const int count, const int offset) {
    for (int i = 0; i < count; ++i) {
      if (!read_number(data, index, v[offset + i])) {
        return false;
      }
    }
    return true;
  };
  const auto at = [&](const int i, const bool relative) {
    return relative ? Point::make(current.x + v[i], current.y + v[i + 1]) :
                      Point::make(v[i], v[i + 1]);
  };
  const auto reflect = [&] {
    return Point::make(2.0f * current.x - last_control.x, 2.0f * current.y - last_control.y);
  };

  while (true) {
    skip_separators(data, index);
    if (index >= data.size()) {
      break;
    }
    if (std::isalpha(static_cast<unsigned char>(data[index])) != 0) {
      command = data[index++];
    } else if (command == 0) {
      return false;
    }
    const bool relative = std::islower(static_cast<unsigned char>(command)) != 0;
    const char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(command)));

    switch (upper) {
      case 'M':
        if (!read(2, 0)) {
          return false;
        }
        current = at(0, relative);
        builder.move_to(current.x, current.y);
        subpath_start = current;
        // 紧跟其后的坐标对按隐式的 L 处理
        command = relative ? 'l' : 'L';
        break;
      case 'L':
        if (!read(2, 0)) {
          return false;
        }
        current = at(0, relative);
        builder.line_to(current.x, current.y);
        break;
      case 'H':
        if (!read(1, 0)) {
          return false;
        }
        current.x = relative ? current.x + v[0] : v[0];
        builder.line_to(current.x, current.y);
        break;
      case 'V':
        if (!read(1, 0)) {
          return false;
        }
        current.y = relative ? current.y + v[0] : v[0];
        builder.line_to(current.x, current.y);
        break;
      case 'C': {
        if (!read(6, 0)) {
          return false;
        }
        const Point control_1 = at(0, relative);
        const Point control_2 = at(2, relative);
        current = at(4, relative);
        builder.cubic_to(control_1.x, control_1.y, control_2.x, control_2.y, current.x, current.y);
        last_control = control_2;
        break;
      }
      case 'S': {
        if (!read(4, 0)) {
          return false;
        }
        const Point control_1 = previous == 'C' || previous == 'S' ? reflect() : current;
        const Point control_2 = at(0, relative);
        current = at(2, relative);
        builder.cubic_to(control_1.x, control_1.y, control_2.x, control_2.y, current.x, current.y);
        last_control = control_2;
        break;
      }
      case 'Q': {
        if (!read(4, 0)) {
          return false;
        }
        const Point control = at(0, relative);
        current = at(2, relative);
        builder.quad_to(control.x, control.y, current.x, current.y);
        last_control = control;
        break;
      }
      case 'T': {
        if (!read(2, 0)) {
          return false;
        }
        const Point control = previous == 'Q' || previous == 'T' ? reflect() : current;
        current = at(0, relative);
        builder.quad_to(control.x, control.y, current.x, current.y);
        last_control = control;
        break;
      }
      case 'A': {
        bool large_arc = false;
        bool sweep = false;
        if (
          !read(3, 0) || !read_flag(data, index, large_arc) || !read_flag(data, index, sweep)
          || !read(2, 3)
        ) {
          return false;
        }
        const Point end = at(3, relative);
        append_arc(builder, current, end, v[0], v[1], v[2], large_arc, sweep);
        current = end;
        break;
      }
      case 'Z':
        builder.close();
        current = subpath_start;
        break;
      default: return false;
    }
    previous = upper;
  }
  return true;
}

/** 追加一个以三次贝塞尔逼近的完整椭圆。 */
void append_ellipse(
  PathBuilder &builder,
  const Point center,
  const float radius_x,
  const float radius_y
) {
  const float kx = radius_x * kCircleKappa;
  const float ky = radius_y * kCircleKappa;
  const float right = center.x + radius_x;
  const float left = center.x - radius_x;
  const float bottom = center.y + radius_y;
  const float top = center.y - radius_y;
  builder.move_to(right, center.y);
  builder.cubic_to(right, center.y + ky, center.x + kx, bottom, center.x, bottom);
  builder.cubic_to(center.x - kx, bottom, left, center.y + ky, left, center.y);
  builder.cubic_to(left, center.y - ky, center.x - kx, top, center.x, top);
  builder.cubic_to(center.x + kx, top, right, center.y - ky, right, center.y);
  builder.close();
}

/** 追加一个圆角矩形。 */
void append_rounded_rect(
  PathBuilder &builder,
  const float x,
  const float y,
  const float width,
  const float height,
  float radius_x,
  float radius_y
) {
  // 只给出一个半径时另一个取相同值
  if (radius_x <= 0.0f) {
    radius_x = radius_y;
  }
  if (radius_y <= 0.0f) {
    radius_y = radius_x;
  }
  radius_x = std::clamp(radius_x, 0.0f, width * 0.5f);
  radius_y = std::clamp(radius_y, 0.0f, height * 0.5f);
  const float right = x + width;
  const float bottom = y + height;
  if (radius_x <= 0.0f || radius_y <= 0.0f) {
    builder.move_to(x, y);
    builder.line_to(right, y);
    builder.line_to(right, bottom);
    builder.line_to(x, bottom);
    builder.close();
    return;
  }
  const float kx = radius_x * kCircleKappa;
  const float ky = radius_y * kCircleKappa;
  builder.move_to(x + radius_x, y);
  builder.line_to(right - radius_x, y);
  builder.cubic_to(right - radius_x + kx, y, right, y + radius_y - ky, right, y + radius_y);
  builder.line_to(right, bottom - radius_y);
  builder.cubic_to(
    right, bottom - radius_y + ky, right - radius_x + kx, bottom, right - radius_x, bottom
  );
  builder.line_to(x + radius_x, bottom);
  builder.cubic_to(x + radius_x - kx, bottom, x, bottom - radius_y + ky, x, bottom - radius_y);
  builder.line_to(x, y + radius_y);
  builder.cubic_to(x, y + radius_y - ky, x + radius_x - kx, y, x + radius_x, y);
  builder.close();
}

} // namespace

/** expat 解析器，作为嵌套类访问文档的私有成员。 */
struct SvgDocument::Parser {
  /** 解析过程中的状态。 */
  struct State {
    SvgDocument *document = nullptr;    // 目标文档
    std::vector<Style> styles;          // 样式栈
    std::vector<Matrix> transforms;     // 变换栈
    std::vector<bool> skipped;          // 元素栈，为 true 表示该元素连同子树被跳过
    std::optional<float> width;         // 根元素的 width
    std::optional<float> height;        // 根元素的 height
    Rect view_box = Rect::make_empty(); // 根元素的 viewBox
    bool has_view_box = false;          // 根元素是否声明了 viewBox
    bool root_seen = false;             // 是否遇到根元素
  };

  /** 按名称查找属性值，不存在时返回空串。 */
  [[nodiscard]] static std::string_view
  attribute(const XML_Char **attrs, const std::string_view name) noexcept {
    for (std::size_t i = 0; attrs[i] != nullptr; i += 2) {
      if (name == attrs[i]) {
        return attrs[i + 1];
      }
    }
    return {};
  }

  /** 读取数值属性，缺省或无法识别时为 0。 */
  [[nodiscard]] static float number(const XML_Char **attrs, const std::string_view name) {
    return parse_length(attribute(attrs, name)).value_or(0.0f);
  }

  /** 是否为承载样式与变换的容器元素。 */
  [[nodiscard]] static bool is_container(const std::string_view tag) noexcept {
    return tag == "g" || tag == "a" || tag == "svg";
  }

  /** 是否为图形元素。 */
  [[nodiscard]] static bool is_shape(const std::string_view tag) noexcept {
    return tag == "path" || tag == "rect" || tag == "circle" || tag == "ellipse" || tag == "line"
           || tag == "polyline" || tag == "polygon";
  }

  /**
   * 解析图形元素并加入文档，数据无效的图形被跳过。
   * @param state 解析状态
   * @param tag 元素名
   * @param attrs 属性列表
   * @param style 图形样式
   */
  static void
  add_shape(State &state, const std::string_view tag, const XML_Char **attrs, const Style &style) {
    PathBuilder builder;
    bool ok = true;
    if (tag == "path") {
      const std::string_view data = attribute(attrs, "d");
      ok = !data.empty() && parse_path_data(data, builder);
    } else if (tag == "rect") {
      const float x = number(attrs, "x");
      const float y = number(attrs, "y");
      const float width = number(attrs, "width");
      const float height = number(attrs, "height");
      ok = width > 0.0f && height > 0.0f;
      if (ok) {
        append_rounded_rect(builder, x, y, width, height, number(attrs, "rx"), number(attrs, "ry"));
      }
    } else if (tag == "circle" || tag == "ellipse") {
      const float radius_x = tag == "circle" ? number(attrs, "r") : number(attrs, "rx");
      const float radius_y = tag == "circle" ? number(attrs, "r") : number(attrs, "ry");
      ok = radius_x > 0.0f && radius_y > 0.0f;
      if (ok) {
        append_ellipse(
          builder, Point::make(number(attrs, "cx"), number(attrs, "cy")), radius_x, radius_y
        );
      }
    } else if (tag == "line") {
      builder.move_to(number(attrs, "x1"), number(attrs, "y1"));
      builder.line_to(number(attrs, "x2"), number(attrs, "y2"));
    } else {
      const auto points = parse_numbers(attribute(attrs, "points"));
      ok = points.size() >= 4 && points.size() % 2 == 0;
      if (ok) {
        builder.move_to(points[0], points[1]);
        for (std::size_t i = 2; i < points.size(); i += 2) {
          builder.line_to(points[i], points[i + 1]);
        }
        if (tag == "polygon") {
          builder.close();
        }
      }
    }
    if (!ok || !style.visible) {
      return;
    }
    state.document->shapes_.push_back(
      SvgDocument::Shape {
        .path = transform_path(builder.detach(), state.transforms.back()),
        .style = style,
      }
    );
  }

  /** expat 元素开始回调。 */
  static void XMLCALL start(void *user, const XML_Char *name, const XML_Char **attrs) {
    auto &state = *static_cast<State *>(user);
    const std::string_view tag(name);
    if (!is_container(tag) && !is_shape(tag)) {
      // defs、style、title 等元素连同其子树整体跳过
      state.skipped.push_back(true);
      return;
    }

    // 样式向子元素继承；opacity 与 display 不继承
    Style style = state.styles.empty() ? Style {} : state.styles.back();
    style.opacity = 1.0f;
    style.visible = true;
    Matrix transform = state.transforms.empty() ? Matrix::identity() : state.transforms.back();
    for (std::size_t i = 0; attrs[i] != nullptr; i += 2) {
      const std::string_view key = attrs[i];
      const std::string_view value = attrs[i + 1];
      if (key == "transform") {
        if (const auto parsed = parse_transform(value); parsed.has_value()) {
          transform.pre_concat(*parsed);
        }
      } else {
        apply_style_property(style, key, value);
      }
    }

    if (tag == "svg" && state.styles.empty()) {
      state.root_seen = true;
      state.width = parse_length(attribute(attrs, "width"));
      state.height = parse_length(attribute(attrs, "height"));
      const auto box = parse_numbers(attribute(attrs, "viewBox"));
      if (box.size() == 4 && box[2] > 0.0f && box[3] > 0.0f) {
        state.view_box = Rect::make_xywh(box[0], box[1], box[2], box[3]);
        state.has_view_box = true;
      }
    }

    state.styles.push_back(style);
    state.transforms.push_back(transform);
    state.skipped.push_back(false);
    if (is_shape(tag)) {
      add_shape(state, tag, attrs, style);
    }
  }

  /** expat 元素结束回调。 */
  static void XMLCALL end(void *user, const XML_Char *name) {
    static_cast<void>(name);
    auto &state = *static_cast<State *>(user);
    if (state.skipped.empty()) {
      return;
    }
    if (!state.skipped.back()) {
      state.styles.pop_back();
      state.transforms.pop_back();
    }
    state.skipped.pop_back();
  }
};

std::shared_ptr<SvgDocument> SvgDocument::parse(const std::string_view xml) {
  std::unique_ptr<SvgDocument> document(new SvgDocument());
  Parser::State state;
  state.document = document.get();

  XML_Parser parser = XML_ParserCreate(nullptr);
  if (parser == nullptr) {
    return nullptr;
  }
  XML_SetUserData(parser, &state);
  XML_SetElementHandler(parser, &Parser::start, &Parser::end);
  const XML_Status status = XML_Parse(parser, xml.data(), static_cast<int>(xml.size()), XML_TRUE);
  XML_ParserFree(parser);

  const bool has_size = state.width.has_value() && state.height.has_value() && *state.width > 0.0f
                        && *state.height > 0.0f;
  if (
    status != XML_STATUS_OK || !state.root_seen
    || (document->shapes_.empty() && !has_size && !state.has_view_box)
  ) {
    return nullptr;
  }
  if (!has_size && !state.has_view_box) {
    return nullptr;
  }
  if (has_size) {
    document->width_ = *state.width;
    document->height_ = *state.height;
  }
  document->view_box_ =
    state.has_view_box ? state.view_box : Rect::make_wh(document->width_, document->height_);
  if (!has_size) {
    document->width_ = state.view_box.width();
    document->height_ = state.view_box.height();
  }
  return std::shared_ptr<SvgDocument>(std::move(document));
}

std::shared_ptr<SvgDocument> SvgDocument::load_from_file(const std::filesystem::path &path) {
  std::ifstream file(path, std::ios::binary);
  if (!file.is_open()) {
    return nullptr;
  }
  std::ostringstream buffer;
  buffer << file.rdbuf();
  const std::string xml = std::move(buffer).str();
  return parse(xml);
}

void SvgDocument::rebuild(const Matrix &matrix) const {
  cache_.clear();
  ranges_.clear();
  const float scale =
    std::max(std::hypot(matrix.scale_x, matrix.skew_y), std::hypot(matrix.skew_x, matrix.scale_y));
  const float tolerance = 0.1f / std::max(scale, 1.0e-4f);
  std::vector<Contour> contours;
  std::vector<Contour> outlines;
  for (const auto &shape : shapes_) {
    ShapeRange range;
    range.style = shape.style;
    range.begin = cache_.size();
    const bool stroke = shape.style.has_stroke && shape.style.stroke_width > 0.f;
    if (shape.style.has_fill || stroke) {
      contours = flatten_path(shape.path, tolerance);
    }
    if (shape.style.has_fill) {
      tessellate_fill(contours, 0, matrix, cache_);
    }
    range.fill_end = cache_.size();
    if (stroke) {
      // 描边在文档坐标系中按用户单位展开，再随矩阵一起缩放
      const StrokeOptions options { .width = shape.style.stroke_width,
                                    .cap = shape.style.cap,
                                    .join = shape.style.join,
                                    .miter_limit = shape.style.miter_limit };
      for (const auto &contour : contours) {
        outlines = stroke_contour(contour, options, tolerance);
        tessellate_fill(outlines, 0, matrix, cache_);
      }
    }
    range.end = cache_.size();
    if (range.end > range.begin) {
      ranges_.push_back(range);
    }
  }
  transform_ = matrix;
}

std::span<const FillVertex> SvgDocument::triangles(
  const Matrix &matrix,
  const Color fallback_color,
  const float opacity
) const {
  if (
    !transform_ || transform_->scale_x != matrix.scale_x || transform_->scale_y != matrix.scale_y
    || transform_->skew_x != matrix.skew_x || transform_->skew_y != matrix.skew_y
  ) {
    Matrix local = matrix;
    local.trans_x = 0.0f;
    local.trans_y = 0.0f;
    rebuild(local);
  } else if (fallback_color == color_ && opacity == opacity_) {
    return cache_;
  }
  color_ = fallback_color;
  opacity_ = opacity;
  for (const auto &range : ranges_) {
    const Style &style = range.style;
    const Color current = style.current_set ? style.current : fallback_color;
    const Color fill = scaled(
      style.fill_current ? current : style.fill, opacity * style.opacity * style.fill_opacity
    );
    const Color stroke = scaled(
      style.stroke_current ? current : style.stroke, opacity * style.opacity * style.stroke_opacity
    );
    for (std::size_t i = range.begin; i < range.fill_end; ++i) {
      cache_[i].color = fill;
    }
    for (std::size_t i = range.fill_end; i < range.end; ++i) {
      cache_[i].color = stroke;
    }
  }
  return cache_;
}

void SvgDocument::visit_mesh(
  const Matrix &matrix,
  const Color fallback_color,
  const float opacity,
  const std::function<void(std::span<const FillVertex>, Color)> &visit
) const {
  const auto vertices = triangles(matrix, fallback_color, opacity);
  for (const auto &range : ranges_) {
    if (range.fill_end > range.begin) {
      visit(
        vertices.subspan(range.begin, range.fill_end - range.begin), vertices[range.begin].color
      );
    }
    if (range.end > range.fill_end) {
      visit(
        vertices.subspan(range.fill_end, range.end - range.fill_end), vertices[range.fill_end].color
      );
    }
  }
}

void SvgDocument::emit(
  const Matrix &matrix,
  const Color fallback_color,
  const float opacity,
  std::vector<FillVertex> &out
) const {
  const auto vertices = triangles(matrix, fallback_color, opacity);
  out.reserve(out.size() + vertices.size());
  for (auto vertex : vertices) {
    vertex.x += matrix.trans_x;
    vertex.y += matrix.trans_y;
    out.push_back(vertex);
  }
}

} // namespace yuri::graphics::svg
