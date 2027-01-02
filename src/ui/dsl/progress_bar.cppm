//
// DSL 进度条节点
//

export module yuri.ui.dsl:progress_bar;

import std;
import :base;
import :component;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/**
 * 创建可拖动滑杆，数值由属性驱动，回调仅响应用户操作。
 * @param progress 进度属性或表达式
 * @param changed 处理归一化位置变化的回调
 */
template <Observable Source, std::invocable<float> Callback>
auto Slider(const Source &progress, Callback changed) {
  return Component<components::Slider>()
    .property<&components::Slider::set_value>(progress)
    .template on<&components::Slider::changed>(std::move(changed));
}

/** 进度条节点。 */
class ProgressBarNode final : public NodeBase {
public:
  /**
   * 绑定 progress 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ProgressBarNode &&progress(const Source &source) && {
    bind_property<components::ProgressBar, &components::ProgressBar::set_progress>(source);
    return std::move(*this);
  }

  /**
   * 绑定 fill 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ProgressBarNode &&fill(const Source &source) && {
    bind_property<components::ProgressBar, &components::ProgressBar::set_fill>(source);
    return std::move(*this);
  }

  /** 创建默认进度条节点。 */
  ProgressBarNode() = default;

  /**
   * 设置固定进度。
   * @param value 归一化进度
   */
  ProgressBarNode &&progress(float value) && noexcept;

  /**
   * 设置轨道和填充颜色。
   * @param track 轨道颜色
   * @param fill 填充颜色
   */
  ProgressBarNode &&colors(graphics::Color track, graphics::Color fill) && noexcept;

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
  std::optional<float> progress_;                                     // 固定进度
  std::optional<std::pair<graphics::Color, graphics::Color>> colors_; // 轨道和填充颜色
  detail::RefSlot<components::ProgressBar> ref_;                      // 控件指针回写槽位
};

/** 创建进度条节点。 */
ProgressBarNode ProgressBar();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ProgressBarNode &&ProgressBarNode::progress(const float value) && noexcept {
  unbind_property<&components::ProgressBar::set_progress>();
  progress_ = value;
  return std::move(*this);
}

ProgressBarNode &&
ProgressBarNode::colors(const graphics::Color track, const graphics::Color fill) && noexcept {
  colors_ = std::pair { track, fill };
  return std::move(*this);
}

Create ProgressBarNode::take() && {
  return [props = take_props(), progress = progress_, colors = colors_, ref = std::move(ref_)](
           Widget &parent
         ) mutable {
    auto *const self = new components::ProgressBar(&parent);
    if (colors) {
      self->set_colors(colors->first, colors->second);
    }
    if (progress) {
      self->set_progress(*progress);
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
