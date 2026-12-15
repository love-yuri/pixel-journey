# Box 盒布局

`VBox` / `HBox` → `BoxNode`（`src/ui/dsl/box.cppm`），创建通用 `Widget` 并设置
`VBoxLayout` / `HBoxLayout`。

```cpp
dsl::VBox().spacing(10)(
  dsl::Label("播放列表").size(18),
  dsl::Divider(),
  dsl::HBox().spacing(6)(
    dsl::PrimaryButton("全部播放"),
    dsl::SecondaryButton("收藏")
  )
);
```

| 方法 | 说明 |
|---|---|
| `VBox(Alignment)` / `HBox(Alignment)` | 整组子控件在主轴上对齐，只取对应方向的分量，默认 `Stretch` |
| `content_align(Alignment)` | 同上，链式设置 |
| `spacing(float)` | 相邻子控件间距 |
| `padding(float)` / `padding(Insets)` | 四周内边距，参与测量 |
| `operator()(...)` / `operator()(std::vector<Create>)` | 追加子节点 |
| `ref(Widget *&)` | 回写容器指针 |
| `mount(Widget *target)` | 给已有控件换布局并追加子节点 |

- `Stretch` 把多余空间按 `flex` 权重分给子控件；`Left` / `Center` / `Right`（或 `Top` /
  `Center` / `Bottom`）整组对齐，子控件保持期望尺寸。
- 交叉轴方向由子节点自己的 `align` / `halignment` / `valignment` 决定。
- 空间不足时按最小尺寸分摊收缩；容器期望尺寸是可见子控件 + 外边距 + 间距的累加。
- 容器是通用 `Widget`，要背景圆角就套一层 [`Border`](border.md)。
