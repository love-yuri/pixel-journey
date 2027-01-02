export module yuri.ui.components:icon_button;

import std;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.graphics;
import yuri.ui.core;
import :button;

using namespace yuri::ui::render;
using namespace yuri::ui::layout;
using namespace yuri::graphics;

export namespace yuri::ui::components {

/** 在文字左侧显示 SVG 图标，复用普通按钮的样式和交互。 */
class IconButton : public Button {
public:
  using Button::Button;

  /**
   * 设置文字左侧的 SVG 图标，图标使用资源的原始尺寸。
   * @param path SVG 资源路径，空路径清除图标
   * @param spacing 非负且有限的图标与文字间距
   */
  void set_icon(std::string_view path, float spacing = 8.0f);

  /**
   * 绘制按钮背景、边框、文字和图标。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

  /** 更新按钮背景、边框以及图标和文字的位置。 */
  void layout_children() override;

protected:
  std::optional<RenderSvg> icon_; // 左侧 SVG 图标
  float icon_spacing_ = 8.0f;     // 图标与文字的间距

  /** 测量包含图标、间距和文字的最大内容尺寸。 */
  [[nodiscard]] Size measure_content() const override;
};

void IconButton::set_icon(const std::string_view path, const float spacing) {
  if (path.empty()) {
    icon_.reset();
  } else {
    icon_.emplace(path);
    icon_->set_alignment(Alignment::CenterLeft);
  }
  icon_spacing_ = spacing;
  mark_layout_dirty();
}

void IconButton::paint(Canvas *canvas) {
  Button::paint(canvas);
  if (icon_) {
    // 图标使用 currentColor 时跟随按钮当前状态的前景色
    icon_->set_color(style().for_state(state()).foreground);
    canvas->save();
    canvas->clip_rect(local_bounds());
    icon_->draw(canvas);
    canvas->restore();
  }
}

Size IconButton::measure_content() const {
  auto size = Button::measure_content();
  if (!icon_) {
    return size;
  }

  const auto icon_width = icon_->width();
  const auto gap = icon_width > 0.0f && !text().empty() ? icon_spacing_ : 0.0f;
  size.set(size.width + icon_width + gap, size.height);
  for (const auto state :
       { ButtonState::Normal, ButtonState::Hovered, ButtonState::Pressed, ButtonState::Disabled }) {
    const auto &style = this->style().for_state(state);
    size.set(
      size.width,
      std::max(
        size.height,
        icon_->height() + style.padding.top + style.padding.bottom + 2.0f * style.border_width
      )
    );
  }
  return size;
}

void IconButton::layout_children() {
  Button::layout_children();
  if (!icon_) {
    return;
  }

  const auto &style = this->style().for_state(state());
  const auto left = style.padding.left + style.border_width;
  const auto top = style.padding.top + style.border_width;
  const auto height = std::max(0.0f, height_ - top - style.padding.bottom - style.border_width);
  const auto icon_width = icon_->width();
  const auto gap = icon_width > 0.0f && !text().empty() ? icon_spacing_ : 0.0f;
  icon_->update(Rect::make_xywh(left, top, icon_width, height));

  const auto text_x = left + icon_width + gap;
  render_text_.update(
    Rect::make_xywh(
      text_x,
      top,
      std::max(0.0f, width_ - text_x - style.padding.right - style.border_width),
      height
    )
  );
}

} // namespace yuri::ui::components
