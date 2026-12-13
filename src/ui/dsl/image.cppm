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
   * 设置已解码的图片，供多个控件复用；空指针表示不显示内容。
   * @param image 已解码的图片
   */
  ImageNode &&image(yuri::graphics::ImagePtr image) && noexcept;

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
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Image> T>
  ImageNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<yuri::graphics::ImagePtr> image_; // 已解码的图片
  std::optional<std::string> data_;               // 编码的图片数据
  std::optional<float> radius_;                   // 圆角半径
  detail::RefSlot<components::Image> ref_;        // 控件指针回写槽位
};

/** 创建图片节点。 */
ImageNode Image();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ImageNode &&ImageNode::image(yuri::graphics::ImagePtr image) && noexcept {
  image_ = std::move(image);
  data_.reset();
  return std::move(*this);
}

ImageNode &&ImageNode::data(const std::string_view data) && {
  data_.emplace(data);
  image_.reset();
  return std::move(*this);
}

ImageNode &&ImageNode::radius(const float value) && noexcept {
  radius_ = value;
  return std::move(*this);
}

Create ImageNode::take() && {
  return [props = take_props(),
          image = std::move(image_),
          data = std::move(data_),
          radius = radius_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Image(&parent);
    // 设置图片会清空图片控件的期望尺寸，通用属性需在其后应用
    if (data) self->load_from_data(data->data(), data->size());
    if (image) self->set_image(std::move(*image));
    if (radius) self->set_radius(*radius);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

ImageNode Image() {
  return ImageNode();
}

} // namespace yuri::ui::dsl
