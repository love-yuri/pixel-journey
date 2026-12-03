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

`ui::dsl` 构建器按值保存属性，同一属性设置多次时以最后一次为准。
`children(...)` 和 `child(...)` 按节点顺序消费子构建器。页面通过盒布局构建器的
`.mount_into(widget)` 在已有控件上设置布局并挂载子节点。要创建新的根子控件，调用
`ui::dsl::mount_into(parent, builder.take())`。

```cpp
pages::ProfilePage::ProfilePage(Widget *parent) : Border(parent) {
  using namespace ui::dsl;
  // 实体控件与 DSL 同名，构建函数内以 using 声明隐藏实体类
  using ui::dsl::Avatar;
  using ui::dsl::Border;
  using ui::dsl::Label;
  using ui::layout::Alignment;

  VBox().align(Alignment::Center).children(
    Border().background(kCard).radius(24).child(
      VBox().align(Alignment::Top).children(
        Label("标题").size(22).color(kTitle).align(Alignment::Left),
        PrimaryButton("确定").height(42).on_click<&ProfilePage::confirm>(this)
      )
    )
  ).mount_into(*this);
  set_background(kPage);
}
```

- `using namespace ui::dsl` 只允许出现在页面构建函数内部，避免与实体类型二义；
  同名函数会隐藏实体类，仍需引用实体类时写 `using ui::dsl::Xxx;` 显式隐藏；
- 通用属性（`margin`/`width`/`height`/`hcenter`/`hidden`/`bind`）在 `NodeBase`，
  具体属性（`size`/`color`/`background`/`fallback` 等）在各构建器；
- `align(...)` 接收 `ui::layout::Alignment`。盒布局使用主轴分量，文字使用水平和垂直分量；
- `on_click<&T::fn>(obj)` 把连接登记到挂载目标的 `events()` 作用域。
  `bind(ptr)` 在整棵树挂载成功后写入指针，接收变量必须在挂载期间有效；
- 业务控件用 `ui::dsl::custom(name, factory)` 包装，工厂在 `MountContext` 中
  取挂载父控件，创建并返回该父控件的一个直接子控件。工厂可以移动捕获资源，
  并将连接登记到 `ctx.scope`。失败时挂载函数移除本次新增的子控件，异常由调用方处理；
- 布局回归用 `dump(const Element &)`（描述树）与 `dump_tree(const Widget &)`
  （实体树）对比基线，描述树需要在挂载前导出；
- `src/ui/dsl/dsl_base.cppm` 提供公共属性、描述和挂载。每个控件的构建器在独立的
  `*_node.cppm` 分区里定义，并由 `dsl.cppm` 导出。
