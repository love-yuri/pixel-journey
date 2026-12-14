# 主题

主题模块 `yuri.ui.theme`（`src/ui/theme/theme.cppm`）提供颜色与度量令牌，控件通过
`Themed<Derived, Style>` 混入自动跟随主题切换。DSL 的节点用法见 [DSL 总览](dsl/README.md)。

## 1. 结构

主题由两个聚合体组成，`Theme` 是二者的组合：

| 类型 | 内容 | 取值位置 |
|---|---|---|
| `ColorTokens` | 颜色令牌：`page`、`card`、`inset`、`text_title`、`text_body`、`text_muted`、`accent`、`accent_hover`、`accent_pressed`、`accent_fg`、`surface`、`surface_hover`、`surface_pressed`、`surface_solid`、`track`、`avatar_ring`、`avatar_surface`、`border`、`disabled_bg`、`disabled_fg`、`success`、`warning`、`danger`、`chart_line`、`chart_fill`、`chart_grid`、`chart_reference` | `theme().colors` |
| `Metrics` | 度量令牌：`radius`、`control_h`、`pad_control`、`radius_card`、`pad_card`、`radius_inset`、`pad_inset`、`font_display`、`font_title`、`font_body`、`font_caption` | `theme().metrics` |

界面取色只访问 `theme().colors` / `theme().metrics`，不写死字面值（组件的逃生口除外）。

## 2. 接口

| 函数 | 说明 |
|---|---|
| `light_theme()` | 浅色主题，令牌默认值即 `theme.cppm` 顶部的 `k*` 常量 |
| `dark_theme()` | 深色主题，用于监控、工具类窗口 |
| `theme()` | 当前主题引用，启动时为浅色 |
| `set_theme(Theme)` | 整体替换主题并发射 `theme_changed()` |
| `theme_changed()` | `Signal<const Theme &>`，主题替换后触发 |

```cpp
import yuri.ui;

yuri::ui::theme::set_theme(yuri::ui::theme::dark_theme()); // 切到深色，所有主题化控件自动重建样式
```

## 3. 新增令牌

按类别补字段并给出浅色默认值，`ColorTokens` 与 `Metrics` 都在 `theme.cppm` 顶部定义：

```cpp
struct ColorTokens {
  yuri::graphics::Color surface_solid = kSurfaceSolid; // 实心底色
  // ...
};

struct Metrics {
  float radius_card = 24.0f;        // 资料卡圆角
  Insets pad_card { 24.0f, 22.0f }; // 资料卡内边距
  // ...
};
```

新增令牌后同步 `dark_theme()` 的取值，否则深色主题会退回浅色默认值。

## 4. 控件接入 Themed<>

`Themed<Derived, Style>` 统一了四件套：`style_` 样式快照、`source_` 样式来源、`override_`
覆盖回调、`theme_conn_` 主题订阅连接。派生类提供两个入口：

```cpp
struct FooStyle {
  yuri::graphics::Color background = 0; // 背景颜色
};

/** 示例控件。 */
class Foo final : public Widget, public Themed<Foo, FooStyle> {
public:
  /**
   * 设置背景颜色（逃生口）；样式来源切换为 Custom。
   * @param color 背景颜色
   */
  void set_background(yuri::graphics::Color color);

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
4. 需要变体或角色时参照 `Button::set_variant`、`Label::set_role`、`Border::set_variant`：
   切回 `StyleSource::Themed` 后 `restyle()`；
5. `theme_conn_` 由混入在最开始订阅，控件自身如需额外连接，同样把连接句柄放在成员列表最后。

## 5. 现有主题化控件

| 控件 | 样式类型 | 变体 / 角色入口 |
|---|---|---|
| `Button` | `ButtonStyles`（四态快照） | `ButtonVariant`：`Default`、`Primary`、`Ghost` |
| `Label` | `LabelStyle` | `LabelRole`：`Display`、`Title`、`Body`、`Caption` |
| `Border` | `CardStyle` | `CardVariant`：`Card`、`Inset` |
| `Avatar` | `AvatarColors` | 无变体，只有颜色逃生口 |

`Themed` 同时提供 `set_style(const Style &)`（自定义快照，切 Custom）与
`set_style_override(std::function<void(Style &, const Theme &)>)`（在主题样式上逐字段微调，
保持跟随主题）。按钮样式的完整说明见 [控件样式](ui-style.md)。

## 6. DSL 与主题

- 用节点的语义入口（`role(...)`、`ButtonVariant`）写界面，主题切换时自动更新。
- 用 `color(...)`、`background(...)`、`colors(...)` 这类逃生口写死值后，控件切到 Custom，
  之后不再跟随主题。需要兼顾两者时，把主题令牌当参数传入：

```cpp
const auto &tokens = yuri::ui::theme::theme();
auto *card = dsl::mount_into(
  parent,
  dsl::Border().background(tokens.colors.card).radius(tokens.metrics.radius_card)
);
```

- 属性绑定里的颜色同理：绑定的属性值自身决定是否跟着主题走；希望跟随主题时，在
  `set_theme` 之后重新取 `theme().colors` 写回属性。

## 7. 注意

- `set_theme` 会同步发射信号，主题化控件当场重建样式并标记布局失效；不要在绘制过程中切换。
- `theme()` 返回的是引用，`set_theme` 之后此前取得的引用仍然有效，但其中数值已改变。
- 暗色主题目前只覆盖 `ColorTokens`，`Metrics` 与浅色一致。
