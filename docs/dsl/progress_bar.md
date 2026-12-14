# ProgressBar 进度条

`ProgressBar` → `ProgressBarNode`（`src/ui/dsl/progress_bar.cppm`），控件
`yuri::ui::components::ProgressBar`：只读圆角进度条，取值 `0 ~ 1`。

```cpp
yuri::ui::components::ProgressBar *download = nullptr;
dsl::mount_into(
  parent,
  dsl::VBox().spacing(6).children(
    dsl::ProgressBar().progress(progress).ref(download).height(6), // 绑定 Property<float>
    dsl::ProgressBar().progress(0.4f).colors(0xffe4e8ef, 0xff2f9e6e),
    dsl::Label("").text(progress, [](const float v) {              // 百分比自己配 Label
      return std::format("{:.0f}%", v * 100.0f);
    })
  )
);
```

| 方法 | 说明 |
|---|---|
| `progress(float)` | 固定进度，超出范围截断 |
| `progress(Property<float> &)` | 绑定进度，立即回放当前值；与上一个互斥，后设置者生效 |
| `colors(track, fill)` | 轨道 / 填充色，默认 `0xffe4e8ef` / `0xff287ac5` |
| `fill(Property<yuri::graphics::Color> &)` | 只绑填充色，轨道沿用 `colors` 或默认值 |
| `ref(ProgressBar *&)` | 回写指针 |

- 期望高度默认 `6`，圆角 = 高度 / 2；填充宽度 = 控件宽 × 进度。
- `set_progress` 会标记布局失效（填充矩形在布局阶段算）。
- 颜色是固定值，不跟主题；需要时传 `yuri::ui::theme::theme().colors.track` / `accent`。
