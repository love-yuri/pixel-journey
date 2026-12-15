# DSL

`src/ui/dsl/`，`import yuri.ui.dsl;`（`yuri.ui` 也包含），`namespace dsl = yuri::ui::dsl;`。
节点只记录属性，挂载时才创建控件；节点只能消费一次，子控件由父控件持有。

```cpp
yuri::ui::Widget *content = nullptr;
auto *root = dsl::mount_into(
  parent,
  dsl::VBox().spacing(8).ref(content)(
    dsl::Label("标题").size(20),
    dsl::HBox().spacing(6)(
      dsl::PrimaryButton("确定").on_click([this] { submit(); }),
      dsl::Button("取消").on_click<&Dialog::cancel>(this)
    )
  )
);
```

- `mount_into(parent, node)`：新建并挂载，返回控件指针。
- `node.take()`：取出 `Create`（`std::move_only_function<Widget *(Widget &)>`），拼动态列表用。
- `node.mount(target)`：只给已有控件配布局和属性并追加子节点，Box、Grid、Stack 可用。ScrollArea 可挂载到已有滚动区域，传入普通控件时会为其安装布局并创建滚动区域。

链式方法接收右值，存进变量后要 `std::move(node).size(20)` 继续链。

## 通用属性

| 方法 | 说明 |
|---|---|
| `margin(lr, tb)` / `margin(Insets)` / `margin_bottom(v)` | 外边距，只由父布局预留 |
| `width` / `height` / `min_width` / `max_width` / `min_height` / `max_height` | 期望尺寸与约束，不设则按内容测量 |
| `fixed_size(w, h)` | 固定宽高，覆盖 min / max |
| `flex(v)` | 弹性权重，`0` 不参与伸缩 |
| `visible(bool)` / `hidden()` | 可见性 |
| `enabled(bool)` | 是否允许子树参与鼠标命中 |
| `align(Alignment)` / `halignment(...)` / `valignment(...)` | 控件在父布局中的对齐 |
| `hcenter()` / `vcenter()` / `center()` | 居中 |
| `bind(fn)` | 自定义绑定，见下 |

应用顺序：margin → 期望尺寸 → min/max → flex → fixed_size → visible → 对齐 → bind。
`fixed_size` 在 min/max 之后，所以会覆盖；绑定在最后，能覆盖 `visible`。

## 子节点

```cpp
std::vector<dsl::Create> rows;
for (const auto &song : songs) rows.push_back(dsl::Button(song.name).take());
dsl::ScrollArea()(std::move(rows));
```

容器用 `operator()` 接收子节点。可混用节点和 `Create`，按声明顺序追加。
`Border` 只提供单节点重载，一次传入多个节点或向量会编译失败。

## 属性和表达式

```cpp
using yuri::ui::Property;
Property<bool> logged_in, loading;
Property<int> count;
Property<std::string> nickname{"未登录"};
Property<yuri::graphics::Color> accent{0xff287ac5};

dsl::mount_into(parent, dsl::VBox(12).padding(20)(
  dsl::Label(nickname).color(accent).visible(logged_in),
  dsl::Label(count.map([](int n) { return std::format("共 {} 首歌曲", n); })),
  dsl::Button("扫码登录").visible(!logged_in).enabled(!loading),
  dsl::Button("播放").enabled(logged_in && !loading && count > 0)
));
```

属性在挂载时回放当前值，输入变化时重新求值。表达式支持 `map`、`!`、`&&`、`||` 和比较运算，
左边使用属性或表达式，右边可以是常量。多个子表达式使用同一个属性时只订阅一次。
临时表达式由订阅持有，控件销毁时自动断开。后台线程写入 `Property` 会投递到 UI 线程。
大列表分页可在 UI 线程调用 `songs.update([&](auto &rows) { rows.append_range(page); })`。

| 节点 | 可绑定的属性 |
|---|---|
| 全部 | `enabled`、`visible`、`width`、`height`、最小和最大宽高、`flex` |
| Label | `text`、`color`、`size`、`role` |
| Button | `text` |
| Image / Avatar | `source`，以及图片的 `radius` 和头像的 `fallback` |
| Border | `background`、`radius` |
| ProgressBar / Sparkline | `progress`、`fill` / `samples`、`reference`、`min_scale` |

## ref

```cpp
yuri::ui::components::Label *title = nullptr;
dsl::mount_into(parent, dsl::Label("标题").ref(title));
title->set_text("新标题");
```

子节点全部创建后才回写，变量生命周期要长于 `Create`；一个节点只能一个 `ref`。具体控件类型
（`Label *`、`Button *`）编译期转换；容器节点实际创建的是通用 `Widget`，运行时 `dynamic_cast`
校验，类型不符抛 `std::logic_error`。

## bind

```cpp
auto *card = dsl::mount_into(
  parent,
  dsl::Border().radius(12).bind([this](yuri::ui::Widget &widget) {
    auto *const border = static_cast<yuri::ui::components::Border *>(&widget);
    return accent_color.bind([border](const yuri::graphics::Color color) {
      border->set_background(color);
    });
  })
);
```

`fn` 收到新建控件，返回 `Connection` 或 `Scope`，连接归控件。绑定在子节点创建**之前**应用，回调里拿不到
本节点的子控件。节点自带绑定的有 `Label::text(property)`、`Avatar::image(property)`、
`ProgressBar::progress(property)`、`Sparkline::samples(property)`。

## custom

```cpp
auto *card = dsl::mount_into(parent, dsl::custom([](yuri::ui::Widget &parent) {
  auto *const widget = new MyWidget(&parent);
  widget->setup();
  return widget;
}).margin(0.0f, 12.0f).hcenter());
```

工厂负责创建控件和内部子控件，DSL 只应用通用属性并回写 `ref`。

## dump

```cpp
root->update_layout();
std::print("{}", dsl::dump(*root)); // 类型、层级、margin、size、preferred、visible
```

## 错误

| 情况 | 异常 |
|---|---|
| 重复为同一个 `Border` 设置子节点、重复 `ref`、`Stack` 下标越界、`custom` 的 `ref` 类型不符 | `std::logic_error` |
| `custom` 的创建函数为空 | `std::invalid_argument` |

构建异常原样上抛，失败后 `parent` 状态未定义。

## 节点

| 节点 | 工厂 | 控件 |
|---|---|---|
| [盒布局](box.md) | `VBox`、`HBox` | `Widget` + `VBoxLayout` / `HBoxLayout` |
| [堆叠](stack.md) | `Stack` | `Widget` + `StackLayout` |
| [等分网格](grid.md) | `Grid` | `Widget` + `UniformGridLayout` |
| [滚动区域](scroll_area.md) | `ScrollArea` | `ScrollArea` |
| [文字](label.md) | `Label` | `Label` |
| [按钮](button.md) | `Button`、`PrimaryButton`、`SecondaryButton` | `Button` |
| [卡片](border.md) | `Border` | `Border` |
| [图片](image.md) | `Image` | `Image` |
| [头像](avatar.md) | `Avatar` | `Avatar` |
| [分隔线](divider.md) | `Divider` | `Divider` |
| [进度条](progress_bar.md) | `ProgressBar` | `ProgressBar` |
| [折线趋势](sparkline.md) | `Sparkline` | `Sparkline` |
