# Stack 堆叠

`Stack` → `StackNode`（`src/ui/dsl/stack_node.cppm`），创建通用 `Widget` 并设置 `StackLayout`。
同一时间只显示一个子节点。

```cpp
ui::widgets::Widget *pages = nullptr;
dsl::mount_into(
  parent,
  dsl::Stack().index(0).ref(pages).children(
    dsl::VBox().children(dsl::Label("列表页")),
    dsl::VBox().children(dsl::Label("详情页"))
  )
);

auto *const stack = pages->layout<ui::layout::StackLayout>();
stack->show(1);                  // 按位置，越界返回 false
stack->show(*pages->children()[1]); // 按控件，不是直接子节点返回 false
```

| 方法 | 说明 |
|---|---|
| `index(std::size_t)` | 初始显示的子节点，默认 `0`，越界抛 `std::logic_error` |
| `children(...)` / `children(std::vector<Create>)` | 追加子节点 |
| `ref(Widget *&)` | 回写容器指针 |
| `mount(Widget *target)` | 给已有控件换布局并追加子节点 |

- 可见性由布局接管，**不要**对子节点用 `hidden()` / `set_visible`，切换只走 `show`。
- 容器期望尺寸取所有子控件（含隐藏）占用尺寸的最大值，切换不改变容器大小。
- `StackLayout` 另有 `current_index()` / `current_child()`。
