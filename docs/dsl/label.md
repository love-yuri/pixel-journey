# Label 文字

`Label(text)` → `TextNode`（`src/ui/dsl/label.cppm`），控件 `yuri::ui::components::Label`，单行文本。

```cpp
yuri::ui::components::Label *name = nullptr;
dsl::mount_into(
  parent,
  dsl::VBox().spacing(4).children(
    dsl::Label("正在播放").role(yuri::ui::components::LabelRole::Caption),
    dsl::Label("晴天").size(22).ref(name),
    dsl::Label("周杰伦 · 叶惠美").color(0xff536175),
    dsl::Label("").text(profile.nick_name),                       // 绑定字符串属性
    dsl::Label("").text(progress, [](const float v) {             // 绑定并格式化
      return std::format("{:.0f}%", v * 100.0f);
    })
  )
);
```

| 方法 | 说明 |
|---|---|
| `size(float)` | 字号 |
| `color(yuri::graphics::Color)` | 文字颜色 |
| `content_align(Alignment)` | 文字在控件内的对齐 |
| `role(LabelRole)` | `Display` / `Title` / `Body` / `Caption`，按主题取字号和颜色 |
| `text(Property<std::string> &)` | 绑定文字，立即回放当前值 |
| `text(Property<T> &, formatter)` | 绑定并格式化，返回值需可转 `std::string_view` |
| `ref(Label *&)` | 回写指针 |

- `size` / `color` 是逃生口，会把样式来源切成 Custom，之后不跟随主题。
- 同一节点上 `role` 在 `size` / `color` 之后应用，会覆盖它们；要“角色定色 + 单独调字号”，
  挂载后 `caption->set_font_size(12.0f)`（同样切 Custom）。
- 单行，超出显示省略号；控件在父布局的位置用 `align` / `halignment` / `valignment`，
  `content_align` 只管文字在控件内。
