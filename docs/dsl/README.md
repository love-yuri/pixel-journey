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
- `node.mount(target)` 给已有控件配布局和属性并追加子节点，Box、Grid、Stack / Layers 可用。ScrollArea 和 ViewBox 可挂载到同类型控件，传入普通控件时会为其安装布局并创建相应容器。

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
| Slider | 经 `property` 绑定 `set_value`、`set_track`、`set_fill` |

## 条件与自定义组件

```cpp
dsl::When(profile.logged_in)
  .then(dsl::Component<ProfileValidity>())
  .otherwise(dsl::PrimaryButton("扫码登录").on_click([this] { show_qr_panel(); }));

dsl::Switch(login_state).keep_alive()(
  dsl::Case(LoginState::Account, account_panel()),
  dsl::Case(LoginState::QrCode, qr_panel())
);

dsl::Component<SongItem>(index, song, false)
  .height(68).margin(12, 0)
  .property<&SongItem::set_cover>(cover)
  .configure([](SongItem &row) { row.setSelected(true); })
  .on<&SongItem::doubleClicked, &FavoritesPage::on_song_double_clicked>(this);
```

- `visible` 保留控件。隐藏时不参与布局和命中测试。
- `When` 和 `If` 等价。只创建命中的分支，离开时销毁，未提供 `otherwise` 时折叠空容器。
- `Switch` 按声明顺序选择第一个匹配的 `Case`，默认销毁旧分支。`keep_alive()` 按需创建并保留访问过的页面。
- 可重复挂载的分支应使用可重复调用的工厂。回调捕获值或长寿命状态，避免保存已销毁分支的 `ref`。
- `Component<W>` 按值保存参数，在末尾传入父控件指针。需要引用语义时用 `std::ref`。
  `property` 指定设置函数，`configure` 接收 `W &`，`on` 指定信号成员，连接由组件管理。
- `on<&W::signal, &Receiver::method>(object)` 把信号参数原样传给成员函数。
  `on_double_click<&Receiver::method>(object)` 忽略双击参数，调用无参成员函数。
  接收对象须在连接期间保持有效。需要捕获额外状态时仍可用 `on<&W::signal>(lambda)`。
- 没有专用节点的控件（如 `DragHandle`）直接用 `Component<W>`，设置函数通过 `property` 绑定属性。

## 叠层

`Layers()` 与 `Stack()` 返回同一个 `StackNode`，区别是一次只显示一页，还是把可见子节点全部叠放：

| | `Stack()` | `Layers()` |
|---|---|---|
| 布局 | `StackLayout` | `LayersLayout` |
| 显示 | 一次一个，`show(index)` 切换 | 可见的全部显示，后声明的在上 |
| 可见性 | 布局接管，不要对子节点用 `hidden()` / `visible` | 不接管，用 `hidden()` / `visible(prop)` 控制每一层 |
| 期望尺寸 | 全部子节点占用尺寸的最大值 | 可见子节点占用尺寸的最大值 |

```cpp
dsl::Border().radius(42).clip_content().background(0xff1b1f2a)( // 圆角裁掉溢出卡片的图层
  dsl::Layers()(
    dsl::Component<MapPanel>(),
    dsl::Border().background(0x66000000).visible(menu_open)    // 蒙层随属性显隐
  )
);
```

- 每一层按 `Stack` 当前页的规则排布：`Stretch` 填满扣除外边距的区域，其它对齐取期望尺寸，再套最小最大约束。
- `index(n)` 只对 `Stack` 有意义，`Layers` 不要设置。
- `Border` 的 `radius` 默认只作用于背景和边框；`clip_content()` 才按圆角裁剪整棵子树，此时描边改画在子控件之上。

## 复合按钮与字体

```cpp
dsl::Button("") // 文字留给内容节点，否则会叠画
  .content(dsl::HBox().spacing(8).margin(12, 6)(
    dsl::Image().image(play_icon).fixed_size(20, 20).vcenter(),
    dsl::Label("播放").vcenter()
  ))
  .on_click([this] { play(); });

static const auto digits = yuri::graphics::font::load_from_file("fonts/DIN-Medium.ttf");
dsl::Label("128").font(yuri::graphics::Font(digits, 48)).color(0xff171834);
```

- `Button::content(node)` 把节点挂进按钮自带的叠层布局。命中、四态背景、`enabled` 和 `clicked` 仍是按钮的，
  多个元素先放进一个容器。
- 复合按钮按内容测量，默认最小尺寸 `80 × 32` 仍然生效；样式的 `padding` 不作用于内容，留白写在内容节点的 `margin` 上。
- `Label::font(Font)` 同时指定字体面和字号，显式 `size` 优先；和 `size` / `color` 一样把样式切成 Custom，不再跟随主题。
- `ButtonStyle::scale` 控制背景与复合内容的视觉缩放，`scale_duration` 以毫秒计。按压和恢复的目标样式分别指定过渡时长，布局和命中区域不变。
- `Image().opacity(0.34f)` 支持常量和属性。`components::vertical_gradient(start, end)` 返回可复用的单列渐变图片，可直接交给 `Image().source(...)` 拉伸显示。
- `combine(left, right, fn)` 支持组合两个可观察输入，结果按函数返回值推导，可用于同时依赖主题和选中状态的颜色绑定。
  `font::load_from_file(path, prefer_bold_fallback = false)` 失败时回退系统字体，字体面加载一次后共享。

## 滑杆与拖柄

```cpp
using yuri::ui::components::DragHandle;
using yuri::ui::components::Slider;
yuri::ui::Property<float> volume{.5f};

dsl::Slider(volume, [&](const float next) { volume = next; })
  .property<&Slider::set_fill>(accent) // 外观用 property 绑定，或用 configure 直接设置
  .configure([](Slider &control) { control.set_metrics(8, 22); });

dsl::Component<DragHandle>(10.f).fixed_size(60, 256) // 构造参数是区分点击与拖动的水平阈值
  .configure([](DragHandle &grip) {                  // 拖柄自身不绘制，外观在 configure 里挂载
    dsl::Layers()(
      dsl::Border().background(0xff7f81a9).radius(4).fixed_size(8, 120).center(),
      dsl::Border().background(0xff2173ed).radius(4).fixed_size(8, 160).center().visible(grip.active)
    ).mount(&grip);
  })
  .on<&DragHandle::clicked>([this] { show_menu(); })
  .on<&DragHandle::dragged>([this](const float delta) { drag(delta); })
  .on<&DragHandle::finished>([this](const bool cancelled) { settle(cancelled); });
```

- `Slider(progress, changed)` 等价于 `Component<Slider>().property<&Slider::set_value>(progress).on<&Slider::changed>(changed)`，
  后面照常链式 `property` / `configure` / `ref` 和通用属性。数值归一化到 `0 ~ 1`，位置由属性或表达式单向驱动；
  `changed` 只在用户操作时发出：按下跳到触点，拖动持续更新，系统中断回滚到按下时的值，写回数据由回调负责。默认触摸高度 `44`。
- `DragHandle` 没有专用节点，用 `Component` 创建。`clicked`：未超过阈值并在控件内释放；`dragged`：相对按下点的水平位移，
  按窗口坐标计算，拖柄自身跟手移动不改变增量；`finished`：手势结束，参数表示是否被系统中断；`active`：悬停或按住期间为 `true`。

## 列表

```cpp
dsl::ForEach(songs).key(&SongInfo::mid).item([](const SongInfo &song) {
  return dsl::Label(song.title);
});

dsl::LazyColumn(songs)
  .item_height(68).overscan(4).prefetch(12)
  .key(&SongInfo::mid)
  .item([this](const SongInfo &song, std::size_t index) {
    return dsl::Component<SongItem>(static_cast<int>(index), song, false)
      .on_double_click([this, mid = song.mid] { play(mid); });
  })
  .on_reach_end([this] { load_more(); });
```

输入可以是 `std::vector<T>` 快照、对应的属性或表达式。键应唯一、稳定且可哈希。
`ForEach` 创建全部行，按新键顺序复用和重排。`LazyColumn` 自带滚动区域，需设置高度或放在能分配高度的拉伸布局中。
固定行高包含外边距。`overscan` 设置视口两侧各自额外挂载的行数。离开挂载范围的控件会被销毁，需持久化的选中状态等应保存在数据模型里。

`prefetch` 单独控制提前多少行触发 `on_reach_end`，不会增加挂载行数。默认值为 0，末行进入视口时触发。正数还会考虑滚轮动画的目标位置。
进入范围时通过调度器分发一次，分发前退出范围或销毁列表会取消请求。追加短页后余量仍不足时继续补页。回调应检查是否已经在加载、是否有下一页及是否需要用户手动重试。

行工厂可选接收第二个参数，即从零开始的下标。数据更新时，同键且相等的行继续复用。
若工厂使用下标，位置变化的行会重建。元素没有相等比较时，每次数据更新重建当前挂载行。
不要在延迟回调里按引用捕获行数据。

## 浮层

```cpp
dsl::IconButton("volume.svg")
  .on_click([this] { volume_open = !volume_open.get(); })
  .popup(dsl::Popup(volume_open)
    .placement(yuri::ui::Placement::Top).gap(8)
    .dismiss_on_outside_press().dismiss_on_escape()
    .content(dsl::Component<VolumeSlider>()))
  .tooltip("音量");

dsl::Component<SongItem>(index, song, false)
  .context_menu(dsl::Menu(
    dsl::MenuItem("播放").on_click([this, mid = song.mid] { play(mid); }),
    dsl::MenuSeparator(),
    dsl::MenuItem("下一首播放").on_click([this, song] { enqueue(song); })
  ));
```

`Popup` 接收可写的 `Property<bool>`，窗口关闭弹窗时会写回 `false`。
弹窗、菜单和提示由锚点所属的窗口按需创建。锚点离开窗口时，关联浮层随之移除。

```cpp
// 模态蒙层：与锚点几何一致，下层控件收不到输入，Esc 关闭
dsl::Popup(menu_open)
  .placement(yuri::ui::Placement::Cover).modal().dismiss_on_escape()
  .content(dsl::Border().background(0x99000000))
  .install(window.content()); // 挂在根控件上就是整个窗口

// 相对锚点居中的对话框，保持内容期望尺寸
dsl::Button("删除").popup(dsl::Popup(confirm_open)
  .placement(yuri::ui::Placement::Center).modal().dismiss_on_escape()
  .content(dsl::Component<ConfirmDialog>()));
```

`placement` 默认 `Bottom`：`Top` / `Bottom` / `Left` / `Right` 贴锚点一侧并按 `gap` 留空，空间不足时翻转；
`Center` 相对锚点居中，`Cover` 与锚点几何完全一致。除 `Cover` 外，自动定位的浮层都会被限制在窗口内。
`modal()` 把浮层放进模态层：外部按下被拦截，到不了下层控件（锚点自己也算外部），也不会关闭它；
需要点击外部关闭时再加 `dismiss_on_outside_press()`。

## ViewBox 设计尺寸

`ViewBox` 只缩放它包住的子树。窗口根控件、同级控件和窗口浮层仍使用逻辑像素。
车机桌面要保持设计宽度、高度随屏幕比例变化时，可以使用 `FitWidth`。

```cpp
yuri::ui::Window window(2560, 1300, "desktop");
namespace dsl = yuri::ui::dsl;
using yuri::ui::components::Stretch;
dsl::ViewBox().design_size(2560, 1300).stretch(Stretch::FitWidth)(
  dsl::Component<Cockpit>()
).mount(&window.content());
```

当窗口内容区为 1280 × 720 时，示例中的 `Cockpit` 按 2560 × 1440 布局，绘制比例为 0.5。
省略 `.stretch(...)` 时默认使用 `Uniform`，同一设计稿会显示为 1280 × 650，上下各留 35 个逻辑像素。

| 适配方式 | 布局和绘制 |
|---|---|
| `Uniform` | 保持比例，完整显示，居中留白 |
| `UniformToFill` | 保持比例，铺满容器，居中裁剪 |
| `FitWidth` | 固定设计宽度，按容器宽高比计算布局高度 |
| `FitHeight` | 固定设计高度，按容器宽高比计算布局宽度 |
| `Fill` | 横纵独立缩放到容器大小 |
| `None` | 原尺寸居中，裁剪溢出部分 |

节点接收一个子树。多个图层可以先用 `Layers()` 组合。省略 `design_size` 或传入 `(0, 0)`
时采用子控件的期望尺寸，测得空尺寸时使用容器可用空间。

鼠标事件自动换算到子控件的本地坐标，留白区域允许鼠标穿透。锚定浮层跟随控件在窗口中的实际位置。
需要对接外部视图时，可用 `.ref(box)` 获取 `components::ViewBox *`，布局后通过
`box->content_transform().map_point(x, y)` 把设计坐标转换到容器本地。转换到窗口逻辑坐标后，
再乘 `window.scale()` 即可得到相应的帧缓冲像素坐标。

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
| 重复为同一个 `Border` 或 `ViewBox` 设置子节点、重复 `ref`、`Stack` / `Layers` 的 `index` 越界、`custom` 的 `ref` 类型不符 | `std::logic_error` |
| `custom` 的创建函数为空、`design_size` 的参数既非两个有限正数也非两个零 | `std::invalid_argument` |

构建异常原样上抛，失败后 `parent` 状态未定义。

## 节点

| 节点 | 工厂 | 控件 |
|---|---|---|
| [盒布局](box.md) | `VBox`、`HBox` | `Widget` + `VBoxLayout` / `HBoxLayout` |
| [堆叠](stack.md) | `Stack`、`Layers` | `Widget` + `StackLayout` / `LayersLayout` |
| [设计尺寸](#viewbox-设计尺寸) | `ViewBox` | `ViewBox` |
| [等分网格](grid.md) | `Grid` | `Widget` + `UniformGridLayout` |
| [滚动区域](scroll_area.md) | `ScrollArea` | `ScrollArea` |
| [文字](label.md) | `Label` | `Label` |
| [按钮](button.md) | `Button`、`PrimaryButton`、`SecondaryButton` | `Button` |
| [卡片](border.md) | `Border` | `Border` |
| [图片](image.md) | `Image` | `Image` |
| [头像](avatar.md) | `Avatar` | `Avatar` |
| [分隔线](divider.md) | `Divider` | `Divider` |
| [进度条](progress_bar.md) | `ProgressBar`、`Slider` | `ProgressBar` / `Slider` |
| 拖柄 | `Component<DragHandle>` | `DragHandle` |
| [折线趋势](sparkline.md) | `Sparkline` | `Sparkline` |
