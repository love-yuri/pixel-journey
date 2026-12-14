//
// UI 渲染节点基类与画笔描述
//

export module yuri.ui.render:base;

import yuri.graphics;
import yuri.ui.layout.core;
import std;

using namespace yuri::graphics;
using namespace yuri::ui::layout;

export namespace yuri::ui::render {

/**
 * 画笔描述配置，默认开启抗锯齿。
 */
struct PaintDesc {
  Color color = colors::black;         // 绘制颜色
  float stroke_width = 2.0f;           // 描边宽度
  bool anti_alias = true;              // 是否抗锯齿
  PaintStyle style = PaintStyle::Fill; // 填充或描边

  // ReSharper disable once CppNonExplicitConversionOperator
  operator Paint() const noexcept {
    Paint p;
    p.set_color(color);
    p.set_stroke_width(stroke_width);
    p.set_anti_alias(anti_alias);
    p.set_style(style);
    return p;
  }
};

/**
 * 渲染节点基类。
 */
class RenderNode {
public:
  bool visible = true; // 节点是否可见

  RenderNode() noexcept = default;

  explicit RenderNode(const Rect &rect) noexcept : self_box(rect) {
  }

  virtual ~RenderNode() = default;

  /**
   * 将当前节点绘制到画布。
   * @param canvas 目标画布
   */
  virtual void draw(Canvas *canvas) = 0;

  /**
   * 更新节点的本地绘制区域。
   * @param rect 新的绘制区域
   */
  virtual void update(Rect rect) = 0;

protected:
  Rect self_box {}; // 节点绘制包围盒
};

} // namespace yuri::ui::render
