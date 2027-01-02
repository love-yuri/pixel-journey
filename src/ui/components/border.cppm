export module yuri.ui.components:border;

import std;
import yuri.ui.core;
import yuri.ui.layout.core;
import yuri.ui.layout;
import yuri.ui.render;
import yuri.ui.theme;
import yuri.graphics;

using namespace yuri::graphics;
using namespace yuri::ui::layout;
using namespace yuri::ui::render;
using namespace yuri::ui::theme;

/** 在 Border 的内边距区域中排列唯一的子控件。 */
class BorderLayout final : public Layout<yuri::ui::Widget> {
public:
  /**
   * 在内边距区域中按子控件的约束和对齐方式排列。
   * @param parent 拥有此布局的 Border 控件
   */
  void apply(yuri::ui::Widget &parent) const override;

  /**
   * 测量唯一可见子控件的占用尺寸。
   * @param parent 拥有此布局的 Border 控件
   * @return 包含子控件外边距的期望尺寸
   */
  [[nodiscard]] Size measure(const yuri::ui::Widget &parent) const override;
};

export namespace yuri::ui::components {

/** 卡片样式。 */
struct CardStyle {
  Color background = 0; // 背景颜色
  float radius = 0.0f;  // 圆角
  Insets padding;       // 内边距
};

/** 卡片样式变体。 */
enum class CardVariant : unsigned char {
  Card,  // 资料卡
  Inset, // 内嵌信息
};

/** 提供背景、统一圆角和内边距的单子控件容器。 */
class Border : public TransformWidget<>, public Themed<Border, CardStyle> {
public:
  /**
   * 创建背景透明、圆角和内边距均为零的容器。
   * @param parent 父控件
   */
  explicit Border(Widget *parent = nullptr);

  /** 获取背景颜色。 */
  [[nodiscard]] Color bg() const noexcept {
    return render_bg_.color();
  }

  /**
   * 设置背景颜色（逃生口）；样式来源切换为 Custom。
   * @param color 背景颜色，支持透明度
   */
  void set_background(Color color) noexcept;

  /** 获取统一的圆角半径。 */
  [[nodiscard]] float radius() const noexcept {
    return radius_;
  }

  /**
   * 设置背景的圆角半径，不裁剪子控件（逃生口）；样式来源切换为 Custom。
   * @param radius 非负且有限的圆角半径
   */
  void set_radius(float radius) noexcept;

  /** 获取边框颜色。 */
  [[nodiscard]] Color border_color() const noexcept {
    return border_color_;
  }

  /** 获取边框宽度。 */
  [[nodiscard]] float border_width() const noexcept {
    return border_width_;
  }

  /**
   * 设置边框颜色和宽度；样式来源切换为 Custom。
   * @param color 边框颜色
   * @param width 非负的边框宽度，0 表示不绘制边框
   */
  void set_border(Color color, float width) noexcept;

  /** 获取四边内边距。 */
  [[nodiscard]] Insets padding() const noexcept {
    return padding_;
  }

  /**
   * 设置四边相同的内边距，并触发重新布局。
   * @param padding 非负且有限的四边内边距
   */
  void set_padding(float padding) noexcept;

  /**
   * 设置各边内边距，并触发重新布局（逃生口）；样式来源切换为 Custom。
   * @param padding 各边均非负且有限的内边距
   */
  void set_padding(const Insets &padding) noexcept;

  /**
   * 设置卡片样式变体并按当前主题重建样式，样式来源切换为 Themed。
   * @param variant 卡片样式变体
   */
  void set_variant(CardVariant variant);

  /** 获取当前卡片样式变体。 */
  [[nodiscard]] CardVariant variant() const noexcept {
    return variant_;
  }

  /**
   * 生成主题卡片样式，供 Themed 混入使用。
   * @param theme 主题令牌来源
   * @return 卡片样式
   */
  [[nodiscard]] CardStyle make_style(const Theme &theme) const;

  /** 应用样式快照到背景、圆角和内边距。 */
  void on_style_changed();

  /** 获取唯一的子控件，没有内容时返回空指针。 */
  [[nodiscard]] Widget *child() const noexcept {
    for (auto *child : children_) {
      if (child->visible()) {
        return child;
      }
    }
    return nullptr;
  }

  /** 获取扣除内边距后的本地内容区域，宽高最小为零。 */
  [[nodiscard]] Rect content_bounds() const noexcept;

  /**
   * 绘制背景，子控件由 Widget 按布局后的坐标绘制。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override;

  /**
   * 按边框圆角裁剪内容，并在子控件上方绘制描边。
   * @param enabled 是否启用圆角裁剪
   */
  void set_clip_content(const bool enabled) {
    clip_content_ = enabled;
    request_repaint();
  }

  /** 更新背景区域，并通过内部布局排列和更新子控件。 */
  void layout_children() override;

protected:
  /**
   * 在变换后裁剪卡片，并在子控件上方绘制描边。
   * @param canvas 当前画布
   */
  void render_local(Canvas *canvas) override;

  /** 测量唯一子控件的期望尺寸和外边距，并加上容器内边距。 */
  [[nodiscard]] Size measure_content() const override;

private:
  Color bg_ = colors::transparent;           // 背景颜色
  float radius_ = 0.0f;                      // 统一圆角半径
  Insets padding_;                           // 四边内边距
  CardVariant variant_ = CardVariant::Card;  // 卡片样式变体
  Color border_color_ = colors::transparent; // 边框颜色
  float border_width_ = 0.0f;                // 边框宽度
  RenderBackground render_bg_ {};            // 背景绘制节点
  RenderBorder render_border_ {};            // 边框绘制节点
  bool clip_content_ = false;                // 是否裁剪子树
};

Border::Border(Widget *parent) : TransformWidget(parent) {
  render_bg_.radius = &radius_;
  render_border_.radius = &radius_;
  render_border_.setColor(border_color_);
  render_border_.setWidth(border_width_);
  set_layout(new BorderLayout());
}

void Border::set_background(const Color color) noexcept {
  mark_custom();
  bg_ = color;
  render_bg_.set_color(color);
  request_repaint();
}

void Border::set_radius(const float radius) noexcept {
  mark_custom();
  radius_ = radius;
  request_repaint();
}

void Border::set_border(const Color color, const float width) noexcept {
  mark_custom();
  border_color_ = color;
  border_width_ = std::max(0.0f, width);
  render_border_.setColor(border_color_);
  render_border_.setWidth(border_width_);
  request_repaint();
}

void Border::set_padding(const float padding) noexcept {
  set_padding(Insets(padding));
}

void Border::set_padding(const Insets &padding) noexcept {
  mark_custom();
  padding_ = padding;
  mark_layout_dirty();
}

void Border::set_variant(const CardVariant variant) {
  variant_ = variant;
  source_ = StyleSource::Themed;
  restyle();
}

CardStyle Border::make_style(const Theme &theme) const {
  const auto &theme_colors = theme.colors;
  const auto &metrics = theme.metrics;
  switch (variant_) {
    case CardVariant::Card:
      return {
        theme_colors.card,
        metrics.radius_card,
        metrics.pad_card,
      };
    case CardVariant::Inset:
      return {
        theme_colors.inset,
        metrics.radius_inset,
        metrics.pad_inset,
      };
  }
  return {};
}

void Border::on_style_changed() {
  bg_ = style_.background;
  render_bg_.set_color(bg_);
  radius_ = style_.radius;
  padding_ = style_.padding;
  mark_layout_dirty();
}

Rect Border::content_bounds() const noexcept {
  return Rect::make_xywh(
    padding_.left,
    padding_.top,
    std::max(0.0f, width_ - padding_.left - padding_.right),
    std::max(0.0f, height_ - padding_.top - padding_.bottom)
  );
}

void Border::paint(Canvas *canvas) {
  render_bg_.draw(canvas);
  if (!clip_content_) {
    render_border_.draw(canvas);
  }
}

void Border::render_local(Canvas *canvas) {
  if (clip_content_) {
    canvas->clip_rrect(RRect::make_rect_xy(local_bounds(), radius_, radius_));
  }
  paint_subtree(canvas);
  if (clip_content_) {
    render_border_.draw(canvas);
  }
}

void Border::layout_children() {
  render_bg_.update(local_bounds());
  render_border_.update(local_bounds());
  Widget::layout_children();
}

Size Border::measure_content() const {
  const auto content = Widget::measure_content();
  return Size::make(
    content.width + padding_.left + padding_.right, content.height + padding_.top + padding_.bottom
  );
}

} // namespace yuri::ui::components

void BorderLayout::apply(yuri::ui::Widget &parent) const {
  const auto &border = static_cast<const yuri::ui::components::Border &>(parent);
  auto *const child = border.child();
  if (child == nullptr || !child->visible()) {
    return;
  }

  LayersLayout::arrange(border.content_bounds(), child);
}

Size BorderLayout::measure(const yuri::ui::Widget &parent) const {
  const auto *const child = static_cast<const yuri::ui::components::Border &>(parent).child();
  if (child == nullptr || !child->visible()) {
    return Size::make_empty();
  }

  const auto desired = child->desired_size();
  const auto margin = child->margin();
  const auto &constraints = child->size_constraints();
  return Size::make(
    std::max(0.f, constraints.clamp_width(desired.width) + margin.left + margin.right),
    std::max(0.f, constraints.clamp_height(desired.height) + margin.top + margin.bottom)
  );
}
