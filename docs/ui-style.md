# Button 样式

> 主题化样式（`ButtonVariant`、`make_button_styles`）与 `Themed<>` 接入方式见
> [theme.md](theme.md)。DSL 里创建按钮见 [dsl/button.md](dsl/button.md)。
> 下文的 `set_style` 自定义快照仍是逃生口。

`ButtonStyle` 描述单个状态的完整外观：背景色、边框色、文字色、内边距、边框宽度、圆角和字号。

`ButtonStyles` 包含 `normal`、`hovered`、`pressed`、`disabled` 四份独立的 `ButtonStyle`。这些结构体已有默认值，直接创建 Button 即可使用默认样式：

```cpp
auto *button = new yuri::ui::components::Button("确定", parent);
```

需要定制时，直接构造样式。同一份配置可以用于多个按钮，每个按钮保存自己的副本：

```cpp
using namespace yuri::ui;
using namespace yuri::ui::components;

ButtonStyle base{
  .background = 0xff7355c8,
  .border = 0xff7355c8,
  .foreground = 0xffffffff,
  .padding = yuri::ui::layout::Insets{18.0f, 8.0f},
  .radius = 8.0f,
};

ButtonStyles styles;
styles.normal = base;
styles.hovered = base;
styles.hovered.background = 0xff8266d1;
styles.pressed = base;
styles.pressed.background = 0xff6246b0;
styles.pressed.radius = 4.0f;

auto *save = new yuri::ui::components::Button("保存", parent);
auto *confirm = new yuri::ui::components::Button("确定", parent);
save->set_style(styles);
confirm->set_style(styles);
```

修改已有按钮时，复制当前样式后重新应用：

```cpp
auto styles = button->style();
styles.hovered.font_size = 16.0f;
button->set_style(styles);
```

`ButtonState` 是 Button 专用状态：`Normal`、`Hovered`、`Pressed`、`Disabled`。其他控件根据各自交互定义自己的状态。

状态优先级为：`Disabled > Pressed && Hovered > Hovered > Normal`。按住后移出按钮显示 Normal，移回后恢复 Pressed。每次选择整份状态样式；各状态的属性互相独立，共用配置时显式复制。

按钮继承 `MouseWidget`，从启用标记和 `is_hovered()` / `is_pressed()` 计算 `ButtonState`，访问 `style_` 中的样式。按下和松开的处理器返回 `true`，外层控件收不到这两次事件。悬停和按下的变化会让宿主请求一帧重绘，按钮自己不用请求。背景和边框的圆角指针直接绑定到对应状态的 `radius` 字段，状态切换时重新绑定。

应用样式和切换状态后，统一调用一次按钮本地的 `layout_children()` 更新文字和边框区域，立即生效。这样新增样式字段时也无需维护一份布局变更判断。按钮外部尺寸保持不变，因此无需标记布局失效或触发父容器布局。`border_width == 0` 时边框节点跳过绘制。

样式数值按调用者提供的值应用。按钮的宽高、min/max、margin 和对齐继续由 Widget 的布局 API 管理；改变状态样式保留这些外部尺寸设置。

`ButtonState`、`ButtonStyle` 和 `ButtonStyles` 与 `Button` 一起定义在 `src/ui/components/button.cppm`，属于 `yuri::ui::components` 命名空间。导入 `yuri.ui.components` 或 `yuri.ui` 即可使用。

---

# 统一原生样式系统（`yuri.ui.style`）

`StyleBox` 与 `Style` 是 CSS / Tailwind 与纯 C++ 共用的样式执行层，位于 `src/ui/style/style.cppm`。
普通控件不创建 `StyleBox` 时不会增加任何字段或执行路径；需要状态、过渡、关键帧、伪元素、渐变或
阴影等扩展能力时才显式包装。

```cpp
using namespace yuri::ui;

auto style = style::build_style([](style::Style &s) {
  s.normal().gradient(style::LinearGradient{
      .angle = 135.0f,
      .stops = {
        { .position = 0.0f, .color = 0xffff6ec4u },
        { .position = 1.0f, .color = 0xff7873f5u },
      },
    }).radius(999.0f);
  s.hover().translate_y(-6.0f).scale(1.03f).brightness(1.08f);
  s.active().translate_y(-2.0f).scale(0.97f);
  s.transition_transform({ 250.0f, 0.0f, animation::CubicBezier(0.34f, 1.56f, 0.64f, 1.0f) });
  s.transition_background({ 250.0f, 0.0f, animation::CubicBezier::Ease() });
  s.padding(layout::Insets{ 28.0f, 12.0f });
  s.align(layout::VerticalAlignment::Center);
  s.justify(layout::HorizontalAlignment::Center);
  s.cursor_pointer();
});

auto *box = new style::StyleBox(parent);
box->set_style(style);
new components::Label("yuri is yes", box);
```

- 状态：`normal()` / `hover()` / `active()` / `focus()` / `disabled()` 各自覆盖属性；状态变化只重绘，不触发布局。
- 过渡：`Transitions` 按属性分组，状态变化时为存在的属性启动动画；可通过状态的
  `transition_duration_override()` 覆盖目标状态时长。
- 关键帧：`Animation` 支持 `transform`、`opacity`、`brightness` 的关键帧时间轴、贝塞尔缓动与无限循环；
  暂停时停止驱动并把属性交回状态样式，空闲时不产生重绘。
- 伪元素：`before_decoration` / `after_decoration` 提供绝对定位、百分比尺寸、渐变、阴影、变换与过渡；
  `overflow_hidden(true)` 裁剪内容与 `::before`，`::after` 绘制在裁剪之外。
- 性能：变换与状态动画只在 `Canvas` 中应用矩阵，不修改控件几何；线性渐变在 GPU 着色器中完成投影
  与色标查找表采样；阴影使用缓存的白模遮罩按颜色合成，避免每帧重新模糊。
- 减少动态效果：`disable_animation_on_reduced_motion()` / `disable_transition_on_reduced_motion()` 配合
  `prefers_reduced_motion()`（Windows 读取系统动画设置，其它平台读取 `YURI_REDUCED_MOTION`）。

## 调试与无窗口快照

- C++ 调试接口：`style::set_style_debug_state(style::DebugState::Hover | Active | Disabled | Normal)`
  可强制全局 `StyleBox` 状态；`style::refresh_style_debug_state(root)` 对已有控件树重新应用。
- 离屏截图：`yuri.ui.capture` 提供 `advance(host)`、`seek_animations(host, ms)`、`capture` 与
  `save_capture`，可把动画/过渡推进到指定毫秒后直接渲染读回，不需要窗口或交换链。
- 预览器 `yuri-ui-preview` 与编译器 `yuc snapshot` 已封装这些能力，支持 `--state` / `--states`
  批量状态图和 `--time-ms` 时间推进，详见 `yuc/README.md`。
