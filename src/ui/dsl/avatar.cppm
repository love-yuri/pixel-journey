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
   * 绑定 source 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  AvatarNode &&source(const Source &source) && {
    bind_property<components::Avatar, &components::Avatar::set_image>(source);
    return std::move(*this);
  }

  /**
   * 绑定 fallback 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  AvatarNode &&fallback(const Source &source) && {
    bind_property<components::Avatar, &components::Avatar::set_fallback>(source);
    return std::move(*this);
  }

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
  AvatarNode &&
  colors(graphics::Color ring, graphics::Color background, graphics::Color foreground) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Avatar> T>
  AvatarNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /**
   * 设置图片来源。
   * @param image 已解码图片
   */
  AvatarNode &&source(graphics::ImagePtr image) && {
    unbind_property<&components::Avatar::set_image>();
    image_ = std::move(image);

    return std::move(*this);
  }

  /**
   * 绑定图片来源。
   * @param source 属性或表达式
   */
  template <Observable Source>
  AvatarNode &&image(const Source &source) && {
    return std::move(*this).source(source);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  struct Colors {
    graphics::Color ring;       // 外环颜色
    graphics::Color background; // 占位背景色
    graphics::Color foreground; // 占位文字颜色
  };

  std::optional<graphics::ImagePtr> image_; // 初始图片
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
AvatarNode Avatar(float diameter, float ring_width = 0.f);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

AvatarNode::AvatarNode(const float diameter, const float ring_width) noexcept :
  diameter_(diameter), ring_width_(ring_width) {
}

AvatarNode &&AvatarNode::fallback(const std::string_view text) && {
  unbind_property<&components::Avatar::set_fallback>();
  fallback_.emplace(text);
  return std::move(*this);
}

AvatarNode &&AvatarNode::colors(
  const graphics::Color ring,
  const graphics::Color background,
  const graphics::Color foreground
) && noexcept {
  colors_ = Colors { ring, background, foreground };
  return std::move(*this);
}

Create AvatarNode::take() && {
  return [props = take_props(),
          image = std::move(image_),
          diameter = diameter_,
          ring_width = ring_width_,
          fallback = std::move(fallback_),
          colors = colors_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Avatar(diameter, ring_width, &parent);
    if (image) {
      self->set_image(*image);
    }
    if (fallback) {
      self->set_fallback(*fallback);
    }
    if (colors) {
      self->set_colors(colors->ring, colors->background, colors->foreground);
    }
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

AvatarNode Avatar(const float diameter, const float ring_width) {
  return AvatarNode(diameter, ring_width);
}

} // namespace yuri::ui::dsl
