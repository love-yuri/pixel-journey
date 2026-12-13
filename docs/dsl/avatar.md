# Avatar 头像

`Avatar(diameter, ring_width)` → `AvatarNode`（`src/ui/dsl/avatar.cppm`），控件
`yuri::ui::components::Avatar`：外环 + 圆形内底 + 占位文字 + 图片。

```cpp
yuri::ui::components::Avatar *avatar = nullptr;
dsl::mount_into(
  parent,
  dsl::HBox().spacing(12).children(
    dsl::Avatar(96, 4).image(profile.avatar_image).ref(avatar), // 图片为空时显示占位文字
    dsl::Label("").text(profile.nick_name)
  )
);
```

| 方法 | 说明 |
|---|---|
| `Avatar(diameter, ring_width)` | 外径 + 外环宽度，控件按 `diameter × diameter` 固定尺寸 |
| `fallback(std::string_view)` | 没有图片时的占位文字 |
| `colors(ring, background, foreground)` | 覆盖三处颜色（逃生口，切 Custom） |
| `image(Property<yuri::graphics::ImagePtr> &)` | 绑定头像图片，立即回放当前值 |
| `ref(Avatar *&)` | 回写指针 |

- 内圆半径 = `diameter / 2 - ring_width`，占位字号 = `diameter * 0.4`，都在构造时算好；改尺寸
  只改边界，环和字号不跟着变。
- 默认颜色取 `theme.colors.avatar_ring` / `avatar_surface` / `text_muted`。
