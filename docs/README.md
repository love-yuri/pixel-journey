# 文档

`libs/pixel-journey` 的文档入口。新接触本项目时按“代码样式 → 渲染框架 → 窗口与平台 → 鼠标事件分发 → 主题 → DSL →
信号 / 动画”的顺序阅读；修改代码前先读 [代码样式](style.md)。

## 索引

| 文档 | 内容 |
|---|---|
| [代码样式](style.md) | 权威代码规范：命名、成员排列、注释、函数与模块组织、模块语法要点、Win32 模块屏障、提交前检查 |
| [渲染框架](graphics.md) | `yuri.graphics` 的架构：一帧的数据流、SDF 实例与路径网格、矢量几何与解析抗锯齿、画布与绘制列表、文本与字形图集、SVG、RHI 抽象与 Vulkan 后端、已知限制、扩展方式 |
| [性能基准](benchmark.md) | `render_bench` 的场景与指标、Linux 与 Windows 上和 Skia 的对比结果、Skia 基线工程、测量方法与注意事项 |
| [窗口、平台与事件](window.md) | 平台抽象层与 Wayland / Win32 后端、事件循环与按需渲染、鼠标分发要点、调度器、从 `glfw::Window` 迁移 |
| [鼠标事件分发](mouse-dispatch.md) | 从平台后端到控件处理器的完整链路：帧内缓冲与合并、宿主分派、命中、悬停切换、各事件的传播规则、按键与指针捕获、重绘与指针形状、生命周期 |
| [主题](theme.md) | `ColorTokens` / `Metrics` 令牌、`Themed<>` 混入、主题化控件接入方式 |
| [控件样式](ui-style.md) | `ButtonStyle` / `ButtonStyles` 四态样式与自定义快照 |
| [Vue 单文件组件](vue/README.md) | 使用文档入口：快速 Demo、示例工程、命令与预览器；含 [CSS 语法](vue/css.md)、[Vue 语法](vue/vue-syntax.md)、[TypeScript 语法](vue/typescript.md)、[Tailwind 语法](vue/tailwind.md) |
| [Vue 支持指南](vue.md) | 单文件组件、ref 绑定、样式子集、yuc 源码生成、CLion 补全与原生预览的设计与验收约定 |
| [DSL 总览](dsl/README.md) | 挂载、通用属性、`ref`、绑定、`custom`、`dump`、错误与节点索引 |
| [信号](signal.md) | `connect` / `forwarded_signal` / `bind` 的写法、`Scope`、生命周期、线程 |
| [动画](animation.md) | `start_animation` 与 `animation_manager` 的用法、缓动曲线、去重与取消 |
| [控件展示应用](demo.md) | `examples/` 下的 `yuri_demo` 演示程序 |
| [Vulkan 示例](vulkan-hello.md) | 历史示例入口变动说明 |

## DSL 节点

全部节点的用法在 [dsl/](dsl/README.md) 目录，每个节点一个文件：

| 类别 | 节点 |
|---|---|
| 布局 | [盒布局 VBox / HBox](dsl/box.md)、[堆叠 Stack](dsl/stack.md)、[等分网格 Grid](dsl/grid.md)、[滚动区域 ScrollArea](dsl/scroll_area.md) |
| 内容 | [文字 Label](dsl/label.md)、[图片 Image](dsl/image.md)、[头像 Avatar](dsl/avatar.md) |
| 控件 | [按钮 Button](dsl/button.md)、[卡片 Border](dsl/border.md)、[分隔线 Divider](dsl/divider.md) |
| 数据展示 | [进度条 ProgressBar](dsl/progress_bar.md)、[折线趋势 Sparkline](dsl/sparkline.md) |

## 目录结构

```
docs/
├── README.md        # 本索引
├── style.md         # 代码样式（权威）
├── graphics.md      # 渲染框架：yuri.graphics 的架构
├── benchmark.md     # 性能基准与 Skia 对比
├── window.md        # 窗口、平台抽象层、事件循环
├── mouse-dispatch.md # 鼠标事件分发链路
├── theme.md         # 主题令牌与 Themed<>
├── vue.md           # Vue 单文件组件设计与验收指南
├── vue/             # Vue 使用文档
│   ├── README.md    # 快速 Demo、示例工程、命令与预览器
│   ├── css.md       # 支持的 CSS 语法
│   ├── vue-syntax.md # 支持的 Vue 语法
│   ├── typescript.md # Vue 中的 TypeScript 语法
│   └── tailwind.md  # 支持的 Tailwind 语法
├── ui-style.md      # 按钮样式
├── signal.md        # 信号槽
├── animation.md     # 动画
├── demo.md          # 控件展示应用
├── vulkan-hello.md  # 历史示例说明
└── dsl/             # 各 DSL 节点的使用方式
    ├── README.md
    ├── box.md
    ├── stack.md
    ├── grid.md
    ├── scroll_area.md
    ├── label.md
    ├── button.md
    ├── border.md
    ├── image.md
    ├── avatar.md
    ├── divider.md
    ├── progress_bar.md
    └── sparkline.md
```

模块划分、构建步骤与目录职责见仓库根目录的 [README](../README.md) 与
[AGENTS.md](../AGENTS.md)。
