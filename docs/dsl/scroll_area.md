# ScrollArea 滚动区域

`ScrollArea` → `ScrollAreaNode`（`src/ui/dsl/scroll_area.cppm`），控件
`yuri::ui::components::ScrollArea`：子节点垂直堆叠，超出高度时滚轮滚动并显示自动淡出的滚动条。

```cpp
yuri::ui::components::ScrollArea *list = nullptr;
dsl::mount_into(
  parent,
  dsl::ScrollArea()
    .spacing(6)
    .padding(yuri::ui::layout::Insets(12.0f, 16.0f))
    .height(420)
    .ref(list)
    .children(dsl::Label("第一项"), dsl::Label("第二项"))
);

connect<&Page::on_scroll_changed>(list->scroll_changed); // Signal<float>，参数是当前偏移
```

| 方法 | 说明 |
|---|---|
| `spacing(float)` | 相邻条目间距，负值按 `0` 处理 |
| `padding(float)` / `padding(Insets)` | 内容内边距，上下计入可滚动高度 |
| `children(...)` / `children(std::vector<Create>)` | 追加条目 |
| `ref(ScrollArea *&)` | 回写控件指针 |

- 条目挂到内部内容层，水平铺满“视口宽 − 内边距 − 滚动条槽”。
- 期望高度 = 内容高 + 上下内边距；要固定视口高度用 `height(...)` / `fixed_size(...)`，或让父
  布局拉伸。
- 运行时：`scroll_offset()`、`max_scroll()`、`scroll_changed`。
