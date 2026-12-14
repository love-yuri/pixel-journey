//
// Created by yuri on 2026/1/20.
//

export module yuri.ui.components:box;

import std;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.ui.core;
import yuri.graphics;
import yuri.ui.animation;

using namespace yuri::ui::render;
using namespace yuri::ui::layout;
using namespace yuri::graphics;
using namespace yuri::ui::animation;

export namespace yuri::ui::components {

class Box : public Widget {
protected:
  RenderBorder render_border {}; // border节点
  RenderBackground render_bg {}; // background节点

public:
  float radius = 0; // 圆角

  void paint(Canvas *canvas) override;

  /**
   * 默认构造函数
   */
  explicit Box(Widget *parent = nullptr);

  /**
   * 获取box的背景节点
   * @return 背景节点
   */
  RenderBackground &background() {
    return render_bg;
  }

  /**
   * 返回border对象
   * @return border
   */
  RenderBorder &border() noexcept {
    return render_border;
  }
};

void Box::paint(Canvas *canvas) {
  render_bg.draw(canvas);
  render_border.draw(canvas);
}

Box::Box(Widget *parent) : Widget(parent) {
  render_border.radius = &radius;
  render_bg.radius = &radius;
}

} // namespace yuri::ui::components
