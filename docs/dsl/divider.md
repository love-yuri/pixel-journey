# Divider 分隔线

`Divider` → `DividerNode`（`src/ui/dsl/divider.cppm`），控件 `yuri::ui::components::Divider`，水平线。

```cpp
dsl::VBox().spacing(10).children(
  dsl::Label("播放列表").size(18),
  dsl::Divider().color(yuri::ui::theme::theme().colors.border),
  dsl::Label("下一首").role(yuri::ui::components::LabelRole::Caption)
);
```

| 方法 | 说明 |
|---|---|
| `color(yuri::graphics::Color)` | 线条颜色，默认 `0x33ffffff` |
| `thickness(float)` | 粗细，默认 `1`，负值按 `0`；同时是期望高度 |
| `ref(Divider *&)` | 回写指针 |

- 期望高度 = 粗细，期望宽度 = `0`：`VBox` 里默认 `Stretch` 会拉满，`HBox` 里要自己给
  `width(...)` / `flex(...)`。
- 线条画在控件垂直居中，粗细或宽度为 `0` 时不画。
- 只画水平线；颜色是固定值，不跟主题，需要时显式传主题令牌。
