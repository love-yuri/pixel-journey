module;
#ifdef __GNUG__
#include <cxxabi.h>
#endif
export module yuri.ui.dsl:base;

import std;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.widgets;
import yuri.core;

namespace ui::dsl {

/**
 * 以 parent 为父控件创建并挂载控件，返回非空指针，所有权归 parent。
 * 构建失败后 parent 状态未定义，调用方应视其为程序错误。
 */
export using Create = std::move_only_function<widgets::Widget *(widgets::Widget &parent)>;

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
concept RefTarget = std::derived_from<T, widgets::Widget> && std::convertible_to<W *, T *>;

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
    requires std::derived_from<T, widgets::Widget>
             && (std::same_as<W, widgets::Widget> || RefTarget<T, W>)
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

} // namespace detail

/**
 * 创建控件并挂到 parent 下，返回新建控件。
 * 构建失败后 parent 状态未定义，调用方应视其为程序错误。
 * @param parent 父控件
 * @param node 可消费的创建函数或节点
 * @return 新建控件
 */
export template <Buildable T>
widgets::Widget *mount_into(widgets::Widget &parent, T &&node) {
  return detail::to_create(std::forward<T>(node))(parent);
}

/** 通用属性，同一属性多次设置保留最后一次。 */
export struct CommonProps {
  using BindingFn = std::move_only_function<Connection(widgets::Widget &)>;

  std::optional<layout::Insets> margin;                            // 外边距
  std::optional<float> width;                                      // 期望宽度
  std::optional<float> height;                                     // 期望高度
  std::optional<float> min_width;                                  // 最小宽度
  std::optional<float> max_width;                                  // 最大宽度
  std::optional<float> min_height;                                 // 最小高度
  std::optional<float> max_height;                                 // 最大高度
  std::optional<float> flex;                                       // 弹性伸缩权重
  std::optional<bool> visible;                                     // 可见性
  std::optional<layout::HorizontalAlignment> horizontal_alignment; // 水平对齐
  std::optional<layout::VerticalAlignment> vertical_alignment;     // 垂直对齐
  std::optional<skia::SkSize> fixed_size;                          // 固定尺寸
  std::vector<BindingFn> bindings_;                                // 绑定函数列表

  /**
   * 仅将已设置的属性应用到控件。
   * @param widget 目标控件
   */
  void apply(widgets::Widget &widget) noexcept;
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
    self.props_.width = value;
    return std::move(self);
  }

  /**
   * 设置期望高度。
   * @param value 期望高度
   */
  template <detail::MutableRvalue Self>
  Self &&height(this Self &&self, const float value) {
    self.props_.height = value;
    return std::move(self);
  }

  /**
   * 设置控件在布局中的固定尺寸。
   * @param width 固定宽度
   * @param height 固定高度
   */
  template <detail::MutableRvalue Self>
  Self &&fixed_size(this Self &&self, const float width, const float height) {
    self.props_.fixed_size = skia::SkSize::Make(width, height);
    return std::move(self);
  }

  /**
   * 设置最小宽度。
   * @param value 非负的最小宽度
   */
  template <detail::MutableRvalue Self>
  Self &&min_width(this Self &&self, const float value) {
    self.props_.min_width = value;
    return std::move(self);
  }

  /**
   * 设置最大宽度。
   * @param value 不小于最小宽度的最大宽度
   */
  template <detail::MutableRvalue Self>
  Self &&max_width(this Self &&self, const float value) {
    self.props_.max_width = value;
    return std::move(self);
  }

  /**
   * 设置最小高度。
   * @param value 非负的最小高度
   */
  template <detail::MutableRvalue Self>
  Self &&min_height(this Self &&self, const float value) {
    self.props_.min_height = value;
    return std::move(self);
  }

  /**
   * 设置最大高度。
   * @param value 不小于最小高度的最大高度
   */
  template <detail::MutableRvalue Self>
  Self &&max_height(this Self &&self, const float value) {
    self.props_.max_height = value;
    return std::move(self);
  }

  /**
   * 设置弹性伸缩权重。
   * @param value 非负权重，0 表示不参与伸缩
   */
  template <detail::MutableRvalue Self>
  Self &&flex(this Self &&self, const float value) {
    self.props_.flex = value;
    return std::move(self);
  }

  /**
   * 设置可见性。
   * @param value 是否可见
   */
  template <detail::MutableRvalue Self>
  Self &&visible(this Self &&self, const bool value = true) {
    self.props_.visible = value;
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

  /** 绑定事件到控件 */
  template <detail::MutableRvalue Self>
  Self &&bind(this Self &&self, std::move_only_function<Connection(widgets::Widget &)> binding) {
    self.props_.bindings_.push_back(std::move(binding));
    return std::move(self);
  }

protected:
  /** 创建通用属性记录。 */
  NodeBase() = default;

  /** 取走通用属性，供节点移入创建函数。 */
  CommonProps take_props() noexcept;

private:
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
  template <std::derived_from<widgets::Widget> T>
  Custom &&ref(T *&out) && {
    ref_.set(out);
    return std::move(*this);
  }

  /** 消费节点并返回创建函数。 */
  Create take() &&;

private:
  Create create_;                        // 自定义控件创建函数
  detail::RefSlot<widgets::Widget> ref_; // 控件指针回写槽位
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
export std::string dump(const widgets::Widget &root);

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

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
  if (demangled) name = demangled.get();
#endif
  if (name.starts_with("class ")) name.erase(0, 6);
  if (name.starts_with("struct ")) name.erase(0, 7);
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

void CommonProps::apply(Widget &widget) noexcept {
  if (margin) widget.set_margin(*margin);
  if (width) widget.set_preferred_width(*width);
  if (height) widget.set_preferred_height(*height);
  if (min_width) widget.set_min_width(*min_width);
  if (max_width) widget.set_max_width(*max_width);
  if (min_height) widget.set_min_height(*min_height);
  if (max_height) widget.set_max_height(*max_height);
  if (flex) widget.set_flex(*flex);
  if (fixed_size) widget.set_fixed_size(fixed_size->width(), fixed_size->height());
  if (visible) widget.set_visible(*visible);
  if (horizontal_alignment) widget.set_horizontal_alignment(*horizontal_alignment);
  if (vertical_alignment) widget.set_vertical_alignment(*vertical_alignment);
  for (auto &binding : bindings_) {
    widget.events().store(binding(widget));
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

} // namespace ui::dsl
