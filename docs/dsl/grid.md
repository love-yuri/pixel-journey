# Grid 等分网格

`Grid` → `GridNode`（`src/ui/dsl/grid.cppm`），创建通用 `Widget` 并设置
`UniformGridLayout`：按列等分，单元格等宽等高，行优先填充。

```cpp
dsl::Grid(4).spacing(12).children(
  dsl::Label("每日推荐").content_align(yuri::ui::layout::Alignment::Center),
  dsl::Label("排行榜").content_align(yuri::ui::layout::Alignment::Center),
  dsl::Label("收藏").content_align(yuri::ui::layout::Alignment::Center),
  dsl::Label("最近播放").content_align(yuri::ui::layout::Alignment::Center)
);
```

| 方法 | 说明 |
|---|---|
| `Grid(int columns)` | 列数，小于 `1` 按 `1` 处理 |
| `spacing(float)` | 单元横纵间距，负值按 `0` 处理 |
| `children(...)` / `children(std::vector<Create>)` | 追加子节点 |
| `ref(Widget *&)` | 回写容器指针 |
| `mount(Widget *target)` | 给已有控件换布局并追加子节点 |

- 行数 = 子控件数 / 列数向上取整，只有可见子控件参与排列。
- 子控件扣除外边距后铺满单元，尺寸受自身 min / max 约束；单元内的对齐不生效，要内容居中用
  控件自己的 `content_align`。
- 容器期望尺寸 = 最宽单元 × 列数、最高单元 × 行数，加上间距。
