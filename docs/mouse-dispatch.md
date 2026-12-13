# 鼠标事件分发

一次指针事件从合成器到控件处理器要经过平台后端、窗口、宿主和路由器四层。本文按执行顺序写清每一层的
输入、处理和输出；窗口、事件循环和按需渲染见[窗口、平台与事件](window.md)。

| 层 | 代码 | 职责 |
|---|---|---|
| 平台后端 | `src/platform/wayland/wayland.cppm` | 把系统事件翻译成 `platform::WindowEvent` |
| 窗口 | `src/ui/window/window.cppm` | 把事件交给控件树宿主，隔离处理器异常 |
| 宿主 | `src/ui/core/window_base.cppm` | 按事件类型分派，跟踪重绘请求和指针形状 |
| 路由器 | `src/ui/core/mouse_router.cppm` | 命中检测，保存悬停路径和各类捕获，按事件类型分发 |
| 控件 | `src/ui/core/mouse_widget.cppm` | 处理器回调；需要鼠标的控件继承 `MouseWidget` |

## 链路总览

```text
合成器
  │ wl_pointer 的 motion / button / axis / frame
  ▼
WaylandSeat                 同一帧内的指针事件先缓冲，帧结束时按固定顺序交付
  ▼
WaylandWindow::dispatch     WindowHandler::handle_event(WindowEvent)
  ▼
Window::handle_event        捕获处理器抛出的异常并记录日志
  ▼
WindowBase::handle_event    std::visit 按事件类型分派到 on_* 入口
  ▼
WindowBase::on_pointer_*    记录指针位置，调用 MouseRouter
  ▼
MouseRouter                 同步悬停路径，再按事件类型分发
  ▼
MouseWidget::on_mouse_*     控件的处理器，坐标是本控件坐标系
  ▼
WindowBase::settle_mouse    鼠标状态变了才请求重绘、重新解析指针形状
  ▼
Window::apply_cursor        NativeWindow::set_cursor → WaylandCursor
```

## 平台层

指针相关的事件类型定义在 `yuri.platform:types`，坐标都是内容区的逻辑像素。

| 事件 | 含义 |
|---|---|
| `PointerEnter{x, y}` | 指针进入内容区 |
| `PointerMotion{x, y}` | 指针移动 |
| `PointerButton{x, y, button, pressed, serial}` | 按键按下或松开；`serial` 用于开始拖动或缩放窗口 |
| `PointerAxis{x, y, delta_x, delta_y}` | 滚轮，单位为档，120 为一档，正值向右、向上 |
| `PointerLeave` | 指针离开内容区 |

Wayland 后端的处理规则（`WaylandSeat`）：

- **帧内缓冲与合并**：`wl_pointer.frame` 之前到达的事件先累积，帧结束时 `flush_frame()` 按
  *移动 → 按键 → 滚轮* 的固定顺序交付。同一帧内的多次移动只保留最后的位置；按键事件按先后顺序缓冲，
  最多 4 个，缓冲满了先交付已有事件；滚轮的刻度和连续值各自累加。这一帧交付的每个事件都带着帧内最后的位置。
- **进入与离开立即交付**：`wl_pointer.enter` 直接发 `PointerEnter`，`wl_pointer.leave` 直接发 `PointerLeave`。
- **按键映射**：Linux 输入协议的按键码 `0x110`–`0x114` 依次对应左、右、中、侧键 1、侧键 2，其余忽略。
- **滚轮单位**：合成器给出离散刻度（`axis_discrete` 或 `axis_value120`）时每 120 刻度算一档；
  只给连续值的旧合成器按原值当作档数。
- **按住期间不会丢事件**：按着按键移出内容区后，Wayland 的隐式捕获保证移动和松开仍然送达。

Win32 后端按同一套事件类型实现，尚未在 Windows 上编译和运行。

## 宿主：把平台事件翻译成路由调用

`Window::handle_event()` 用 `try`/`catch` 包住 `WindowBase::handle_event()`，控件处理器抛出的异常被记录，
不会穿过平台层的事件派发。`WindowBase::handle_event()` 用 `std::visit` 把变体分派给对应的入口：

| 平台事件 | 宿主入口 | 路由器调用 |
|---|---|---|
| `PointerEnter` | `on_pointer_enter(x, y)` | `hover(x, y)`，只同步悬停 |
| `PointerMotion` | `on_pointer_motion(x, y)` | `motion(x, y)` |
| `PointerButton` | `on_pointer_button(button, pressed, x, y)` | `press(x, y, button)` 或 `release(x, y, button)` |
| `PointerAxis` | `on_pointer_axis(x, y, dx, dy)` | `wheel(x, y, dx, dy)` |
| `PointerLeave` | `on_pointer_leave()` | `leave()` |

进入、移动、按键和滚轮四个入口先记下 `cursor_position_`，离开不记；五个入口都在调用路由器之后调用 `settle_mouse()`。
需要自定义时重写对应的 `on_pointer_*`；要保留默认分发就调用基类的实现。

## 数据：状态保存在哪里

纯 `Widget` 不保存任何鼠标状态，也不占用虚函数表；需要鼠标的控件继承 `MouseWidget`。
悬停和捕获状态集中在宿主唯一的 `MouseRouter` 里，控件自身只留查询用的状态位。

| 位置 | 成员 | 含义 |
|---|---|---|
| `Widget` | `visible_`、`x_`/`y_`/`width_`/`height_`、`children_`、`overlay_`、`parent_` | 命中检测用到的几何和树结构 |
| `Widget` | `mouse_handler_` | 是否可交互，由 `MouseWidget` 的构造函数置位 |
| `MouseWidget` | `hovered_`、`pressed_`（按键位掩码）、`grabbed_` | `is_hovered()`、`is_pressed()`、`has_mouse_grab()` 的来源 |
| `MouseWidget` | `cursor_`、`dispatch_stamp_` | 悬停时的指针形状；移动事件的去重序号 |
| `MouseRouter` | `hover_` | 当前悬停路径，由外向内 |
| `MouseRouter` | `grab_` | 显式捕获指针的控件及其外层，由外向内 |
| `MouseRouter` | `pressed_[按键]` | 每个按键按下时收到事件的控件，由外向内 |
| `MouseRouter` | `next_`、`leaving_`、`dispatch_` | 路径变化和分发时复用的缓冲 |
| `MouseRouter` | `last_x_`/`last_y_`、`state_changed_`、`inside_` | 最近一次事件的位置、状态是否变化、指针是否在入口内 |

**路径项**是路由器的基本单位：

```cpp
struct MouseRouter::Hit {
  Widget *widget;        // 路径上的这一层控件，包含不参与鼠标分发的纯 Widget
  MouseWidget *handler;  // 它的可交互部分，纯 Widget 为空
  float x, y;            // 指针在这一层控件坐标系里的位置，命中时算好
};
```

路径包含沿途的**每一层**控件，纯 `Widget` 的 `handler` 为空，只是坐标换算的中间层。
每一层都带着算好的本地坐标，所以分发时不需要回溯父指针。

## 命中：`trace()`

`trace(x, y)` 自上而下追踪指针所在的分支，并与上一次的悬停路径逐级比较。

1. **入口范围**：指针不在入口控件的 `[0, width) × [0, height)` 内，或入口不可见时，新的路径为空。
2. **逐层下探**：在当前控件的本地坐标里找一个命中的子控件。覆盖层绘制在最上面，优先命中；
   其余子控件按绘制顺序**从上到下**查找（逆序遍历 `children_`），取第一个可见且 `contains(x, y)` 为真的。
3. **命中阶段接管**：当前控件可交互且 `intercept_children(x, y)` 返回 `true` 时，即使子控件也被命中，
   路径也停在当前控件。`intercept_children()` 在命中检测期间调用，必须是纯查询，不能改动控件树。
4. **坐标换算**：进入子控件时把坐标减去子控件的位置。没有命中任何子控件时结束。
5. **与旧路径比较**：逐层比较 `hover_[depth].widget`。前缀一致时只原地更新这一层的坐标，不分配内存；
   从第一处不同开始，新的路径项写进 `next_`。返回公共前缀的长度和“路径是否变化”。

绝大多数指针移动都落在同一个控件上，这时整条路径只做坐标更新。成本由命中的深度加上每一层扫描过的
兄弟控件数量决定，每个候选控件约 0.65 ns。

## 悬停切换：`update_hover()`

路径发生变化时才产生 `enter` 和 `leave` 回调。

1. 调用 `trace()`；路径没有变化就直接返回。
2. 置位 `state_changed_`。
3. **离开**：把旧路径从公共前缀之后的部分摘到 `leaving_`，先把 `hover_` 截短，再**由内向外**调用
   `on_mouse_leave()`。旧路径项上的坐标属于上一次命中，离开回调的坐标按指针**现在**的位置和当前几何重新换算。
4. **进入**：把 `next_` 接到 `hover_` 末尾，**由外向内**调用 `on_mouse_enter()`，坐标是命中时算好的本地坐标。
5. 每个处理器的 `hovered_` 在回调之前更新：`enter` 回调里 `is_hovered()` 已经为真，`leave` 回调里已经为假。

先摘后发是为了让回调里销毁控件是安全的：`leave` 回调只能影响已经摘出的 `leaving_`，
`enter` 回调销毁内层控件只会截短 `hover_`，循环条件保证不再访问它们。

顺序保证：离开先于进入；进入由外向内，离开由内向外；按住按键拖出控件时路径照常切换，但按下记录不受影响。

## 各事件的链路

### 指针进入与移动

`hover(x, y)` 只做一次 `update_hover()`，用于指针刚进入内容区的时刻。
`motion(x, y)` 在此基础上再分发移动：

1. 有显式捕获时只把移动发给 `grab_` 路径，然后结束。
2. `update_hover()` 同步悬停路径。
3. 把移动**由内向外**发给 `hover_` 路径上的处理器，坐标直接取路径项里算好的本地坐标。
4. 有按键处于按下状态时，再发给每一条按下路径，并用 `dispatch_stamp_` 保证同一个控件在一次移动里只收到一次。

### 按下

1. 该按键已经有按下记录时忽略（重复按下）。
2. 没有显式捕获时先 `update_hover()`，所以 `enter` 总在 `press` 之前；没有移动直接按下也能正确建立悬停路径。
3. 把悬停路径（或捕获路径）**拷贝**到 `dispatch_` 再分发，处理器改动悬停路径不会影响正在进行的分发。
4. 由内向外，对每个处理器：在它的 `pressed_` 里置位该按键，把它记进 `pressed_[按键]`，调用 `on_mouse_press()`；
   返回 `true` 就停止向外传播。
5. `pressed_[按键]` 只包含真正收到回调的控件，统一保存为由外向内。它非空时按下计数加一。

### 松开

1. 没有配对的按下记录时忽略。
2. 没有显式捕获时先 `update_hover()`。
3. 取走 `pressed_[按键]`（之后重复的松开不会再分发），由内向外清掉各处理器的按键位并调用 `on_mouse_release()`。
   按下之后控件可能移动、内容可能滚动，松开的位置按当前几何重新换算，可能落在控件之外。

### 滚轮

没有显式捕获时先 `update_hover()`，然后把悬停路径（或捕获路径）拷贝到 `dispatch_`，
由内向外调用 `on_mouse_wheel(dx, dy)`，返回 `true` 就停止向外传播。滚轮不带坐标。

### 离开内容区

`leave()` 清空悬停路径并**由内向外**发出 `leave` 回调，坐标取最近一次事件的位置。
按键按下记录和显式捕获都保留：按住期间移动和松开继续送达，捕获期间不受影响。

## 按键捕获

按下建立的捕获是隐式的，不需要控件调用任何接口：

- 按下时收到回调的控件记入 `pressed_[按键]`。
- 之后的每次移动同时发给悬停路径和**所有**按键的按下路径，同一个控件只收到一次。
  发给按下路径的坐标按当前几何重新换算，因为按下之后内容可能滚动或移动；已经隐藏的分支不再接收。
- 松开只发给按下记录里的控件，随后清空这条记录。

## 指针捕获

`grab_mouse()` 建立显式捕获，用于拖出控件后仍然需要移动和松开的场景：

1. 清空悬停路径，发出 `leave` 回调；结束已有的捕获。
2. 从发起的控件沿 `parent_` 收集到入口的整条链，反转为由外向内存入 `grab_`，置位 `grabbed_`。
3. 捕获期间移动、按键和滚轮都只发给 `grab_` 路径，悬停路径不再更新，因此没有 `enter` 和 `leave` 回调。
   按下记录的坐标按当前位置换算。

`release_mouse()` 结束捕获，下一次指针移动时重新计算悬停。控件被销毁或脱离宿主时，路由器自动丢弃它的捕获。

## 状态变化之后：重绘与指针形状

`settle_mouse()` 在每个指针事件处理完后调用。悬停路径、按键按下或指针捕获发生变化时路由器置位
`state_changed_`，宿主取走这个标记后做两件事：

- **请求一帧重绘**。控件只要在 `paint` 里读取悬停和按下状态就能正确刷新外观。
  指针移动但状态没有变化时不置位，因此悬停路径不变的移动**不会**引起重绘。
- **重新解析指针形状**（`update_cursor()`）：显式设置的 `set_cursor()` 优先；否则沿悬停路径**由内向外**
  取第一个设置了 `cursor_` 的控件；都没有时用箭头。形状确实变了才交给 `Window::apply_cursor()`，
  再到 `NativeWindow::set_cursor()`。Wayland 后端优先用 cursor-shape 协议，没有协议时从光标主题加载位图。

离开控件后形状自动恢复为外层的，控件不需要手动改回箭头。

控件调用 `MouseWidget::set_cursor()` 时宿主**立即**重新解析一次，不依赖悬停路径是否变化。所以指针形状随位置
变化的控件直接在 `on_mouse_move()` 里按位置设置或清除即可：分隔条只在指针靠近它时设置成水平调整，
菜单只在指针停在菜单项上时设置成手形。

容器在它的整个范围内都是悬停路径的外层，在构造函数里一次设好的形状会在整个范围内生效，
所以“只在某个区域内生效”的形状必须随位置切换。

## 生命周期

- **控件销毁或脱离宿主**：`attach_tree(widget, nullptr)` 让宿主调用 `MouseRouter::forget()`，
  从悬停路径、捕获路径和所有按下路径上去掉属于这棵子树的项，清掉它们的 `hovered_`、`pressed_`、`grabbed_`，
  **不产生回调**。`remove_widget()` 立即让子树脱离，对象延迟到任务队列销毁。
- **宿主隐藏或释放**：`reset_mouse_state()` 调用 `MouseRouter::reset()`，由内向外发出 `leave` 回调，
  结束捕获，清空全部按下记录。
- **入口被摘除**：`root_` 置空后宿主忽略全部事件，控件树可以先于宿主销毁。
- **回调里销毁自己**：`delete this` 和 `remove_this()` 都是安全的，路由器不会再次访问它。

约束：回调在分发过程中同步调用；处理器不得在回调里再次分发事件；`intercept_children()` 必须是纯查询。

## 传播规则一览

| 处理器 | 顺序 | 发给谁 | 返回值 |
|---|---|---|---|
| `on_mouse_enter(x, y)` | 由外向内 | 新进入路径的控件 | 无 |
| `on_mouse_leave(x, y)` | 由内向外 | 离开路径的控件 | 无 |
| `on_mouse_move(x, y)` | 由内向外 | 悬停路径和所有按键捕获路径，每个控件一次 | 不参与传播 |
| `on_mouse_press(button, x, y)` | 由内向外 | 悬停路径或捕获路径 | `true` 停止向外传播 |
| `on_mouse_release(button, x, y)` | 由内向外 | 该按键按下时收到回调的控件 | 不参与传播 |
| `on_mouse_wheel(dx, dy)` | 由内向外 | 悬停路径或捕获路径 | `true` 停止向外传播 |

回调里的坐标是本控件的坐标，沿途累加了各级祖先的偏移。

状态查询：`is_hovered()`、`is_pressed(button)`，以及 `is_mouse_target()`——本控件是悬停路径（或捕获路径）上
最内层的可交互控件，即指针正下方的事件目标。嵌套的可交互控件用它区分“事件发给我”和“事件发给我的内层控件”。

## 走查示例

**划过一个按钮**。指针从空白处移到按钮上：`trace()` 发现第一处不同在按钮这一层，公共前缀是它的外层容器。
先由内向外给离开的旧控件发 `leave`，再由外向内发 `enter`。`Button::on_mouse_enter()` 刷新外观并请求重绘；
`state_changed_` 置位，宿主请求一帧重绘并重新解析指针形状。

**点击按钮**。按下：悬停路径是 `容器 → Button`，`Button::on_mouse_press()` 对左键返回 `true`，
传播到此为止，`pressed_[Left]` 记下按钮。松开：只发给按钮，`Button::on_mouse_release()` 在仍被悬停时
发出 `clicked`。没有移动直接按下也能工作，因为按下前会先同步悬停。

**拖动分隔条**。指针停在分隔条附近时 `Splitter::intercept_children()` 返回 `true`，路径停在分隔条上，
面板里的控件收不到按下；此时分隔条加粗、指针变成水平调整，离开后两者都恢复。按下后 `dragging_` 为真，
之后的移动由 `Splitter::on_mouse_move()` 换算成新的分割位置，指针形状保持不变；拖出分隔条的命中范围后
移动仍然到达，因为它们发给的是按下记录里的分隔条。松开时按指针是否还在分隔条上决定形状。

**拖动滚动条**。`ScrollArea::intercept_children()` 在指针位于滚动条轨道上时接管，按下命中滑块才返回 `true`。
之后的移动直接设置滚动位置，松开进入滚动条的延迟淡出阶段。

**嵌套滚动**。滚轮先发给最内层的 `ScrollArea`；它已经在滚动范围的边界上时返回 `false`，
这次滚动继续交给外层的滚动区域，否则启动平滑滚动动画并返回 `true`。

## 开销

- 稳态下不分配内存：路径和各个缓冲在首次使用后一直复用，路径不变时连拷贝都没有。
- 悬停路径不变的指针移动只做坐标更新和处理器回调，并且不请求重绘。
- 一次指针移动的分发开销在几十纳秒量级，具体数字和与改造前的对比见[窗口、平台与事件](window.md)的“开销”。
- 命中检测对每个兄弟控件调用 `Widget::contains()`，它必须保持 `inline`，原因见[代码样式](style.md)的“跨模块内联”。

## 测试

`test/mouse_dispatch_test.cppm` 不依赖窗口和 GPU：`InputHost` 是一个不接平台的宿主，
向它投递事件与真实窗口走同一条路由。覆盖的内容包括命中与悬停、按下后停止传播、滚轮在嵌套滚动区域之间衔接、
指针捕获、指针形状、按需重绘、回调内销毁、脱离的子树、平台事件映射、调度器和动画。
用 `--list` 列举全部用例，`--case <标识>` 单独重跑一个。

```bash
ctest --test-dir build --output-on-failure               # 全部
build/test/mouse_dispatch_test --case grab_mouse          # 单个用例
```
