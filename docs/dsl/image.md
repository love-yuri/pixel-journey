# Image 图片

`Image` → `ImageNode`（`src/ui/dsl/image.cppm`），控件 `yuri::ui::components::Image`：
按圆角裁剪、铺满控件；不给图就先建空控件。

```cpp
yuri::ui::components::Image *cover = nullptr;
dsl::mount_into(
  parent,
  dsl::HBox().spacing(12)(
    dsl::Image().image(cover_image).radius(6).fixed_size(64, 64), // 已解码图片，可多控件共享
    dsl::Image().data(png_bytes).width(120).ref(cover)            // 编码数据，控件自己解码
  )
);
```

| 方法 | 说明 |
|---|---|
| `source(image)` / `image(image)` | 已解码图片，空指针表示不显示 |
| `data(std::string_view)` | 编码后的字节，延迟解码；与 `image` 互斥，后设置者生效 |
| `radius(float)` | 圆角，只影响绘制裁剪 |
| `ref(Image *&)` | 回写指针 |

- 不设 `width` / `height` 时期望尺寸取图片原始尺寸；设图片会清空期望尺寸，DSL 在通用属性之前
  设图，所以 `width` / `height` / `fixed_size` 仍生效。
- 按控件边界拉伸绘制，不保持宽高比。
- 异步图片：用 `fixed_size` 占位，通过 `.source(picture)` 绑定 `Property<ImagePtr>`。绑定更新时保留显式期望尺寸。
