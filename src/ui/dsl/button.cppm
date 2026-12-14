export module yuri.ui.dsl:button;

import std;
import :base;
import yuri.core;
import yuri.ui.components;

export namespace yuri::ui::dsl {

/** 按钮节点。 */
class ButtonNode final : public NodeBase {
public:
  /**
   * 保存按钮文字和样式变体。
   * @param text 按钮文字
   * @param variant 按钮的样式变体
   */
  ButtonNode(std::string_view text, components::ButtonVariant variant);

  /**
   * 将点击事件连接到对象的成员函数。
   * @tparam fn 成员函数指针
   * @tparam T 接收对象的类型
   * @param obj 接收对象，须在连接存续期间有效
   */
  template <auto fn, typename T>
    requires std::invocable<decltype(fn), T *>
  ButtonNode &&on_click(T *obj) && {
    return std::move(*this).on_click([obj] {
      std::invoke(fn, obj);
    });
  }

  /**
   * 保存点击回调，由新建按钮管理连接的生命周期。
   * @param callback 点击回调
   */
  ButtonNode &&on_click(std::move_only_function<void()> callback) &&;

  /**
   * 设置按钮是否允许交互。
   * @param value 是否允许交互
   */
  ButtonNode &&enabled(bool value) && noexcept;

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   */
  template <detail::RefTarget<components::Button> T>
  ButtonNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  std::string text_;                                       // 按钮文字
  components::ButtonVariant variant_;                      // 样式变体
  std::optional<bool> enabled_;                            // 是否允许交互
  std::vector<std::move_only_function<void()>> callbacks_; // 点击回调
  detail::RefSlot<components::Button> ref_;                // 控件指针回写槽位
};

/**
 * 创建指定变体的按钮节点。
 * @param text 按钮文字
 * @param variant 按钮的样式变体
 */
ButtonNode Button(
  std::string_view text,
  components::ButtonVariant variant = components::ButtonVariant::Default
);

/**
 * 创建主操作按钮节点。
 * @param text 按钮文字
 */
ButtonNode PrimaryButton(std::string_view text);

/**
 * 创建次操作按钮节点。
 * @param text 按钮文字
 */
ButtonNode SecondaryButton(std::string_view text);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ButtonNode::ButtonNode(const std::string_view text, const components::ButtonVariant variant) :
  text_(text), variant_(variant) {
}

ButtonNode &&ButtonNode::on_click(std::move_only_function<void()> callback) && {
  callbacks_.push_back(std::move(callback));
  return std::move(*this);
}

ButtonNode &&ButtonNode::enabled(const bool value) && noexcept {
  enabled_ = value;
  return std::move(*this);
}

Create ButtonNode::take() && {
  return [props = take_props(),
          text = std::move(text_),
          variant = variant_,
          enabled = enabled_,
          callbacks = std::move(callbacks_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = new components::Button(text, &parent);
    if (variant != components::ButtonVariant::Default) self->set_variant(variant);
    if (enabled) self->set_enabled(*enabled);
    props.apply(*self);
    for (auto &callback : callbacks) {
      self->connect(self->clicked, std::move(callback));
    }
    ref.assign(self);
    return self;
  };
}

ButtonNode Button(const std::string_view text, const components::ButtonVariant variant) {
  return ButtonNode(text, variant);
}

ButtonNode PrimaryButton(const std::string_view text) {
  return ButtonNode(text, components::ButtonVariant::Primary);
}

ButtonNode SecondaryButton(const std::string_view text) {
  return ButtonNode(text, components::ButtonVariant::Default);
}

} // namespace yuri::ui::dsl
