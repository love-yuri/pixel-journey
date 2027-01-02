//
// DSL 折线趋势节点
//

export module yuri.ui.dsl:sparkline;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 折线趋势节点。 */
class SparklineNode final : public NodeBase {
public:
  /**
   * 绑定 samples 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  SparklineNode &&samples(const Source &source) && {
    bind_property<components::Sparkline, &components::Sparkline::set_samples>(source);
    return std::move(*this);
  }

  /**
   * 绑定 reference 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  SparklineNode &&reference(const Source &source) && {
    bind_property<components::Sparkline, &components::Sparkline::set_reference>(source);
    return std::move(*this);
  }

  /**
   * 绑定 min_scale 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  SparklineNode &&min_scale(const Source &source) && {
    bind_property<components::Sparkline, &components::Sparkline::set_min_scale>(source);
    return std::move(*this);
  }

  /** 创建默认折线趋势节点。 */
  SparklineNode() = default;

  /**
   * 设置参考线数值。
   * @param value 参考线数值，负值表示不绘制
   */
  SparklineNode &&reference(float value) && noexcept;

  /**
   * 设置纵轴最小上限。
   * @param value 正数上限
   */
  SparklineNode &&min_scale(float value) && noexcept;

  /**
   * 设置曲线、填充、网格和参考线颜色。
   * @param line 曲线颜色
   * @param fill 填充颜色
   * @param grid 网格颜色
   * @param reference 参考线颜色
   */
  SparklineNode &&colors(
    graphics::Color line,
    graphics::Color fill,
    graphics::Color grid,
    graphics::Color reference
  ) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Sparkline> T>
  SparklineNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  struct Colors {
    graphics::Color line;      // 曲线颜色
    graphics::Color fill;      // 填充颜色
    graphics::Color grid;      // 网格颜色
    graphics::Color reference; // 参考线颜色
  };

  std::optional<float> reference_;             // 参考线数值
  std::optional<float> min_scale_;             // 纵轴最小上限
  std::optional<Colors> colors_;               // 颜色
  detail::RefSlot<components::Sparkline> ref_; // 控件指针回写槽位
};

/** 创建折线趋势节点。 */
SparklineNode Sparkline();

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

SparklineNode &&SparklineNode::reference(const float value) && noexcept {
  unbind_property<&components::Sparkline::set_reference>();
  reference_ = value;
  return std::move(*this);
}

SparklineNode &&SparklineNode::min_scale(const float value) && noexcept {
  unbind_property<&components::Sparkline::set_min_scale>();
  min_scale_ = value;
  return std::move(*this);
}

SparklineNode &&SparklineNode::colors(
  const graphics::Color line,
  const graphics::Color fill,
  const graphics::Color grid,
  const graphics::Color reference
) && noexcept {
  colors_ = Colors { line, fill, grid, reference };
  return std::move(*this);
}

Create SparklineNode::take() && {
  return [props = take_props(),
          reference = reference_,
          min_scale = min_scale_,
          colors = colors_,
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Sparkline(&parent);
    if (colors) {
      self->set_colors(colors->line, colors->fill, colors->grid, colors->reference);
    }
    if (reference) {
      self->set_reference(*reference);
    }
    if (min_scale) {
      self->set_min_scale(*min_scale);
    }
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

SparklineNode Sparkline() {
  return SparklineNode();
}

} // namespace yuri::ui::dsl
