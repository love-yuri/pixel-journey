# Border 卡片

`Border` → `BorderNode`（`src/ui/dsl/border.cppm`），控件 `yuri::ui::components::Border`：
背景 + 统一圆角 + 内边距，最多一个子节点。

```cpp
yuri::ui::components::Border *card = nullptr;
dsl::mount_into(
  parent,
  dsl::Border().background(0xffffffff).border(0xffd9e1eb).radius(16).padding(20, 16).ref(card)
    .children(
      dsl::VBox().spacing(8).children(   // 多内容就放一个容器，Border 只收一个子节点
        dsl::Label("正在播放").role(yuri::ui::components::LabelRole::Caption),
        dsl::Label("晴天").size(20)
      )
    )
);
```

| 方法 | 说明 |
|---|---|
| `background(yuri::graphics::Color)` | 背景色，支持透明度，默认透明 |
| `border(yuri::graphics::Color, float width = 1.0f)` | 边框，宽度 `0` 不画 |
| `radius(float)` | 圆角，只作用于背景和边框，不裁剪子控件 |
| `padding(lr, tb)` / `padding(v)` | 内边距 |
| `children(...)` / `children(std::vector<Create>)` | 0 或 1 个子节点，多了抛 `std::logic_error` |
| `ref(Border *&)` | 回写控件指针 |

- 子控件排在扣除内边距的区域，期望尺寸 = 子控件 + 外边距 + 内边距。
- 布局只排第一个可见子控件，不要绕过 DSL 塞多个。
- 主题化控件，`CardVariant::Card` / `Inset`；`background` / `radius` / `padding` 会把样式来源
  切成 Custom，想保留主题跟随用 `set_variant` / `set_style_override`。
