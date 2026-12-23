# 窗口、平台与事件

窗口不再依赖 GLFW：平台层自己实现事件循环和事件分发，Linux 走 Wayland（waylandpp），Windows 走 Win32。
本文覆盖 `src/platform/`、`src/ui/window/` 以及 `yuri.ui.core` 里的宿主和鼠标路由；
新接触本项目时先读 [代码样式](style.md)，控件外观见 [控件样式](ui-style.md)。

## 最小示例

```cpp
yuri::Application::init();  // 连接显示服务，必须在创建窗口之前、在运行事件循环的线程上调用

yuri::ui::Window window(1080, 720, "Pixel Journey");
auto &content = window.content();  // 窗口不是控件，控件树的根由 content() 给出
content.set_layout(new yuri::ui::layout::HBoxLayout());
static_cast<void>(new yuri::ui::components::Button("首页", &content));

window.show();
yuri::Application::exec();  // 直到全部窗口关闭或调用 Application::quit()
```

## 分工

| 部分 | 位置 | 职责 |
|---|---|---|
| `yuri.platform` | `src/platform/` | 抽象接口：`WindowEvent` 事件类型、`Display` 事件循环、`NativeWindow` 原生窗口、`WakeTarget` |
| 平台后端 | `src/platform/wayland/`、`src/platform/win32/` | 实现 `Display` 与 `NativeWindow`，把系统事件翻译成 `WindowEvent` |
| `WindowBase` | `yuri.ui.core` | 控件树宿主：接收 `WindowEvent`，把指针事件交给 `MouseRouter`，跟踪重绘和指针形状 |
| `Window` | `yuri.ui.window` | 顶层窗口：原生窗口、交换链和帧调度，本身不是控件 |
| `Application` | `yuri.application` | 创建平台连接并驱动事件循环 |

平台后端是第三方屏障：Linux 下的 waylandpp、xkbcommon 只出现在 `yuri.platform.wayland` 的全局模块片段里；
Windows 下的系统头文件统一封装在 `src/win32/win32.cppm`（`module win32;`），`yuri.platform.win32` 与其他
Windows 模块通过 `import win32; win32::xxx` 访问系统 API，避免多模块重复编译 Windows 头文件。上层只导入
`yuri.platform`，看不到任何平台类型。

## 事件循环与按需渲染

```cpp
while (还有窗口) {
    dispatcher.process_pending();                    // UI 线程任务，含到期的延迟任务
    release_window();                               // 释放已请求关闭的窗口
    animation_manager->update();                    // 动画向各自的窗口请求重绘
    display.poll();                                 // 处理平台事件
    for (window : windows) if (window.ready_to_render()) window.render_frame();
    display.wait(next_wakeup());                    // 有事件，或动画期间窗口紧接着要画下一帧时不阻塞
}
```

- **空闲时不占处理器**：没有事件、没有待绘制的窗口时，事件循环阻塞在 `Display::wait()` 上。
  其他线程投递任务（`dispatcher.post`）或定时器到点会唤醒它。
- **只在有请求时绘制**：一帧只在 `needs_redraw()` 为真时绘制。请求来自控件内容变化
  （`mark_layout_dirty`、`set_visible` 等）、`request_repaint()`、鼠标状态变化、动画推进和平台事件。
  悬停路径不变的指针移动不请求重绘。
- **零星重绘等帧回调**：呈现一帧后，窗口等平台回传 `FramePresented`（上一帧已显示）才画下一帧，
  不排队、不阻塞。合成器长时间不回传（窗口被遮挡或最小化）时，每 200 ms 兜底绘制一帧。
- **动画跟随刷新率**：动画推进时下一帧紧接着提交，不等帧回调，由交换链的队列限速
  （Vulkan 的 FIFO 等合成器取走上一帧后才放出下一张帧缓冲），每个刷新周期提交一帧。
  等帧回调再画会赶不上下一个刷新点：提交后回调要过一到两个刷新周期才回传，
  合成器每两个刷新周期才显示一帧，在 144 Hz 的合成器上动画只有 72 fps。
  取帧最多等 100 ms；超时说明合成器没有取走已呈现的帧，这时暂停提前提交、回到等帧回调的节奏，
  合成器再次回传帧回调时恢复。等待期间动画在取到帧缓冲之后按当前时刻重新采样，画面不落后一帧。
- **Win32 上的帧节奏**：系统没有帧回调。`request_frame()` 投递一条私有消息，下一次消息循环把它翻译成
  `FramePresented`；节拍来自阻塞的呈现本身（Direct3D 11 的 `Present(1)`、Vulkan 的 FIFO 队列），
  所以动画期间的帧率同样等于显示器刷新率。窗口被其他窗口完全遮住时 DX11 的 `Present(1)` 不再等待，
  交换链会识别这种状态并用 `DwmFlush()` 等到下一次合成，不会空转。
- **自己驱动事件循环时**：`display.poll()` 可能已经带回 `FramePresented`，处理完要重新判断窗口是否就绪再
  调用 `display.wait()`，否则没有可等待的时限时会一直阻塞到下一条消息；动画期间 `ready_to_render()`
  一直为真，这时同样不能等待，否则动画又会被帧回调拖成一半的刷新率（`render_bench --window` 即此写法）。
- **动画只重绘自己的窗口**：控件通过 `start_animation` 发起的动画，每推进一帧只向该控件所属的窗口
  请求重绘；宿主销毁时自动取消它发起的动画。

`render_bench --on-demand` 在真实窗口上检查这三点：空闲 1 秒、动画 1 秒、再空闲 1 秒，输出各阶段的帧数。

## 平台事件

后端把系统事件翻译成 `platform::WindowEvent`，交给窗口宿主的 `handle_event()`。坐标都是内容区的逻辑像素。

| 事件 | 含义 | 宿主的默认处理 |
|---|---|---|
| `PointerEnter{x, y}` | 指针进入内容区 | 只同步悬停，不发移动回调 |
| `PointerMotion{x, y}` | 指针移动 | 同步悬停，再分发移动 |
| `PointerButton{x, y, button, pressed}` | 按键按下或松开 | 按下先同步悬停再分发；松开只发给收到按下的控件 |
| `PointerAxis{x, y, delta_x, delta_y}` | 滚轮，单位为档（120 为一档） | 沿悬停路径由内向外分发 |
| `PointerLeave` | 指针离开内容区 | 清除悬停，按键捕获保留；按住期间移动事件继续到达 |
| `KeyPress` / `KeyRelease` | 按键，`Key` 取值与 X11 keysym 一致 | 调用 `on_key_press` / `on_key_release` |
| `TextInput` | UTF-8 文本 | 调用 `on_text_input` |
| `Resize{width, height}` | 内容区逻辑尺寸变化 | 根控件铺满内容区 |
| `ScaleChanged{scale}` | 内容缩放变化 | 记录缩放，窗口重建交换链 |
| `FocusChanged` | 输入焦点变化 | `is_focused()` |
| `CloseRequested` | 请求关闭窗口 | `Window::on_closing()` 返回 false 可保留窗口 |
| `FramePresented` | 上一帧已显示 | 允许绘制下一帧 |

需要自定义处理时重写 `WindowBase` 对应的 `on_*` 入口。控件处理器抛出的异常在 `Window::handle_event()`
被捕获并记录，不会穿过平台层的事件派发。

## 鼠标分发

**纯 `Widget` 不参与鼠标分发**：没有悬停和按下状态，也不占虚函数表。需要鼠标的控件继承 `MouseWidget`。

```cpp
class MyKnob : public yuri::ui::MouseWidget {
protected:
  bool on_mouse_press(yuri::platform::MouseButton button, float x, float y) override {
    if (button != yuri::platform::MouseButton::Left) return false;
    grab_mouse();  // 拖出控件后移动和松开仍然到达
    return true;   // 已处理：外层控件收不到这次按下
  }

  bool on_mouse_move(float x, float y) override { /* x, y 是本控件坐标 */ return true; }
};
```

悬停路径、按键捕获和指针捕获集中保存在宿主的 `MouseRouter` 里，控件自身只留查询用的状态位。
一次指针事件的完整链路（平台后端怎样缓冲和合并事件、宿主怎样分派、路由器怎样命中和传播、状态变化
怎样触发重绘和指针形状）见[鼠标事件分发](mouse-dispatch.md)。要点：

- `on_mouse_press()` 和 `on_mouse_wheel()` 返回 `true` 停止向外传播；松开只发给收到按下的控件。
- 按下时先同步悬停，所以 `enter` 总在 `press` 之前；没有移动直接按下也能正确建立悬停路径。
- `intercept_children(x, y)` 让分隔条、滚动条这类画在子控件上方的区域在命中阶段接管。
- `grab_mouse()` 显式捕获指针，拖出控件后移动和松开仍然到达；按下建立的隐式捕获不需要显式调用。
- `set_cursor(shape)` 设置悬停在本控件上时的指针形状，调用后立即生效，离开后自动恢复外层的形状；
  形状随位置变化的控件（分隔条、菜单项）直接在 `on_mouse_move()` 里按位置设置或清除。
- 悬停、按下或捕获状态变化才请求一帧重绘；控件在自己的回调里销毁自己是安全的。
- 没有标题栏的窗口要靠拖动内容区移动时，在按键按下的处理器里调用窗口的 `begin_move()`，之后的拖动由系统接管。
  位置由合成器决定的平台（Wayland）不能用 `set_position()`，只能这样移动窗口。

## 覆盖层

覆盖层（通知、弹出菜单、下拉浮层）属于窗口而不是控件：由 `WindowBase` 持有，窗口绘制在整棵控件树之上，
命中时排在事件入口的子控件之前。控件本身不带覆盖层，纯 `Widget` 不为它付出任何空间或分支。

```cpp
// 通知容器常驻在窗口右上角；外边距是它与窗口边缘的距离
auto *const notifications = new NotificationContainer();
notifications->set_margin(Insets(16.0f));
window.add_overlay(notifications);
```

- `add_overlay(widget)` 接管所有权，要求 `widget` 是没有父控件的新建控件；多个覆盖层按添加顺序由下到上叠放，
  后添加的绘制在上层。`overlays()` 按同样的顺序列出它们。
- 覆盖层的坐标与事件入口相同（内容区的逻辑像素）。它没有处理的按键和滚轮向外传播到事件入口，
  所以入口上的可交互控件仍然能收到覆盖层之下的点击。
- 覆盖层不属于控件树，控件树的布局变化不会使它失效；窗口在内容区每次排列之后调用 `arrange_overlays()`
  重新排列全部覆盖层，锚定到某个控件的浮层在 `layout_children()` 里按最新几何定位。
- `remove_overlay(widget)` 让覆盖层立即脱离窗口，对象延迟到任务队列销毁，可以在覆盖层自己的回调里调用。
  窗口销毁时一并销毁它持有的全部覆盖层。`ContextMenu` 在构造时把自己挂到锚点所在窗口的覆盖层上。

## 调试截图

`yuri.ui.capture` 提供三个入口，都接收 `WindowBase &`，所以接入原生窗口的 `Window` 和测试里不带平台的宿主都能用：

```cpp
auto image = ui::capture(window, window.background());        // ImagePtr，可再处理
ui::save_capture(window, "output/frame.png", window.background()); // 直接落盘 PNG
ui::advance(window);                                          // 无窗口时按帧推进动画
```

- 画面来自离屏渲染：先 `update_layout()` 和 `arrange_overlays()`，再按内容缩放把控件树和可见覆盖层画进
  `rhi::OffscreenTarget`，`readback_rgba()` 读回。不经交换链，不依赖系统截图，窗口不需要可见。
- 必须在 UI 线程调用。`capture()` 只截取当前时刻，不推进动画：事件循环只渲染可见的窗口，隐藏宿主的动画
  会停在启动时刻。无窗口截图时要在等待期间按帧调用 `advance()`（更新帧时钟并采样该宿主的动画），动画结束
  后再 `capture()`；窗口可见时事件循环已经在做这件事，不需要调用。
- `scale` 指定每个逻辑像素输出的像素数，省略时取宿主当前的内容缩放；传大于 1 的值可以导出放大图。
- 读回的是预乘 Alpha；`Image::encode_png()` / `Image::save_png()` 写 PNG 时会还原为直通 Alpha。
  `save_png()` 的路径按 UTF-8 解释，父目录须已存在。

## 调度器

`yuri::ui::dispatcher` 把任务投递到 UI 线程，两个方法都可以在任意线程调用。

```cpp
yuri::ui::dispatcher.post([widget] { widget->set_text("完成"); });           // 下一轮事件循环执行，并唤醒事件循环
yuri::ui::dispatcher.post_delayed(std::chrono::milliseconds(300), [&] { /* 延迟执行 */ });
```

- `post()` 立即唤醒阻塞中的事件循环；`post_delayed()` 不唤醒，事件循环按 `next_deadline()` 安排等待时间。
- `Application::init()` 登记唤醒方式（`set_wake`），自建事件循环的程序需要自己登记。
- `process_pending()` 由事件循环调用，执行全部已投递和已到期的任务。

定时任务（`yuri::timer::timeout`）的回调在后台线程执行，访问控件前照旧用 `dispatcher.post` 回到 UI 线程，
见[动画](animation.md)。

### 控件成员协程

导入 `yuri.ui`，让控件公开继承 `yuri::ui::runtime::AsyncLifetime`。在 UI 线程调用
返回 `DetachedTask` 或 `Task<T>` 的成员函数，函数会立即执行到第一个挂起点。下面的 `decode` 是不依赖控件的解码函数。

```cpp
namespace rt = yuri::ui::runtime;

rt::DetachedTask Thumbnail::load(const std::string path) {
  co_await rt::background();
  auto image = decode(path);
  co_await rt::ui_thread();
  set_image(std::move(image));
}
```

无需等待结果时用 `DetachedTask`，它省去结果共享状态，未捕获异常会写入日志。
每次挂起时由可移动的 `PendingTask` 独占帧，恢复前移交所有权，取消时自动释放。
工作线程通过 `thread_manager->post()` 接收无返回值任务。

- 跨挂起点使用的数据应按值传入。后台只读写独立数据，不访问控件、指向控件的引用或借用其内存的视图。
- 框架在每次调度和恢复前检查控件的弱引用。销毁控件不会中断正在执行的工作，
  但会阻止下次恢复。取消时帧内对象可能在后台析构。
- 丢弃 `Task<T>` 不会取消任务。需要结果时用 `co_return` 返回，调用方在完成后通过
  `task.result.get()` 取值或接收异常。取消对应 `std::future_errc::broken_promise`。
  UI 线程不能阻塞等待需要它来恢复的协程。

## 从 `glfw::Window` 迁移

| 旧写法 | 新写法 |
|---|---|
| `yuri::glfw::Window`、`yuri::glfw::TransparentWindow` | `yuri::ui::Window`、`yuri::ui::TransparentWindow` |
| `new Child(&window)`、`window.set_layout(...)` | `new Child(&window.content())`、`window.content().set_layout(...)` |
| `Application::instance()->add(&window)` | 不需要，窗口创建时自动登记 |
| `window.draw_frame()` | `window.render_frame()`，由事件循环调用 |
| `glfw::CursorType` | `platform::CursorShape` |
| `window()->set_cursor(shape)`，离开时改回箭头 | 悬停控件上 `set_cursor(shape)`，离开后自动恢复 |
| `class X : Widget` 加 `on_mouse_left_pressed` 等处理器 | `class X : MouseWidget` 加 `on_mouse_press(button, x, y)` |
| `on_mouse_*` 没有返回值，事件总是发到每一层 | 处理器返回 `bool`，`true` 停止向外传播 |
| 容器重写 `mouse_left_pressed` 抢在子控件之前处理 | 重写 `intercept_children(x, y)`，或让子控件处理 |
| `update_hover_state` / `clear_hover_state` | 宿主同步悬停；需要时调用 `mouse_router().hover(x, y)` |
| `widget.set_overlay(new NotificationContainer())` | `window.add_overlay(new NotificationContainer())`，覆盖层属于窗口 |
| 拖动内容区时逐帧 `set_position(x, y)` | 按下时调用 `window.begin_move()`，由系统接管拖动 |
| `dispatcher.processPending()` | `dispatcher.process_pending()` |
| `AppHost`、`injector.get_required_service<AppHost>()` | 已删除 |

## 平台后端

| 后端 | 平台 | 状态 |
|---|---|---|
| `yuri.platform.wayland` | Linux / Wayland | 已验证。需要 `xdg_wm_base`、`wl_compositor`、`wl_shm`；可选 `wp_viewporter`、`wp_fractional_scale_manager_v1`、`wp_cursor_shape_manager_v1`、`zxdg_decoration_manager_v1` |
| `yuri.platform.win32` | Windows | 已验证（Windows 11，RTX 4060 Laptop 与 Radeon 780M，148 Hz，125% 缩放）：窗口、事件循环、按需渲染、改尺寸、DPI 换算、透明窗口 |

`WindowHints` 的各项由后端按平台能力实现，不支持的项目被忽略：

- `transparent`：帧缓冲按预乘 Alpha 与桌面合成。Wayland 向交换链请求预乘合成模式；Win32 用空区域的
  `DwmEnableBlurBehindWindow` 让 DWM 按窗口像素的 Alpha 合成。**Windows 上透明窗口需要 Direct3D 11
  后端**：本机的 NVIDIA 驱动对 Vulkan 的 Win32 表面只报告 `Opaque` 一种合成模式，Vulkan 交换链拿不到
  预乘合成，会退回不透明。`render_bench --transparency` 检查这一点。
- `decorated`：Wayland 通过装饰协议协商，没有装饰协议的合成器自行决定；Win32 去掉标题栏（`WS_POPUP`，
  可缩放时保留 `WS_THICKFRAME`）。
- `resizable`：限制最小和最大内容尺寸。
- `floating`、`tool_window`、`focus_on_show`：Wayland 上由合成器的窗口规则决定；Win32 分别对应
  `WS_EX_TOPMOST`、`WS_EX_TOOLWINDOW`、显示时不激活（`SW_SHOWNOACTIVATE`）。
- `centered`：首次创建时在主显示器工作区居中，默认开启。Win32 按窗口外框尺寸计算左上角；窗口比
  工作区大时贴住工作区左上角。Wayland 的窗口位置由合成器决定，忽略该项。

窗口的初始缩放在创建时由 `ui::Window` 向原生窗口读取，因为 Win32 在窗口创建时没有缩放事件；
此后显示器 DPI 变化时才回传 `ScaleChanged`。

Windows 上后端以 Per-Monitor V2 DPI 感知运行：系统投递的是物理像素，后端按窗口当前的 DPI 把鼠标坐标、
`WM_SIZE` 和窗口尺寸在物理像素与逻辑像素之间换算，`Resize` 报告逻辑尺寸，`pixel_size()` 报告帧缓冲尺寸。
Windows 上没有 Fontconfig，内置字体路径加载失败时 `font::load_from_file` 回退到系统字体目录里的
微软雅黑、Segoe UI 等候选字体。

Linux 上 `waylandpp` 自带的 `wl_surface` 绑定止于 v5，后端把 `wl_compositor` 绑定在 v5；
`xdg-shell` 等协议由 `wayland-scanner++` 在构建时生成到 `build/` 下。
`waylandpp` 的 `read_intent` 被移动之后，临时对象析构时仍会取消读取意图，所以必须直接初始化，
不能先放进 `optional` 之类的容器再 `read()`，否则 `wl_display_read_events()` 会永远等待。

新后端实现 `Display` 与 `NativeWindow` 即可：必选操作是纯虚函数，可选操作默认不做任何事。
后端是一个只导出 `connect()` 的单文件模块，不能挂在 `yuri.platform` 下（接口模块与后端互相导入会被 CMake
判为循环依赖），由 `Application` 在编译期选择。

## 开销

命中检测的成本主要是逐个扫描兄弟控件，改造前后都是这样（每个候选控件约 0.65 ns，与兄弟数量成正比）。
和改造前相比，一次指针移动的分发开销在下面的量级（新旧两个构建交替运行，各取 24 棵控件树的最优值）：

| 场景（20 个面板 × 12 个叶子，3 层） | 改造前 | 改造后 |
|---|---|---|
| 全部可交互，逐个划过叶子 | 30 ns | 45 ns |
| 中间层和多数叶子是纯 `Widget` | 31 ns | 40 ns |
| 全部可交互，在同一叶子里移动 | 32 ns | 40 ns |

改造后多出来的部分是 `intercept_children()` 的虚调用（只在可交互容器上发生）和事件入口的 variant 分发；
中间层是纯 `Widget` 的树里，每个可交互控件每次移动只有一次虚调用，改造前每个控件是两次。
真正的性能差别不在这次分发上：改造前每次指针移动都让整个窗口重绘一帧，改造后只有状态变化才重绘，
空闲时事件循环完全阻塞。

`Widget::contains()` 必须保持 `inline`，原因见[代码样式](style.md)的“跨模块内联”。
