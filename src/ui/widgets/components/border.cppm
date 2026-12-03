export module yuri.ui.widgets:border;

import std;
import :base;
import :themed;
import yuri.ui.layout.core;
import yuri.ui.render;
import yuri.ui.theme;
import yuri.skia.resource;

using namespace skia;
using namespace ui::layout;
using namespace ui::render;
using namespace ui::theme;

namespace {

/** 在 Border 的内边距区域中排列唯一的子控件。 */
class BorderLayout final : public Layout<ui::widgets::Widget> {
public:
  /**
   * 从内容区域左上角排列子控件，扣除外边距后应用尺寸约束。
   * @param parent 拥有此布局的 Border 控件
   */
  void apply(ui::widgets::Widget &parent) const override;

  /**
   * 测量唯一可见子控件的占用尺寸。
   * @param parent 拥有此布局的 Border 控件
   * @return 包含子控件外边距的期望尺寸
   */
  [[nodiscard]] SkSize measure(const ui::widgets::Widget &parent) const override;
};

} // namespace

export namespace ui::widgets {

/** 卡片样式。 */
struct CardStyle {
  SkColor background = 0; // 背景颜色
  float radius = 0.0f;    // 圆角
  Insets padding {};      // 内边距
};

/** 卡片样式变体。 */
enum class CardVariant : unsigned char {
  Card,  // 资料卡
  Inset, // 内嵌信息
};

/** 提供背景、统一圆角和内边距的单子控件容器。 */
class Border : public Widget, public Themed<Border, CardStyle> {
public:
  /**
   * 创建背景透明、圆角和内边距均为零的容器。
   * @param parent 父控件
   */
  explicit Border(Widget *parent = nullptr);

  /** 获取背景颜色。 */
  [[nodiscard]] SkColor bg() const noexcept {
    return render_bg_.color();
  }

  /**
   * 设置背景颜色（逃生口）；样式来源切换为 Custom。
   * @param color 背景颜色，支持透明度
   */
  void set_background(SkColor color) noexcept;

  /** 获取统一的圆角半径。 */
  [[nodiscard]] float radius() const noexcept {
    return radius_;
  }

  /**
   * 设置背景的圆角半径，不裁剪子控件（逃生口）；样式来源切换为 Custom。
   * @param radius 非负且有限的圆角半径
   */
  void set_radius(float radius) noexcept;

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
    return children_.empty() ? nullptr : children_.front();
  }

  /** 获取扣除内边距后的本地内容区域，宽高最小为零。 */
  [[nodiscard]] SkRect content_bounds() const noexcept;

  /**
   * 添加唯一的子控件，沿用 Widget 的子控件所有权规则。
   * @param widget 非空的子控件指针
   * @throws std::logic_error 已有子控件时拒绝添加第二个子控件
   */
  void add_widget(Widget *widget) override;

  /**
   * 绘制背景，子控件由 Widget 按布局后的坐标绘制。
   * @param canvas 目标画布
   */
  void paint(SkCanvas *canvas) override;

  /** 更新背景区域，并通过内部布局排列和更新子控件。 */
  void layout_children() override;

protected:
  /** 测量唯一子控件的期望尺寸和外边距，并加上容器内边距。 */
  [[nodiscard]] SkSize measure_content() const override;

private:
  SkColor bg_ = skia_colors::transparent;   // 背景颜色
  float radius_ = 0.0f;                     // 统一圆角半径
  Insets padding_;                          // 四边内边距
  CardVariant variant_ = CardVariant::Card; // 卡片样式变体
  RenderBackground render_bg_ {};           // 背景绘制节点
};

Border::Border(Widget *parent) : Widget(parent) {
  render_bg_.radius = &radius_;
  set_layout(new BorderLayout());
}

void Border::set_background(const SkColor color) noexcept {
  mark_custom();
  bg_ = color;
  render_bg_.set_color(color);
}

void Border::set_radius(const float radius) noexcept {
  mark_custom();
  radius_ = radius;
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
  const auto &colors = theme.colors;
  const auto &metrics = theme.metrics;
  switch (variant_) {
    case CardVariant::Card:
      return {
      colors.card,
      metrics.radius_card,
      metrics.pad_card,
    };
    case CardVariant::Inset:
      return {
      colors.inset,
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

SkRect Border::content_bounds() const noexcept {
  return SkRect::MakeXYWH(
    padding_.left,
    padding_.top,
    std::max(0.0f, width_ - padding_.left - padding_.right),
    std::max(0.0f, height_ - padding_.top - padding_.bottom)
  );
}

void Border::add_widget(Widget *widget) {
  if (widget == nullptr) {
    return;
  }

  if (!children_.empty()) {
    throw std::logic_error("Border 只能包含一个子控件，请使用带布局的 Widget 容纳多个控件。");
  }

  Widget::add_widget(widget);
  mark_layout_dirty(LayoutDirty::Children);
}

void Border::paint(SkCanvas *canvas) {
  render_bg_.draw(canvas);
}

void Border::layout_children() {
  render_bg_.update(local_bounds());
  Widget::layout_children();
}

SkSize Border::measure_content() const {
  const auto content = Widget::measure_content();
  return SkSize::Make(
    content.width() + padding_.left + padding_.right,
    content.height() + padding_.top + padding_.bottom
  );
}

} // namespace ui::widgets

namespace {

void BorderLayout::apply(ui::widgets::Widget &parent) const {
  const auto &border = static_cast<const ui::widgets::Border &>(parent);
  auto *const child = border.child();
  if (child == nullptr || !child->visible()) return;

  const auto area = border.content_bounds();
  const auto margin = child->margin();
  const auto &constraints = child->size_constraints();
  const auto x = area.x() + margin.left;
  const auto y = area.y() + margin.top;
  const auto width = constraints.clamp_width(area.width() - margin.left - margin.right);
  const auto height = constraints.clamp_height(area.height() - margin.top - margin.bottom);
  child->apply_layout_geometry(SkRect::MakeXYWH(x, y, width, height));
}

SkSize BorderLayout::measure(const ui::widgets::Widget &parent) const {
  const auto *const child = static_cast<const ui::widgets::Border &>(parent).child();
  if (child == nullptr || !child->visible()) return SkSize::MakeEmpty();

  const auto desired = child->desired_size();
  const auto margin = child->margin();
  const auto &constraints = child->size_constraints();
  return SkSize::Make(
    std::max(0.f, constraints.clamp_width(desired.width()) + margin.left + margin.right),
    std::max(0.f, constraints.clamp_height(desired.height()) + margin.top + margin.bottom)
  );
}

} // namespace
