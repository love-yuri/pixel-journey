# 主题与界面描述层

`yuri.ui.theme` 提供颜色与度量令牌，`yuri.ui.widgets:themed` 提供控件的主题化混入，
`yuri.ui.dsl` 提供流式界面描述层。三者共同构成样式系统的扩展点。

## Theme 如何扩展

主题由 `ColorTokens`（颜色）与 `Metrics`（度量）两个聚合体组成，`Theme` 是二者的组合。
界面取色只访问 `theme().colors` / `theme().metrics`，不写死字面值。

- `light_theme()` 返回默认浅色主题，数值即 `theme.cppm` 顶部的 `kXxx` 令牌常量；
- `theme()` 返回当前主题引用；`set_theme(next)` 整体替换并触发 `theme_changed()`；
- `theme_changed()` 返回 `Signal<const Theme &>`，控件通过 `Themed` 混入自动订阅。

新增令牌时按类别补字段并给出浅色默认值：

```cpp
struct ColorTokens {
  SkColor surface_solid = kSurfaceSolid; // 实心底色
  // ...
};

struct Metrics {
  float radius_card = 24.0f;        // 资料卡圆角
  Insets pad_card { 24.0f, 22.0f }; // 资料卡内边距
  // ...
};
```

暗色主题仅需构造一份新的 `Theme` 后 `set_theme`，暂未提供内置暗色值。

## 新增控件如何接入 Themed<>

`Themed<Derived, Style>` 统一了样式四件套：`style_` 样式快照、`source_` 样式来源、
`override_` 覆盖回调、`on_theme_changed()` 主题响应。派生类提供两个入口：

```cpp
struct FooStyle {
  SkColor background = 0; // 背景颜色
};

/** 示例控件。 */
class Foo final : public Widget, public Themed<Foo, FooStyle> {
public:
  /**
   * 设置背景颜色（逃生口）；样式来源切换为 Custom。
   * @param color 背景颜色
   */
  void set_background(SkColor color);

  /**
   * 生成主题样式，供 Themed 混入使用。
   * @param theme 主题令牌来源
   * @return 样式快照
   */
  [[nodiscard]] FooStyle make_style(const Theme &theme) const;

  /** 应用样式快照。 */
  void on_style_changed();
};
```

接入要点：

1. `make_style(const Theme &)` 生成主题快照，配套提供 `make_foo_style(...)` 纯函数；
2. `on_style_changed()` 把 `style_` 应用到渲染节点，不要调用会 `mark_custom()` 的公开 setter；
3. 公开 setter 是逃生口，先 `mark_custom()` 再应用，此后不再跟随主题；
4. 需要变体/角色时参照 `Button::set_variant`、`Label::set_role`：切换来源为 Themed 后 `restyle()`；
5. `theme_conn_` 在混入成员最后析构，控件自身如需连接句柄同样放在成员列表最后。

## DSL 编写规范

使用 `mount_into(parent, node)` 创建并挂载控件。每个节点的 `take() &&` 返回一个
`Create`，它接收父控件引用并返回新建的控件指针。新控件由父控件拥有。

```cpp
namespace dsl = ui::dsl;

ui::widgets::Widget *content = nullptr;
auto *root = dsl::mount_into(
  parent,
  dsl::VBox().margin(8, 4).ref(content).children(
    dsl::Label("标题").size(22),
    dsl::HBox().children(
      dsl::Button("确定").on_click([this] { confirm(); }),
      dsl::Button("取消").on_click([this] { cancel(); })
    )
  )
);
```

给现有控件配置盒布局时，可以使用 `VBox(alignment).children(...).mount(this)` 或
`HBox(alignment).children(...).mount(this)`。布局和通用属性应用到目标控件，
子节点直接追加到目标控件下。子节点全部创建成功后，`ref` 回写目标控件。

- 链式方法和 `take()` 接收右值。保存为局部变量的节点通过 `std::move(node)` 消费一次。
- `children(...)` 可混用不同类型的节点和 `Create`，多次调用按顺序追加。动态生成的子节点
  先调用 `take()` 放入 `std::vector<Create>`，再将容器移入 `children(...)`。卡片容器
  `Border()` 的 `children(...)` 最多接收一个子节点。
- `margin`、`width`、`height`、`visible`、`hidden` 和 `hcenter` 等通用属性由
  `NodeBase` 提供。多次设置同一属性时以最后一次为准。节点创建控件后先应用属性，再创建
  子控件。`align(...)` 设置控件在父布局中的双轴对齐，`hcenter()` 和 `vcenter()` 分别设置
  单轴居中，`center()` 设置双轴居中。`content_align(...)` 设置盒布局的子控件组或标签内文字的对齐方式。
- `ref(out)` 在本节点及其全部子节点创建成功后回写指针。`out` 所指变量的生命周期必须
  长于 `Create` 的调用。每个节点允许设置一个 `ref`，重复设置会抛出 `std::logic_error`。
  内置节点接受具体控件类型或其控件基类。按钮的点击连接由按钮自身持有。
- `custom([](Widget &parent) { return new MyWidget(&parent); })` 将自定义工厂接入 DSL。
  工厂负责创建控件及其内部子控件，通用属性由 DSL 应用。`custom` 的 `ref` 在运行时校验
  实际类型，类型不匹配时抛出 `std::logic_error`。
- 构建异常原样向上传播。构建失败后 parent 状态未定义，调用方应视其为程序错误。
- 挂载完成后使用 `dump(root)` 导出实际控件树。快照包含类型、层级、四边外边距、当前
  尺寸、期望尺寸和可见性。需要对比布局结果时，先更新控件布局。

## 堆叠布局

`Stack()` 为通用控件设置堆叠布局，同一时间只显示一个子节点，默认显示第一个，
`index(n)` 指定初始显示的子节点，越界时抛出 `std::logic_error`。它同样支持
`mount(target)` 配置已有控件。

```cpp
ui::widgets::Widget *pages = nullptr;
ui::widgets::Widget *detail = nullptr;
auto *root = dsl::mount_into(
  parent,
  dsl::Stack().ref(pages).children(
    dsl::VBox().children(dsl::Label("列表页")),
    dsl::VBox().children(dsl::Label("详情页")).ref(detail)
  )
);

// 运行时按位置或按指针切换，位置越界或控件不是直接子节点时返回 false
auto *const stack = pages->layout<ui::layout::StackLayout>();
stack->show(1);
stack->show(*detail);
```

堆叠布局接管子节点的可见性，不要对其使用 `hidden()` 或 `set_visible`，切换子节点统一通过
布局的 `show`。容器的期望尺寸取所有子节点占用尺寸的最大值，切换子节点不会改变容器大小。

## 图片节点

`Image()` 创建图片控件，图片来源二选一，留空时先创建空控件，适合图片稍后才到达的场景。

```cpp
ui::widgets::Image *cover = nullptr;
auto *root = dsl::mount_into(
  parent,
  dsl::HBox().children(
    dsl::Image().image(cover_image).radius(6).fixed_size(50, 50),
    dsl::Image().data(png_data).width(80).ref(cover)
  )
);
```

- `image(sk_sp<SkImage>)` 设置已解码的图片，多个控件可共享同一张；`data(...)` 接收编码后的
  图片数据，由控件解码。两者同时设置时以最后一次为准。
- `radius(...)` 设置圆角，通用属性照常可用。
- 没有设置 `width`/`height` 时，期望尺寸取图片的原始尺寸。控件在设置或替换图片时会清空
  `width`/`height`，期望尺寸随之跟随新图片；`fixed_size` 是尺寸约束，不受影响。异步加载的
  图片用 `fixed_size` 固定占位，或在图片到达后重新设置期望尺寸。

## 属性绑定

`Property<T>`（`yuri.ui.widgets:property`）是状态与界面之间的单向数据源，用来替代“改一个状态、
手动刷新一批控件”的写法。

- 值归属于 UI 线程：UI 线程上赋值立即生效并同步通知，其他线程上赋值会投递到 UI 线程后再生效。
  因此后台任务可以直接给属性赋值，订阅方可以直接操作控件。
- `bind(slot)` 先以当前值调用一次 `slot`，之后值实际变化时再次调用；返回的连接交给
  `widget.events()` 或 `Scope` 保管。
- `derive(source, map)` 让属性成为另一个属性的函数：立即按 `map(source)` 求值，源变化时重新求值。
- 属性不可复制或移动，应作为类成员或静态对象长期存在；`get()` 仅可在 UI 线程读取。

```cpp
// 状态：任意线程赋值
ui::widgets::Property<UserInfo> user_info;
ui::widgets::Property<bool> logged_in;
logged_in.derive(user_info, [](const UserInfo &info) { return info.status == UserInfo::LoggedIn; });
```

节点在创建控件后建立绑定，连接归新建控件所有，控件销毁时自动断开。绑定在静态属性之后应用，
所以会覆盖此前的 `visible` / `hidden`。

```cpp
dsl::Label("").text_bind(profile.display_name),
dsl::Button("退出登录").visible_bind(profile.logged_in),
dsl::Button("扫码登录").hidden_bind(profile.logged_in),
dsl::Avatar(96, 4).image_bind(avatar_image)
```

- 任意节点可用 `bind(property, apply)` 自定义应用方式，`apply` 接收新建控件和属性值。
- 容器节点的绑定在子节点创建完成后才建立，因此 `apply` 里可以操作子节点。
- 后台任务需要写入属性时，让任务持有 `std::shared_ptr<Property<T>>`；任务不依赖控件存活，
  控件销毁后绑定自动断开，属性销毁后尚未到达的赋值被丢弃。
