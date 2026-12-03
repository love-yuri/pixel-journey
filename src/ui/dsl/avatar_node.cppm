export module yuri.ui.dsl:avatar;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.widgets;

export namespace ui::dsl {

/** Avatar 的界面描述节点。 */
class AvatarNode final : public NodeBase<AvatarNode> {
public:
  /** 设置头像直径与外环宽度。 */
  AvatarNode(float diameter, float ring_width) noexcept;

  /** 设置图片缺失时的占位文字。 */
  AvatarNode &fallback(std::string_view text);

  /** 设置外环、占位背景与占位文字颜色。 */
  AvatarNode &
  colors(skia::SkColor ring, skia::SkColor background, skia::SkColor foreground) noexcept;

  /** 消费构建器并返回描述节点。 */
  Element take();

private:
  struct Colors {
    skia::SkColor ring;       // 外环颜色
    skia::SkColor background; // 占位背景色
    skia::SkColor foreground; // 占位文字颜色
  };

  float diameter_;                      // 头像直径
  float ring_width_;                    // 外环宽度
  std::optional<std::string> fallback_; // 占位文字
  std::optional<Colors> colors_;        // 覆盖颜色
};

/** 创建头像节点。 */
AvatarNode Avatar(float diameter, float ring_width);

} // namespace ui::dsl

namespace ui::dsl {

AvatarNode::AvatarNode(const float diameter, const float ring_width) noexcept :
  diameter_(diameter), ring_width_(ring_width) {
}

AvatarNode &AvatarNode::fallback(const std::string_view text) {
  fallback_.emplace(text);
  return *this;
}

AvatarNode &AvatarNode::colors(
  const skia::SkColor ring,
  const skia::SkColor background,
  const skia::SkColor foreground
) noexcept {
  colors_ = Colors { ring, background, foreground };
  return *this;
}

Element AvatarNode::take() {
  auto factory = [diameter = diameter_,
                  ring_width = ring_width_,
                  fallback = std::move(fallback_),
                  colors = colors_](const MountContext &ctx) {
    auto *const avatar = new widgets::Avatar(diameter, ring_width, ctx.parent);
    if (fallback) avatar->set_fallback(*fallback);
    if (colors) avatar->set_colors(colors->ring, colors->background, colors->foreground);
    return avatar;
  };
  return make_element("Avatar", std::move(factory));
}

AvatarNode Avatar(const float diameter, const float ring_width) {
  return AvatarNode(diameter, ring_width);
}

} // namespace ui::dsl
