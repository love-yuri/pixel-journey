export module yuri.ui.dsl:base;

import std;
import yuri.core;
import yuri.ui.layout.core;
import yuri.ui.widgets;

namespace ui::dsl {

/** 控件工厂使用的父控件与本次挂载的连接作用域。 */
export struct MountContext {
  widgets::Widget *parent; // 新控件的父控件
  Scope &scope;            // 挂载成功后转交给目标控件的连接
};

/** 创建并返回一个直接挂到 ctx.parent 的新控件。 */
export using WidgetFactory = std::move_only_function<widgets::Widget *(MountContext &)>;

export class Element;

export template <typename Derived>
class NodeBase;

/** 输出描述节点树文本。 */
export std::string dump(const Element &element);

namespace detail {

/** 控件共用的属性，同一属性多次设置时保留最后一次的值。 */
struct WidgetProperties {
  std::optional<layout::Insets> margin;     // 外边距
  std::optional<float> width;               // 期望宽度
  std::optional<float> height;              // 期望高度
  std::optional<bool> visible;              // 可见性
  bool hcenter = false;                     // 是否水平居中
  std::vector<widgets::Widget **> bindings; // 挂载成功后写入的指针

  /** 应用已设置的属性。 */
  void apply(widgets::Widget &widget) const noexcept;
};

struct Mount;

/** 挂载子节点，成功后将公共属性和指针绑定应用到已有容器。 */
void mount_children_into(
  widgets::Widget &parent,
  std::vector<Element> children,
  const WidgetProperties &properties
);

} // namespace detail

/** 可导出为文本、可消费一次的界面描述节点。 */
export class Element {
public:
  /** 移动节点并清空来源的工厂。 */
  Element(Element &&other) noexcept;

  /** 移动节点并清空来源的工厂。 */
  Element &operator=(Element &&other) noexcept;

private:
  template <typename Derived>
  friend class NodeBase;
  friend struct detail::Mount;
  friend std::string dump(const Element &element);

  /** 保存节点的名称、工厂、属性和子节点。 */
  Element(
    std::string name,
    WidgetFactory factory,
    detail::WidgetProperties properties,
    std::vector<Element> children
  );

  /** 递归追加节点及其子节点的名称。 */
  void append_dump(std::string &out, std::size_t depth) const;

  std::string name_;                    // 节点名称
  WidgetFactory factory_;               // 控件工厂
  detail::WidgetProperties properties_; // 公共属性
  std::vector<Element> children_;       // 子节点
};

/** 把描述节点消费为一个新子树，失败时移除本次新增的控件。 */
export widgets::Widget *mount_into(widgets::Widget &parent, Element element);

/** 为各控件节点提供公共链式属性与一次性消费。 */
template <typename Derived>
class NodeBase {
public:
  /** 设置左右、上下外边距。 */
  Derived &margin(const float lr, const float tb) {
    properties_.margin.emplace(lr, tb);
    return derived();
  }

  /** 设置外边距，仅保留底部外边距。 */
  Derived &margin_bottom(const float bottom) {
    properties_.margin = layout::Insets::from_bottom(bottom);
    return derived();
  }

  /** 设置期望宽度。 */
  Derived &width(const float width) {
    properties_.width = width;
    return derived();
  }

  /** 设置期望高度。 */
  Derived &height(const float height) {
    properties_.height = height;
    return derived();
  }

  /** 在父布局中水平居中。 */
  Derived &hcenter() {
    properties_.hcenter = true;
    return derived();
  }

  /** 隐藏控件。 */
  Derived &hidden() {
    return visible(false);
  }

  /** 设置控件可见性。 */
  Derived &visible(const bool value = true) {
    properties_.visible = value;
    return derived();
  }

  /** 在整个描述树挂载成功后写入控件指针。 */
  Derived &bind(widgets::Widget *&out) {
    properties_.bindings.push_back(&out);
    return derived();
  }

protected:
  /** 创建可消费的构建器。 */
  NodeBase() = default;

  /** 移动构建器并使来源失效。 */
  NodeBase(NodeBase &&other) noexcept :
    properties_(std::move(other.properties_)), available_(std::exchange(other.available_, false)) {
  }

  /** 移动构建器并使来源失效。 */
  NodeBase &operator=(NodeBase &&other) noexcept {
    if (this != &other) {
      properties_ = std::move(other.properties_);
      available_ = std::exchange(other.available_, false);
    }
    return *this;
  }

  /** 消费构建器，返回控件的公共属性。 */
  detail::WidgetProperties take_properties() {
    if (!std::exchange(available_, false)) {
      throw std::logic_error("界面构建器已被消费");
    }
    return std::move(properties_);
  }

  /** 消费构建器并创建可挂载的描述节点。 */
  Element
  make_element(std::string name, WidgetFactory factory, std::vector<Element> children = {}) {
    return Element(std::move(name), std::move(factory), take_properties(), std::move(children));
  }

private:
  /** 返回派生构建器。 */
  Derived &derived() {
    return static_cast<Derived &>(*this);
  }

  detail::WidgetProperties properties_; // 公共属性
  bool available_ = true;               // 是否还有可消费的描述
};

/** 用自定义控件工厂创建节点。 */
export class Node final : public NodeBase<Node> {
public:
  /** 保存节点名称与工厂。 */
  Node(std::string name, WidgetFactory factory);

  /** 消费构建器并返回描述节点。 */
  Element take();

private:
  std::string name_;      // 节点名称
  WidgetFactory factory_; // 控件工厂
};

/** 创建自定义控件节点。 */
export Node custom(std::string name, WidgetFactory factory);

} // namespace ui::dsl

namespace ui::dsl {

using widgets::Widget;

namespace detail {

/** 在整棵树成功后提交连接与指针绑定，异常时删除新增的根子控件。 */
struct Mount {
  /** 创建一个节点并递归创建它的子节点。 */
  Widget *create(Widget &parent, Element &element);

  /** 记录属性声明的指针绑定。 */
  void bind(Widget &widget, const WidgetProperties &properties);

  /** 提交连接后写入指针绑定。 */
  void commit(Widget &parent);

  Scope scope;                                          // 本次挂载待提交的连接
  std::vector<std::pair<Widget **, Widget *>> bindings; // 本次挂载待提交的指针
};

/** 挂载失败时通过控件析构恢复挂载前的子控件列表。 */
class MountRollback {
public:
  /** 记录目标控件当前的子控件数量。 */
  explicit MountRollback(Widget &parent) noexcept;

  /** 销毁尚未提交的子控件及其子树。 */
  ~MountRollback();

  /** 保留已成功挂载的子控件。 */
  void commit() noexcept;

private:
  Widget &parent_;          // 挂载目标
  std::size_t child_count_; // 开始挂载前的子控件数量
  bool committed_ = false;  // 挂载是否成功
};

void WidgetProperties::apply(Widget &widget) const noexcept {
  if (margin) widget.set_margin(*margin);
  if (width) widget.set_preferred_width(*width);
  if (height) widget.set_preferred_height(*height);
  if (hcenter) widget.set_horizontal_alignment(layout::HorizontalAlignment::Center);
  if (visible) widget.set_visible(*visible);
}

Widget *Mount::create(Widget &parent, Element &element) {
  if (!element.factory_) {
    throw std::logic_error("界面节点缺少工厂或已被消费");
  }
  const auto child_count = parent.children().size();
  MountContext ctx { .parent = &parent, .scope = scope };
  auto *const widget = element.factory_(ctx);
  if (
    widget == nullptr || parent.children().size() != child_count + 1
    || parent.children().back() != widget
  ) {
    throw std::logic_error("界面工厂必须创建并返回一个直接子控件");
  }
  element.properties_.apply(*widget);
  bind(*widget, element.properties_);
  for (auto &child : element.children_) {
    create(*widget, child);
  }
  return widget;
}

void Mount::bind(Widget &widget, const WidgetProperties &properties) {
  for (auto **slot : properties.bindings) {
    bindings.emplace_back(slot, &widget);
  }
}

void Mount::commit(Widget &parent) {
  parent.events().append(std::move(scope));
  for (const auto &[slot, widget] : bindings) {
    *slot = widget;
  }
}

MountRollback::MountRollback(Widget &parent) noexcept :
  parent_(parent), child_count_(parent.children().size()) {
}

MountRollback::~MountRollback() {
  if (!committed_) {
    while (parent_.children().size() > child_count_) {
      delete parent_.children().back();
    }
  }
}

void MountRollback::commit() noexcept {
  committed_ = true;
}

void mount_children_into(
  Widget &parent,
  std::vector<Element> children,
  const WidgetProperties &properties
) {
  MountRollback rollback(parent);
  Mount mount;
  mount.bind(parent, properties);
  for (auto &child : children) {
    mount.create(parent, child);
  }
  mount.commit(parent);
  properties.apply(parent);
  rollback.commit();
}

} // namespace detail

Element::Element(
  std::string name,
  WidgetFactory factory,
  detail::WidgetProperties properties,
  std::vector<Element> children
) :
  name_(std::move(name)), factory_(std::move(factory)), properties_(std::move(properties)),
  children_(std::move(children)) {
}

Element::Element(Element &&other) noexcept :
  name_(std::move(other.name_)), factory_(std::exchange(other.factory_, nullptr)),
  properties_(std::move(other.properties_)), children_(std::move(other.children_)) {
}

Element &Element::operator=(Element &&other) noexcept {
  if (this != &other) {
    name_ = std::move(other.name_);
    factory_ = std::exchange(other.factory_, nullptr);
    properties_ = std::move(other.properties_);
    children_ = std::move(other.children_);
  }
  return *this;
}

void Element::append_dump(std::string &out, const std::size_t depth) const {
  out.append(depth * 2, ' ');
  out += name_;
  out += '\n';
  for (const auto &child : children_) {
    child.append_dump(out, depth + 1);
  }
}

Widget *mount_into(Widget &parent, Element element) {
  detail::MountRollback rollback(parent);
  detail::Mount mount;
  auto *const widget = mount.create(parent, element);
  mount.commit(parent);
  rollback.commit();
  return widget;
}

std::string dump(const Element &element) {
  std::string out;
  element.append_dump(out, 0);
  return out;
}

Node::Node(std::string name, WidgetFactory factory) :
  name_(std::move(name)), factory_(std::move(factory)) {
}

Element Node::take() {
  return make_element(std::move(name_), std::move(factory_));
}

Node custom(std::string name, WidgetFactory factory) {
  return Node(std::move(name), std::move(factory));
}

} // namespace ui::dsl
