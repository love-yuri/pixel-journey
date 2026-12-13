export module yuri.ui.dsl:avatar;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 头像节点。 */
class AvatarNode final : public NodeBase {
public:
  /**
   * 设置头像尺寸。
   * @param diameter 头像直径
   * @param ring_width 外环宽度
   */
  AvatarNode(float diameter, float ring_width) noexcept;

  /**
   * 设置图片缺失时的占位文字。
   * @param text 占位文字
   */
  AvatarNode &&fallback(std::string_view text) &&;

  /**
   * 覆盖头像颜色。
   * @param ring 外环颜色
   * @param background 占位背景色
   * @param foreground 占位文字颜色
   */
  AvatarNode &&colors(
    yuri::graphics::Color ring,
    yuri::graphics::Color background,
    yuri::graphics::Color foreground
  ) && noexcept;

  /**
   * 把头像图片绑定到图片属性，空图片时显示占位文字。
   * @param property 属性来源，生命周期须长于控件
   */
  AvatarNode &&image(Property<yuri::graphics::ImagePtr> &property) &&;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Avatar> T>
  AvatarNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  struct Colors {
    yuri::graphics::Color ring;       // 外环颜色
    yuri::graphics::Color background; // 占位背景色
    yuri::graphics::Color foreground; // 占位文字颜色
  };

  float diameter_;                          // 头像直径
  float ring_width_;                        // 外环宽度
  std::optional<std::string> fallback_;     // 占位文字
  std::optional<Colors> colors_;            // 覆盖颜色
  detail::RefSlot<components::Avatar> ref_; // 控件指针回写槽位
};

/**
 * 创建头像节点。
 * @param diameter 头像直径
 * @param ring_width 外环宽度
 */
AvatarNode Avatar(float diameter, float ring_width);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

AvatarNode::AvatarNode(const float diameter, const float ring_width) noexcept :
  diameter_(diameter), ring_width_(ring_width) {
}

AvatarNode &&AvatarNode::fallback(const std::string_view text) && {
  fallback_.emplace(text);
  return std::move(*this);
}

AvatarNode &&AvatarNode::colors(
  const yuri::graphics::Color ring,
  const yuri::graphics::Color background,
  const yuri::graphics::Color foreground
) && noexcept {
  colors_ = Colors { ring, background, foreground };
  return std::move(*this);
}

AvatarNode &&AvatarNode::image(Property<yuri::graphics::ImagePtr> &property) && {
  return std::move(*this).bind([&property](Widget &widget) {
    const auto ptr = static_cast<components::Avatar *>(&widget);
    auto ref =
      function_ref<void(yuri::graphics::ImagePtr)>::from<&components::Avatar::set_image>(ptr);
    return property.bind(ref);
  });
}

Create AvatarNode::take() && {
  return [props = take_props(),
          diameter = diameter_,
          ring_width = ring_width_,
          fallback = std::move(fallback_),
          colors = colors_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Avatar(diameter, ring_width, &parent);
    if (fallback) self->set_fallback(*fallback);
    if (colors) self->set_colors(colors->ring, colors->background, colors->foreground);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

AvatarNode Avatar(const float diameter, const float ring_width) {
  return AvatarNode(diameter, ring_width);
}

} // namespace yuri::ui::dsl
