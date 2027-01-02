export module yuri.ui.dsl:image;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 图片节点，图片来源可选，留空时创建暂无内容的图片控件。 */
class ImageNode final : public NodeBase {
public:
  /**
   * 绑定 source 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ImageNode &&source(const Source &source) && {
    bind_property<components::Image, &components::Image::set_source>(source);
    return std::move(*this);
  }

  /**
   * 绑定 radius 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ImageNode &&radius(const Source &source) && {
    bind_property<components::Image, &components::Image::set_radius>(source);
    return std::move(*this);
  }

  /**
   * 设置已解码的图片，供多个控件复用；空指针表示不显示内容。
   * @param image 已解码的图片
   */
  ImageNode &&image(graphics::ImagePtr image) && noexcept;

  /**
   * 从编码后的图片数据解码，替换已设置的图片。
   * @param data 图片二进制数据
   */
  ImageNode &&data(std::string_view data) &&;

  /**
   * 设置图片圆角。
   * @param value 圆角半径
   */
  ImageNode &&radius(float value) && noexcept;

  /**
   * 设置图片不透明度。
   * @param value 不透明度，范围为 0 到 1
   */
  ImageNode &&opacity(float value) && noexcept;

  /**
   * 绑定图片不透明度。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ImageNode &&opacity(const Source &source) && {
    bind_property<components::Image, &components::Image::set_opacity>(source);
    return std::move(*this);
  }

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Image> T>
  ImageNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /**
   * 设置图片来源。
   * @param image 已解码图片
   */
  ImageNode &&source(graphics::ImagePtr image) && {
    unbind_property<&components::Image::set_source>();
    image_ = std::move(image);
    data_.reset();
    return std::move(*this);
  }

  /**
   * 绑定图片来源。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ImageNode &&image(const Source &source) && {
    return std::move(*this).source(source);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<graphics::ImagePtr> image_; // 已解码的图片
  std::optional<std::string> data_;         // 编码的图片数据
  std::optional<float> radius_;             // 圆角半径
  float opacity_ = 1.f;                     // 图片不透明度
  detail::RefSlot<components::Image> ref_;  // 控件指针回写槽位
};

/** 创建图片节点。 */
ImageNode Image();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ImageNode &&ImageNode::image(graphics::ImagePtr image) && noexcept {
  return std::move(*this).source(std::move(image));
}

ImageNode &&ImageNode::data(const std::string_view data) && {
  unbind_property<&components::Image::set_source>();
  data_.emplace(data);
  image_.reset();
  return std::move(*this);
}

ImageNode &&ImageNode::radius(const float value) && noexcept {
  unbind_property<&components::Image::set_radius>();
  radius_ = value;
  return std::move(*this);
}

ImageNode &&ImageNode::opacity(const float value) && noexcept {
  unbind_property<&components::Image::set_opacity>();
  opacity_ = value;
  return std::move(*this);
}

Create ImageNode::take() && {
  return [props = take_props(),
          image = std::move(image_),
          data = std::move(data_),
          radius = radius_,
          opacity = opacity_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Image(&parent);
    // 设置图片会清空图片控件的期望尺寸，通用属性需在其后应用
    if (data) {
      self->load_from_data(data->data(), data->size());
    }
    if (image) {
      self->set_image(*image);
    }
    if (radius) {
      self->set_radius(*radius);
    }
    self->set_opacity(opacity);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

ImageNode Image() {
  return ImageNode();
}

} // namespace yuri::ui::dsl
