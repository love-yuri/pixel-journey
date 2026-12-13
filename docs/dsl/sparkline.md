# Sparkline 折线趋势

`Sparkline` → `SparklineNode`（`src/ui/dsl/sparkline.cppm`），控件
`yuri::ui::components::Sparkline`：固定长度采样数据的轻量折线图。

```cpp
yuri::ui::components::Sparkline *fps_chart = nullptr;
auto &colors = yuri::ui::theme::theme().colors;
dsl::mount_into(
  parent,
  dsl::Sparkline()
    .samples(fps_history)          // Property<std::vector<float>>，最旧的采样在前
    .reference(60.0f)              // 参考线数值，负值不画
    .min_scale(80.0f)              // 纵轴最小上限，默认 20
    .colors(colors.chart_line, colors.chart_fill, colors.chart_grid, colors.chart_reference)
    .fixed_size(240, 64)           // 不测内容，必须给尺寸
    .ref(fps_chart)
);
```

| 方法 | 说明 |
|---|---|
| `samples(Property<std::vector<float>> &)` | 绑定采样数据，立即回放当前值 |
| `reference(float)` | 参考线数值，`< 0` 不画，默认 `-1` |
| `min_scale(float)` | 纵轴上限的最小值，默认 `20`，避免小幅波动被放大 |
| `colors(line, fill, grid, reference)` | 曲线、填充、网格、参考线 |
| `ref(Sparkline *&)` | 回写指针 |

- 纵轴上限 = `max(min_scale, 最大值 * 1.15)`；少于 2 个采样只画网格和参考线。
- 期望尺寸 `0 × 0`，不给尺寸就看不见：`fixed_size`、`width` + `height`，或让父布局拉伸。
- 默认只有曲线是青色，填充 / 网格 / 参考线透明；数据整体替换，只重绘不重新布局。
