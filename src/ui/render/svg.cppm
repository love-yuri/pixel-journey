//
// SVG 图标渲染节点：文档由 yuri.graphics.svg 解析并按缩放缓存三角化结果
//
module;
#ifndef _WIN32
#include <unistd.h>
#endif
export module yuri.ui.render:svg;

import :base;
import yuri.graphics;
import yuri.log;
import std;
#ifdef _WIN32
import win32;
#endif

using namespace yuri::graphics;

namespace yuri::ui::render {

/** 获取当前可执行文件所在目录。 */
std::filesystem::path executable_directory() {
#ifdef _WIN32
  std::wstring buffer(win32::kMaxPath, L'\0');
  const auto size =
    win32::GetModuleFileNameW(nullptr, buffer.data(), static_cast<win32::DWORD>(buffer.size()));
  if (size == 0) {
    return {};
  }
  buffer.resize(size);
  return std::filesystem::path(buffer).parent_path();
#else
  std::array<char, 4096> buffer {};
  const auto size = readlink("/proc/self/exe", buffer.data(), buffer.size() - 1);
  if (size <= 0) {
    return {};
  }
  return std::filesystem::path(std::string_view(buffer.data(), static_cast<std::size_t>(size)))
    .parent_path();
#endif
}

/** 解析 SVG 资源路径，依次尝试原始路径和相对于可执行文件的路径。 */
std::string resolve_svg_path(const std::string_view path) {
  const auto original_path = std::filesystem::path(path);
  if (std::filesystem::exists(original_path)) {
    return original_path.string();
  }

  const auto exe_dir = executable_directory();
  if (exe_dir.empty()) {
    return std::string(path);
  }

  const auto exe_relative_path = exe_dir / original_path;
  if (std::filesystem::exists(exe_relative_path)) {
    return exe_relative_path.string();
  }

  return std::string(path);
}

} // namespace yuri::ui::render

export namespace yuri::ui::render {

/**
 * 加载 SVG 文档，依次尝试原始路径和相对于可执行文件目录的路径。
 * @param path SVG 资源路径
 * @return 解析成功的文档，读取或解析失败时为空指针
 */
[[nodiscard]] svg::SvgDocumentPtr load_svg(const std::string_view path) {
  const auto svg_path = resolve_svg_path(path);
  auto document = svg::SvgDocument::load_from_file(svg_path);
  if (!document) {
    yuri::error("加载 SVG 失败，文件不存在、无法打开或内容无法解析: {}", svg_path);
  }
  return document;
}

/** 缓存 SVG 文档，并在指定区域内按原始尺寸对齐绘制的节点。 */
class RenderSvg final : public RenderNode {
public:
  /**
   * 加载 SVG 文档。
   * @param path SVG 资源路径
   */
  explicit RenderSvg(std::string_view path) : document_(load_svg(path)) {
    if (document_) {
      size_ = Size::make(document_->width(), document_->height());
    }
    update(self_box);
  }

  /**
   * 在目标画布上绘制 SVG。
   * @param canvas 目标画布
   */
  void draw(Canvas *canvas) override;

  /**
   * 更新绘制区域，并按原始尺寸和对齐方式计算绘制原点。
   * @param rect 新的绘制区域
   */
  void update(Rect rect) override;

  /** 获取 SVG 原始宽度。 */
  [[nodiscard]] float width() const noexcept {
    return size_.width;
  }

  /** 获取 SVG 原始高度。 */
  [[nodiscard]] float height() const noexcept {
    return size_.height;
  }

  /** 是否已成功加载 SVG 文档。 */
  [[nodiscard]] bool valid() const noexcept {
    return document_ != nullptr;
  }

  /**
   * 设置内容对齐方式，并更新绘制原点。
   * @param alignment 水平与垂直对齐方式
   */
  void set_alignment(Alignment alignment);

  /**
   * 直接设置图片绘制原点，下次更新区域或对齐方式时重新计算。
   * @param x 绘制原点的 x 坐标
   * @param y 绘制原点的 y 坐标
   */
  void move(float x, float y);

  /**
   * 设置替换文档中 currentColor 的颜色。
   * @param color 颜色
   */
  inline void set_color(Color color) noexcept {
    color_ = color;
  }

  /**
   * 设置整体不透明度。
   * @param opacity 不透明度，取值范围为 [0, 1]
   */
  void set_opacity(float opacity) noexcept {
    opacity_ = std::clamp(opacity, 0.0f, 1.0f);
  }

private:
  svg::SvgDocumentPtr document_;         // 与设备像素尺寸无关的矢量文档
  Size size_ = Size::make_empty();       // SVG 原始尺寸
  Point offset_ = Point::make(0.f, 0.f); // SVG 绘制原点
  Alignment alignment_ {};               // 内容对齐方式
  Color color_ = colors::black;          // 替换 currentColor 的颜色
  float opacity_ = 1.0f;                 // 整体不透明度
};

void RenderSvg::set_alignment(const Alignment alignment) {
  if (alignment_ == alignment) {
    return;
  }
  alignment_ = alignment;
  update(self_box);
}

void RenderSvg::move(const float x, const float y) {
  offset_.set(x, y);
}

void RenderSvg::update(const Rect rect) {
  self_box = rect;
  offset_ = alignment_.calc_aligned_position(self_box, Rect::make_size(size_));
}

inline void RenderSvg::draw(Canvas *canvas) {
  if (!visible || !document_ || canvas == nullptr) {
    return;
  }

  const auto &matrix = canvas->total_matrix();
  auto origin = offset_;
  if (matrix.is_translate()) {
    // 静止图标按设备像素落位，缩放动画使用画布的实际比例
    const auto dx = matrix.translate_x();
    const auto dy = matrix.translate_y();
    origin.set(std::round(origin.x + dx) - dx, std::round(origin.y + dy) - dy);
  }
  canvas->draw_svg(
    *document_, Rect::make_xywh(origin.x, origin.y, size_.width, size_.height), color_, opacity_
  );
}

} // namespace yuri::ui::render
