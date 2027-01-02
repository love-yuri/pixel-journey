export module yuri.ui.dsl:component;

import std;
import yuri.compat;
import :base;
import yuri.ui.core;

export namespace yuri::ui::dsl {

/** 保留控件类型的通用组件节点。 */
template <std::derived_from<Widget> W>
class ComponentNode final : public NodeBase {
public:
  /**
   * 保存可重复调用的控件工厂。
   * @param create 构造函数适配器
   */
  explicit ComponentNode(Create create) : create_(std::move(create)) {
  }

  /**
   * 追加强类型配置。
   * @param fn 挂载时接收新建控件
   */
  ComponentNode &&configure(std::move_only_function<void(W &)> fn) && {
    setup_.push_back(std::move(fn));
    return std::move(*this);
  }

  /**
   * 将槽连接到控件的信号成员。
   * @param slot 信号回调
   */
  template <auto Member, typename F>
  ComponentNode &&on(F slot) && {
    return std::move(*this).configure([fn = std::make_shared<F>(std::move(slot))](W &widget) {
      widget.connect(widget.*Member, [fn]<typename... T0>(T0 &&...args) {
        std::invoke(*fn, std::forward<T0>(args)...);
      });
    });
  }

  /**
   * 将信号参数直接转发给指定对象的成员函数，连接由挂载的控件管理。
   * @tparam Member 控件的信号成员
   * @tparam Slot 接收信号的成员函数
   * @param object 接收对象，须在连接期间保持有效
   * @return 当前组件节点
   */
  template <auto Member, auto Slot, typename T>
    requires std::is_member_function_pointer_v<decltype(Slot)>
  ComponentNode &&on(T *object) && {
    return std::move(*this).configure([object](W &widget) {
      widget.template connect<Slot>(widget.*Member, object);
    });
  }

  /**
   * 连接组件提供的双击信号，忽略信号参数。
   * @param callback 双击操作
   */
  template <std::invocable F>
  ComponentNode &&on_double_click(F callback) &&
    requires requires { &W::doubleClicked; }
  {
    return std::move(*this).template on<&W::doubleClicked>(
      [fn = std::move(callback)](auto &&...) mutable {
        std::invoke(fn);
      }
    );
  }

  /**
   * 双击时调用指定对象的无参成员函数，忽略信号参数。
   * @tparam Slot 双击操作
   * @param object 接收对象，须在连接期间保持有效
   * @return 当前组件节点
   */
  template <auto Slot, typename T>
    requires std::is_member_function_pointer_v<decltype(Slot)>
  ComponentNode &&on_double_click(T *object) &&
    requires std::invocable<decltype(Slot), T *> && requires { &W::doubleClicked; }
  {
    return std::move(*this).configure([object](W &widget) {
      widget.connect(widget.doubleClicked, [object](auto &&...) {
        std::invoke(Slot, object);
      });
    });
  }

  /**
   * 绑定自定义控件的设置函数。
   * @param source 属性或表达式
   */
  template <auto Setter, Observable S>
  ComponentNode &&property(const S &source) && {
    this->template bind_property<W, Setter>(source);
    return std::move(*this);
  }

  /**
   * 回写刚挂载的控件。
   * @param out 接收指针的变量
   */
  template <detail::RefTarget<W> T>
  ComponentNode &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 生成可供条件分支重复调用的组件工厂。 */
  Create take() && {
    return [node = std::move(*this)](Widget &parent) mutable {
      auto *widget = static_cast<W *>(node.create_(parent));
      node.common_props().apply(*widget);
      for (auto &fn : node.setup_) {
        fn(*widget);
      }
      node.ref_.assign(widget);
      return widget;
    };
  }

private:
  Create create_;                                         // 创建控件
  detail::RefSlot<W> ref_;                                // 回写目标
  std::vector<std::move_only_function<void(W &)>> setup_; // 配置步骤
};

/**
 * 参数按值保存，挂载时在末尾补上父控件。
 * @param args 控件的构造参数，外部引用使用 std::ref
 */
template <std::derived_from<Widget> W, typename... Args>
ComponentNode<W> Component(Args &&...args) {
  return ComponentNode<W>([values =
                             std::make_tuple(std::forward<Args>(args)...)](Widget &parent) mutable {
    return std::apply(
      [&parent](auto &...args1) {
        return new W(args1..., &parent);
      },
      values
    );
  });
}

} // namespace yuri::ui::dsl
