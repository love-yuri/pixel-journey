//
// DSL 进度条节点
//

export module yuri.ui.dsl:progress_bar;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 进度条节点。 */
class ProgressBarNode final : public NodeBase {
public:
  /** 创建默认进度条节点。 */
  ProgressBarNode() = default;

  /**
   * 设置固定进度。
   * @param value 归一化进度
   */
  ProgressBarNode &&progress(float value) && noexcept;

  /**
   * 把进度绑定到属性。
   * @param property 归一化进度属性，生命周期须长于控件
   */
  ProgressBarNode &&progress(Property<float> &property) && noexcept;

  /**
   * 设置轨道和填充颜色。
   * @param track 轨道颜色
   * @param fill 填充颜色
   */
  ProgressBarNode &&colors(yuri::graphics::Color track, yuri::graphics::Color fill) && noexcept;

  /**
   * 把填充颜色绑定到属性，轨道颜色沿用 colors 或默认值。
   * @param property 填充颜色属性，生命周期须长于控件
   */
  ProgressBarNode &&fill(Property<yuri::graphics::Color> &property) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::ProgressBar> T>
  ProgressBarNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::optional<float> progress_;                                                 // 固定进度
  Property<float> *progress_binding_ = nullptr;                                   // 进度属性
  std::optional<std::pair<yuri::graphics::Color, yuri::graphics::Color>> colors_; // 轨道和填充颜色
  Property<yuri::graphics::Color> *fill_binding_ = nullptr;                       // 填充颜色属性
  detail::RefSlot<components::ProgressBar> ref_; // 控件指针回写槽位
};

/** 创建进度条节点。 */
ProgressBarNode ProgressBar();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ProgressBarNode &&ProgressBarNode::progress(const float value) && noexcept {
  progress_ = value;
  progress_binding_ = nullptr;
  return std::move(*this);
}

ProgressBarNode &&ProgressBarNode::progress(Property<float> &property) && noexcept {
  progress_binding_ = &property;
  progress_.reset();
  return std::move(*this);
}

ProgressBarNode &&ProgressBarNode::colors(
  const yuri::graphics::Color track,
  const yuri::graphics::Color fill
) && noexcept {
  colors_ = std::pair { track, fill };
  return std::move(*this);
}

ProgressBarNode &&ProgressBarNode::fill(Property<yuri::graphics::Color> &property) && noexcept {
  fill_binding_ = &property;
  return std::move(*this);
}

Create ProgressBarNode::take() && {
  return [props = take_props(),
          progress = progress_,
          progress_binding = progress_binding_,
          colors = colors_,
          fill_binding = fill_binding_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::ProgressBar(&parent);
    const auto track = colors ? colors->first : 0xffe4e8ef;
    if (colors) self->set_colors(colors->first, colors->second);
    if (progress) self->set_progress(*progress);
    if (progress_binding) {
      self->bind(*progress_binding, [self](const float value) {
        self->set_progress(value);
      });
    }
    if (fill_binding) {
      self->bind(*fill_binding, [self, track](const yuri::graphics::Color color) {
        self->set_colors(track, color);
      });
    }
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

ProgressBarNode ProgressBar() {
  return ProgressBarNode();
}

} // namespace yuri::ui::dsl
