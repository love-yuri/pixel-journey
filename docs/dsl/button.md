# Button 按钮

`Button` / `PrimaryButton` / `SecondaryButton` → `ButtonNode`（`src/ui/dsl/button.cppm`），
控件 `yuri::ui::components::Button`，四态样式（Normal / Hovered / Pressed / Disabled）跟随主题。

```cpp
dsl::HBox().spacing(8)(
  dsl::PrimaryButton("保存").on_click([this] { save(); }),
  dsl::SecondaryButton("取消").on_click<&Dialog::cancel>(this),
  dsl::Button("更多", yuri::ui::components::ButtonVariant::Ghost).enabled(false)
);

// 需要动态接线就直接连信号，连接归按钮
yuri::ui::components::Button *refresh = nullptr;
dsl::mount_into(parent, dsl::Button("刷新").ref(refresh));
connect(refresh->clicked, [this] { reload(); });
```

| 方法 | 说明 |
|---|---|
| `Button(text, ButtonVariant = Default)` | 变体：`Default`、`Primary`、`Ghost` |
| `PrimaryButton(text)` / `SecondaryButton(text)` | 主操作 / 次操作 |
| `on_click(std::move_only_function<void()>)` | 追加点击回调，可多次调用，按注册顺序执行 |
| `on_click<&Class::method>(T *obj)` | 无参成员函数，`obj` 须在连接存续期有效 |
| `enabled(bool)` / `enabled(source)` | 是否启用 |
| `IconButton(path)` | 带 SVG 图标的按钮 |
| `ref(Button *&)` | 回写指针 |

- 触发条件：启用状态 + 按钮内按下 + 按钮内松开。
- 期望尺寸取四种状态内容尺寸的最大值，切换状态不跳动；最小尺寸 `80 × 32`，可用 `min_*` /
  `fixed_size` 覆盖。
- 样式定制用控件的 `set_style` / `set_style_override`，见 [控件样式](../ui-style.md)。
