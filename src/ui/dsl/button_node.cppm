export module yuri.ui.dsl:button;

import std;
import :base;
import yuri.ui.widgets;

export namespace ui::dsl {

/** Button 的界面描述节点。 */
class ButtonNode final : public NodeBase<ButtonNode> {
public:
  /** 保存按钮文字和样式变体。 */
  ButtonNode(std::string_view text, widgets::ButtonVariant variant);

  /**
   * 将点击事件连接到对象的成员函数。
   * @tparam fn 成员函数指针
   * @tparam T 接收对象的类型
   * @param obj 接收对象，须在连接存续期间有效
   */
  template <auto fn, typename T>
  ButtonNode &on_click(T *obj) {
    callbacks_.emplace_back([obj] {
      std::invoke(fn, obj);
    });
    return *this;
  }

  /** 设置按钮是否允许交互。 */
  ButtonNode &enabled(bool enabled) noexcept;

  /** 消费构建器并返回描述节点。 */
  Element take();

private:
  std::string text_;                                       // 按钮文字
  widgets::ButtonVariant variant_;                         // 样式变体
  std::optional<bool> enabled_;                            // 是否允许交互
  std::vector<std::move_only_function<void()>> callbacks_; // 点击回调
};

/** 创建指定变体的按钮节点。 */
ButtonNode
Button(std::string_view text, widgets::ButtonVariant variant = widgets::ButtonVariant::Default);

/** 创建主操作按钮节点。 */
ButtonNode PrimaryButton(std::string_view text);

/** 创建次操作按钮节点。 */
ButtonNode SecondaryButton(std::string_view text);

} // namespace ui::dsl

namespace ui::dsl {

using widgets::ButtonVariant;

ButtonNode::ButtonNode(const std::string_view text, const ButtonVariant variant) :
  text_(text), variant_(variant) {
}

ButtonNode &ButtonNode::enabled(const bool enabled) noexcept {
  enabled_ = enabled;
  return *this;
}

Element ButtonNode::take() {
  auto factory = [text = std::move(text_),
                  variant = variant_,
                  enabled = enabled_,
                  callbacks = std::move(callbacks_)](const MountContext &ctx) mutable {
    auto *const button = new widgets::Button(text, ctx.parent);
    if (variant != ButtonVariant::Default) button->set_variant(variant);
    if (enabled) button->set_enabled(*enabled);
    for (auto &callback : callbacks) {
      ctx.scope.store(button->clicked.connect(std::move(callback)));
    }
    return button;
  };
  return make_element("Button", std::move(factory));
}

ButtonNode Button(const std::string_view text, const ButtonVariant variant) {
  return ButtonNode(text, variant);
}

ButtonNode PrimaryButton(const std::string_view text) {
  return ButtonNode(text, ButtonVariant::Primary);
}

ButtonNode SecondaryButton(const std::string_view text) {
  return ButtonNode(text, ButtonVariant::Default);
}

} // namespace ui::dsl
