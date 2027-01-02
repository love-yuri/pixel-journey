module;
#ifdef __GNUG__
#include <cxxabi.h>
#endif
export module yuri.ui.dsl:base;

import std;
import yuri.graphics.types;
import yuri.ui.layout.core;
import yuri.ui.core;
import yuri.ui.components;
import yuri.core;

namespace yuri::ui::dsl {

/**
 * 以 parent 为父控件创建并挂载控件，返回非空指针，所有权归 parent。
 * 构建失败后 parent 状态未定义，调用方应视其为程序错误。
 */
export using Create = std::move_only_function<Widget *(Widget &parent)>;

/** 可以通过右值传入的创建函数或具有 take() 的节点。 */
export template <typename T>
concept Buildable =
  !std::is_lvalue_reference_v<T> && (std::convertible_to<T, Create> || requires(T &&item) {
    { std::move(item).take() } -> std::same_as<Create>;
  });

namespace detail {

/**
 * 将创建函数或节点转成统一的创建函数。
 * @param item 可消费的创建函数或节点
 * @return 控件创建函数
 */
template <Buildable T>
Create to_create(T &&item) {
  if constexpr (std::convertible_to<T, Create>) {
    return Create(std::forward<T>(item));
  } else {
    return std::move(item).take();
  }
}

/** 接受可修改的右值节点。 */
template <typename Self>
concept MutableRvalue =
  !std::is_lvalue_reference_v<Self> && !std::is_const_v<std::remove_reference_t<Self>>;

/** 已知控件类型可隐式转换到回写目标类型。 */
template <typename T, typename W>
concept RefTarget = std::derived_from<T, Widget> && std::convertible_to<W *, T *>;

/** 保存节点的唯一回写目标，控件及其子节点创建成功后调用。 */
template <typename W>
class RefSlot {
public:
  /**
   * 记录回写目标。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   * @throws std::logic_error 槽位已经设置
   */
  template <typename T>
    requires std::derived_from<T, Widget> && (std::same_as<W, Widget> || RefTarget<T, W>)
  void set(T *&out) {
    if (assign_) {
      throw std::logic_error("每个界面节点只能设置一个 ref");
    }

    assign_ = [&out](W *widget) {
      if constexpr (std::convertible_to<W *, T *>) {
        out = widget;
      } else {
        auto *const target = dynamic_cast<T *>(widget);
        if (target == nullptr) {
          throw std::logic_error("自定义控件与 ref 目标类型不匹配");
        }
        out = target;
      }
    };
  }

  /**
   * 在控件创建成功后回写指针。
   * @param widget 新建的控件
   */
  void assign(W *widget) {
    if (assign_) {
      assign_(widget);
    }
  }

private:
  std::move_only_function<void(W *)> assign_; // 指针回写操作
};

/**
 * 提示在首次悬停时创建，鼠标穿透提示层。
 * @param anchor 锚点
 * @param text 提示文字
 */
void install_tooltip(Widget &anchor, std::string text) {
  if (auto *host = anchor.attached_window()) {
    if (auto *old = host->overlay_for(anchor, OverlayLayer::Tooltip)) {
      host->remove_overlay(old);
    }
  }
  if (text.empty()) {
    anchor.triggers().hover = {};
    return;
  }
  anchor.triggers().hover = [&anchor, text = std::move(text)](const bool hovered) {
    auto *host = anchor.attached_window();
    if (!host) {
      return;
    }
    auto *tip = host->overlay_for(anchor, OverlayLayer::Tooltip);
    if (!hovered) {
      if (tip) {
        host->hide_overlay(tip);
      }
      return;
    }
    if (!tip) {
      auto *card = new components::Border();
      card->set_padding(layout::Insets(8.f, 5.f));
      card->set_radius(6.f);
      card->set_background(0xee222222);
      card->set_hit_test_mode(HitTestMode::Ignore);
      auto *label = new components::Label(text, card);
      label->set_color(0xffffffff);
      host->add_overlay(
        card,
        { .layer = OverlayLayer::Tooltip,
          .anchor = &anchor,
          .placement = Placement::Top,
          .gap = 6.f,
          .dismiss_on_focus_lost = true,
          .remove_with_anchor = true }
      );
      tip = card;
    }
    host->show_overlay(tip);
  };
}

} // namespace detail

/**
 * 创建控件并挂到 parent 下，返回新建控件。
 * 构建失败后 parent 状态未定义，调用方应视其为程序错误。
 * @param parent 父控件
 * @param node 可消费的创建函数或节点
 * @return 新建控件
 */
export template <Buildable T>
Widget *mount_into(Widget &parent, T &&node) {
  return detail::to_create(std::forward<T>(node))(parent);
}

/** 通用属性，同一属性多次设置保留最后一次。 */
export struct CommonProps {
  struct Binding {
    const void *key;                               // 同一属性只保留最后一次绑定
    std::move_only_function<void(Widget &)> apply; // 挂载时安装订阅
  };

  std::optional<layout::Insets> margin;                            // 外边距
  std::optional<float> width;                                      // 期望宽度
  std::optional<float> height;                                     // 期望高度
  std::optional<float> min_width;                                  // 最小宽度
  std::optional<float> max_width;                                  // 最大宽度
  std::optional<float> min_height;                                 // 最小高度
  std::optional<float> max_height;                                 // 最大高度
  std::optional<float> flex;                                       // 弹性伸缩权重
  std::optional<bool> enabled;                                     // 是否启用
  std::optional<HitTestMode> hit_mode;                             // 指针命中策略
  std::optional<bool> visible;                                     // 可见性
  std::optional<layout::HorizontalAlignment> horizontal_alignment; // 水平对齐
  std::optional<layout::VerticalAlignment> vertical_alignment;     // 垂直对齐
  std::optional<graphics::Size> fixed_size;                        // 固定尺寸
  std::vector<Binding> bindings_;                                  // 绑定函数列表

  /**
   * 仅将已设置的属性应用到控件。
   * @param widget 目标控件
   */
  void apply(Widget &widget);
};

/** 为节点记录通用属性，供节点创建控件时使用。 */
export class NodeBase {
public:
  /**
   * 设置外边距。
   * @param lr 左右外边距
   * @param tb 上下外边距
   */
  template <detail::MutableRvalue Self>
  Self &&margin(this Self &&self, const float lr, const float tb) {
    self.props_.margin.emplace(lr, tb);
    return std::move(self);
  }

  /**
   * 设置外边距。
   * @param insets 四边外边距
   */
  template <detail::MutableRvalue Self>
  Self &&margin(this Self &&self, const layout::Insets &insets) {
    self.props_.margin = insets;
    return std::move(self);
  }

  /**
   * 仅设置底部外边距。
   * @param value 底部外边距
   */
  template <detail::MutableRvalue Self>
  Self &&margin_bottom(this Self &&self, const float value) {
    return std::move(self).margin(layout::Insets::from_bottom(value));
  }

  /**
   * 设置期望宽度。
   * @param value 期望宽度
   */
  template <detail::MutableRvalue Self>
  Self &&width(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_preferred_width>();
    self.props_.width = value;
    return std::move(self);
  }

  /**
   * 绑定 width 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&width(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_preferred_width>(source);
    return std::move(self);
  }

  /**
   * 设置期望高度。
   * @param value 期望高度
   */
  template <detail::MutableRvalue Self>
  Self &&height(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_preferred_height>();
    self.props_.height = value;
    return std::move(self);
  }

  /**
   * 绑定 height 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&height(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_preferred_height>(source);
    return std::move(self);
  }

  /**
   * 设置控件在布局中的固定尺寸。
   * @param width 固定宽度
   * @param height 固定高度
   */
  template <detail::MutableRvalue Self>
  Self &&fixed_size(this Self &&self, const float width, const float height) {
    self.props_.fixed_size = graphics::Size::make(width, height);
    return std::move(self);
  }

  /**
   * 设置最小宽度。
   * @param value 非负的最小宽度
   */
  template <detail::MutableRvalue Self>
  Self &&min_width(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_min_width>();
    self.props_.min_width = value;
    return std::move(self);
  }

  /**
   * 绑定 min_width 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&min_width(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_min_width>(source);
    return std::move(self);
  }

  /**
   * 设置最大宽度。
   * @param value 不小于最小宽度的最大宽度
   */
  template <detail::MutableRvalue Self>
  Self &&max_width(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_max_width>();
    self.props_.max_width = value;
    return std::move(self);
  }

  /**
   * 绑定 max_width 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&max_width(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_max_width>(source);
    return std::move(self);
  }

  /**
   * 设置最小高度。
   * @param value 非负的最小高度
   */
  template <detail::MutableRvalue Self>
  Self &&min_height(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_min_height>();
    self.props_.min_height = value;
    return std::move(self);
  }

  /**
   * 绑定 min_height 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&min_height(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_min_height>(source);
    return std::move(self);
  }

  /**
   * 设置最大高度。
   * @param value 不小于最小高度的最大高度
   */
  template <detail::MutableRvalue Self>
  Self &&max_height(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_max_height>();
    self.props_.max_height = value;
    return std::move(self);
  }

  /**
   * 绑定 max_height 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&max_height(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_max_height>(source);
    return std::move(self);
  }

  /**
   * 设置弹性伸缩权重。
   * @param value 非负权重，0 表示不参与伸缩
   */
  template <detail::MutableRvalue Self>
  Self &&flex(this Self &&self, const float value) {
    self.template unbind_property<&Widget::set_flex>();
    self.props_.flex = value;
    return std::move(self);
  }

  /**
   * 绑定 flex 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&flex(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_flex>(source);
    return std::move(self);
  }

  /**
   * 设置可见性。
   * @param value 是否可见
   */
  template <detail::MutableRvalue Self>
  Self &&visible(this Self &&self, const bool value = true) {
    self.template unbind_property<&Widget::set_visible>();
    self.props_.visible = value;
    return std::move(self);
  }

  /**
   * 绑定 visible 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&visible(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_visible>(source);
    return std::move(self);
  }

  /** 隐藏控件。 */
  template <detail::MutableRvalue Self>
  Self &&hidden(this Self &&self) {
    return std::move(self).visible(false);
  }

  /**
   * 设置控件在父布局中的水平和垂直对齐方式。
   * @param value 两个方向的对齐方式
   */
  template <detail::MutableRvalue Self>
  Self &&align(this Self &&self, const layout::Alignment value) {
    self.props_.horizontal_alignment = value.horizontal;
    self.props_.vertical_alignment = value.vertical;
    return std::move(self);
  }

  /**
   * 设置控件在父布局中的水平对齐方式。
   * @param value 水平对齐方式
   */
  template <detail::MutableRvalue Self>
  Self &&halignment(this Self &&self, const layout::HorizontalAlignment value) {
    self.props_.horizontal_alignment = value;
    return std::move(self);
  }

  /**
   * 设置控件在父布局中的垂直对齐方式。
   * @param value 垂直对齐方式
   */
  template <detail::MutableRvalue Self>
  Self &&valignment(this Self &&self, const layout::VerticalAlignment value) {
    self.props_.vertical_alignment = value;
    return std::move(self);
  }

  /** 在父布局中仅设置水平居中。 */
  template <detail::MutableRvalue Self>
  Self &&hcenter(this Self &&self) {
    return std::move(self).halignment(layout::HorizontalAlignment::Center);
  }

  /** 在父布局中仅设置垂直居中。 */
  template <detail::MutableRvalue Self>
  Self &&vcenter(this Self &&self) {
    return std::move(self).valignment(layout::VerticalAlignment::Center);
  }

  /** 在父布局中设置水平和垂直居中。 */
  template <detail::MutableRvalue Self>
  Self &&center(this Self &&self) {
    return std::move(self).align(layout::Alignment::Center);
  }

  /**
   * 设置交互状态。
   * @param value 是否接受输入
   */
  template <detail::MutableRvalue Self>
  Self &&enabled(this Self &&self, const bool value = true) {
    self.template unbind_property<&Widget::set_enabled>();
    self.props_.enabled = value;
    return std::move(self);
  }

  /**
   * 绑定 enabled 属性。
   * @param source 属性或表达式
   */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&enabled(this Self &&self, const Source &source) {
    self.template bind_property<Widget, &Widget::set_enabled>(source);
    return std::move(self);
  }

  /** 指定鼠标命中策略。 */
  template <detail::MutableRvalue Self>
  Self &&hit_test(this Self &&self, const HitTestMode value) {
    self.props_.hit_mode = value;
    return std::move(self);
  }

  /** 动态提示在下次悬停时反映新值，空字符串关闭提示。 */
  template <detail::MutableRvalue Self, Observable Source>
  Self &&tooltip(this Self &&self, const Source &source) {
    self.props_.bindings_.push_back(
      { nullptr, [expr = source.expression()](Widget &anchor) {
         anchor.events().append(expr.bind([&anchor](const std::string &text) {
           detail::install_tooltip(anchor, text);
         }));
       } }
    );
    return std::move(self);
  }

  /**
   * 给节点添加悬停文字。
   * @param text 提示内容
   */
  template <detail::MutableRvalue Self>
  Self &&tooltip(this Self &&self, const std::string_view text) {
    self.props_.bindings_.push_back({ nullptr, [text = std::string(text)](Widget &anchor) {
                                       detail::install_tooltip(anchor, text);
                                     } });
    return std::move(self);
  }

  /**
   * 附加受属性控制的浮层。
   * @param popup 浮层声明
   */
  template <detail::MutableRvalue Self, typename Popup>
  Self &&popup(this Self &&self, Popup popup) {
    self.props_.bindings_.push_back({ nullptr, [popup = std::move(popup)](Widget &anchor) mutable {
                                       popup.install(anchor);
                                     } });
    return std::move(self);
  }

  /**
   * 附加右键菜单。
   * @param menu 菜单声明
   */
  template <detail::MutableRvalue Self, typename Menu>
  Self &&context_menu(this Self &&self, Menu menu) {
    self.props_.bindings_.push_back({ nullptr, [menu = std::move(menu)](Widget &anchor) {
                                       menu.install(anchor);
                                     } });
    return std::move(self);
  }

  /**
   * 安装自定义订阅。
   * @param binding 返回连接或作用域的工厂
   */
  template <detail::MutableRvalue Self, typename F>
  Self &&bind(this Self &&self, F binding) {
    self.props_.bindings_.push_back(
      { nullptr, [binding = std::move(binding)](Widget &widget) mutable {
         widget.events().append(binding(widget));
       } }
    );
    return std::move(self);
  }

protected:
  /** 创建通用属性记录。 */
  NodeBase() = default;

  /** 读取通用属性，可多次用于不同的控件。 */
  CommonProps &common_props() noexcept {
    return props_;
  }

  /** 清除指定设置函数对应的订阅。 */
  template <auto Setter>
  void unbind_property() noexcept {
    std::erase_if(props_.bindings_, [](const auto &binding) {
      return binding.key == &kSetterKey<Setter>;
    });
  }

  /**
   * 以设置函数为键安装属性或表达式，连接随目标控件释放。
   * @param source 属性或表达式
   */
  template <typename W, auto Setter, Observable Source>
  void bind_property(const Source &source) {
    unbind_property<Setter>();
    props_.bindings_.push_back(
      { &kSetterKey<Setter>, [expr = source.expression()](Widget &widget) {
         widget.events().append(expr.bind([target = static_cast<W *>(&widget)](const auto &value) {
           std::invoke(Setter, *target, value);
         }));
       } }
    );
  }

  /** 取走通用属性，供节点移入创建函数。 */
  CommonProps take_props() noexcept;

private:
  template <auto Setter>
  static constexpr char kSetterKey = 0; // 每个设置函数的唯一标记

  CommonProps props_; // 通用属性
};

/** 自定义控件节点，工厂负责创建控件，节点负责应用通用属性并回写指针。 */
export class Custom final : public NodeBase {
public:
  /**
   * 保存自定义控件创建函数。
   * @param create 控件创建函数
   */
  explicit Custom(Create create);

  /**
   * 创建成功后回写控件指针。out 所指变量的生命周期必须长于 Create 的调用。
   * @param out 接收控件指针的变量
   * @throws std::logic_error 重复设置，或创建出的控件与目标类型不匹配
   */
  template <std::derived_from<Widget> T>
  Custom &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  Create create_;               // 自定义控件创建函数
  detail::RefSlot<Widget> ref_; // 控件指针回写槽位
};

/**
 * 将自定义创建函数包装成支持通用属性和 ref 的节点。
 * @param create 创建并挂载控件的函数，返回非空的子控件指针
 * @return 自定义节点
 */
export Custom custom(Create create);

/**
 * 导出真实控件树，包含控件类型、层级、外边距、尺寸和可见性。
 * @param root 控件树根节点
 * @return 控件树快照
 */
export std::string dump(const Widget &root);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

/**
 * 读取控件的动态类型名，去除编译器附加的类型和模块标记。
 * @param widget 目标控件
 * @return 可读类型名
 */
std::string widget_type_name(const Widget &widget) {
  const char *const raw = widget.dynamic_type().name();
  std::string name = raw;
#ifdef __GNUG__
  const std::unique_ptr<char, decltype(&std::free)> demangled(
    abi::__cxa_demangle(raw, nullptr, nullptr, nullptr), &std::free
  );
  if (demangled) {
    name = demangled.get();
  }
#endif
  if (name.starts_with("class ")) {
    name.erase(0, 6);
  }
  if (name.starts_with("struct ")) {
    name.erase(0, 7);
  }
  if (const auto separator = name.find('@'); separator != std::string::npos) {
    name.erase(separator);
  }
  if (name.ends_with(']')) {
    if (const auto separator = name.rfind('['); separator != std::string::npos) {
      name.erase(separator);
    }
  }
  return name;
}

/**
 * 按控件树层级输出已生效的属性。
 * @param widget 当前控件
 * @param out 输出文本
 * @param depth 当前层级
 */
void dump_widget(const Widget &widget, std::string &out, const std::size_t depth) {
  const auto margin = widget.margin();
  const auto width = widget.preferred_width();
  const auto height = widget.preferred_height();
  out.append(depth * 2, ' ');
  out += std::format(
    "{} margin=[{}, {}, {}, {}] size=[{}, {}] preferred=[{}, {}] visible={}\n",
    widget_type_name(widget),
    margin.left,
    margin.top,
    margin.right,
    margin.bottom,
    widget.width(),
    widget.height(),
    width ? std::format("{}", *width) : "auto",
    height ? std::format("{}", *height) : "auto",
    widget.visible()
  );
  for (const auto *const child : widget.children()) {
    dump_widget(*child, out, depth + 1);
  }
}

void CommonProps::apply(Widget &widget) {
  if (margin) {
    widget.set_margin(*margin);
  }
  if (width) {
    widget.set_preferred_width(*width);
  }
  if (height) {
    widget.set_preferred_height(*height);
  }
  if (min_width) {
    widget.set_min_width(*min_width);
  }
  if (max_width) {
    widget.set_max_width(*max_width);
  }
  if (min_height) {
    widget.set_min_height(*min_height);
  }
  if (max_height) {
    widget.set_max_height(*max_height);
  }
  if (flex) {
    widget.set_flex(*flex);
  }
  if (fixed_size) {
    widget.set_fixed_size(fixed_size->width, fixed_size->height);
  }
  if (enabled) {
    widget.set_enabled(*enabled);
  }
  if (hit_mode) {
    widget.set_hit_test_mode(*hit_mode);
  }
  if (visible) {
    widget.set_visible(*visible);
  }
  if (horizontal_alignment) {
    widget.set_horizontal_alignment(*horizontal_alignment);
  }
  if (vertical_alignment) {
    widget.set_vertical_alignment(*vertical_alignment);
  }
  for (auto &binding : bindings_) {
    binding.apply(widget);
  }
}

CommonProps NodeBase::take_props() noexcept {
  return std::move(props_);
}

Custom::Custom(Create create) : create_(std::move(create)) {
  if (create_ == nullptr) {
    throw std::invalid_argument("create_ is nullptr");
  }
}

Create Custom::take() && {
  return [props = take_props(),
          create = std::move(create_),
          ref = std::move(ref_)](Widget &parent) mutable {
    auto *const self = create(parent);
    props.apply(*self);
    ref.assign(self);
    return self;
  };
}

Custom custom(Create create) {
  return Custom(std::move(create));
}

std::string dump(const Widget &root) {
  std::string out;
  dump_widget(root, out, 0);
  return out;
}

} // namespace yuri::ui::dsl
