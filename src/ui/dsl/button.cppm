export module yuri.ui.dsl:button;

import std;
import :base;
import yuri.core;
import yuri.ui.components;
import yuri.ui.layout;

export namespace yuri::ui::dsl {

/** 按钮节点。 */
class ButtonNode final : public NodeBase {
public:
  /**
   * 绑定 text 属性。
   * @param source 属性或表达式
   */
  template <Observable Source>
  ButtonNode &&text(const Source &source) && {
    bind_property<components::Button, &components::Button::set_text>(source);
    return std::move(*this);
  }

  /**
   * 设置固定文字。
   * @param text 按钮标题
   */
  ButtonNode &&text(const std::string_view text) && {
    unbind_property<&components::Button::set_text>();
    text_ = text;
    return std::move(*this);
  }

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
   * 设置复合内容，使用按钮本身的命中、状态和点击信号。
   * @param child 内容节点
   */
  template <Buildable Child>
  ButtonNode &&content(Child &&child) && {
    content_ = detail::to_create(std::forward<Child>(child));
    return std::move(*this);
  }

  /**
   * 设置按钮四态外观。
   * @param styles 按钮样式
   */
  ButtonNode &&style(const components::ButtonStyles &styles) && {
    styles_ = styles;
    return std::move(*this);
  }

  /**
   * 设置图标路径。
   * @param path SVG 文件
   */
  ButtonNode &&icon(std::string_view path) && {
    icon_.emplace(path);
    return std::move(*this);
  }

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
  std::string text_;                                                        // 按钮文字
  components::ButtonVariant variant_;                                       // 样式变体
  Create content_;                                                          // 复合内容
  std::optional<components::ButtonStyles> styles_;                          // 按钮外观
  std::optional<std::string> icon_;                                         // 图标路径
  std::vector<std::shared_ptr<std::move_only_function<void()>>> callbacks_; // 点击回调
  detail::RefSlot<components::Button> ref_;                                 // 控件指针回写槽位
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
 * 创建文字随属性更新的按钮。
 * @param source 文字来源
 * @param variant 按钮变体
 */
template <Observable S>
ButtonNode Button(
  const S &source,
  const components::ButtonVariant variant = components::ButtonVariant::Default
) {
  return ButtonNode("", variant).text(source);
}

/**
 * 创建次操作按钮节点。
 * @param text 按钮文字
 */
ButtonNode SecondaryButton(std::string_view text);

/**
 * 创建图标按钮。
 * @param path SVG 文件
 */
ButtonNode IconButton(const std::string_view path) {
  return Button("").icon(path);
}

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

ButtonNode::ButtonNode(const std::string_view text, const components::ButtonVariant variant) :
  text_(text), variant_(variant) {
}

ButtonNode &&ButtonNode::on_click(std::move_only_function<void()> callback) && {
  callbacks_.push_back(std::make_shared<std::move_only_function<void()>>(std::move(callback)));
  return std::move(*this);
}

Create ButtonNode::take() && {
  return [props = take_props(),
          text = std::move(text_),
          variant = variant_,
          content = std::move(content_),
          styles = styles_,
          icon = std::move(icon_),
          callbacks = std::move(callbacks_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self =
      icon ? new components::IconButton(text, &parent) : new components::Button(text, &parent);
    if (icon) {
      static_cast<components::IconButton *>(self)->set_icon(*icon);
    }
    if (variant != components::ButtonVariant::Default) {
      self->set_variant(variant);
    }
    if (styles) {
      self->set_style(*styles);
    }
    if (content) {
      self->set_layout(new layout::LayersLayout());
      content(*self);
    }
    props.apply(*self);
    for (auto &callback : callbacks) {
      self->connect(self->clicked, [callback] {
        (*callback)();
      });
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
