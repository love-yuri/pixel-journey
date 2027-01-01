# 像素之旅 · Pixel Journey

从零构建的 C++23 UI 框架，基于 Vulkan 与自研 2D 渲染器 yuri.graphics 实现高性能渲染，目标是打造一个可复用的桌面 UI 系统。

Vue 单文件组件、CSS 和 Tailwind 的用法与交互示例见 [hello-yuri-ui 的 README](https://github.com/love-yuri/hello-yuri-ui#readme)。

> 项目起因：QWidget 绘制复杂界面性能不足，QML 又不够灵活，于是决定自己从底层开始造一个。

## 技术栈

| 项 | 技术 |
|---|---|
| 语言 | C++23 / C++ Modules (.cppm) |
| 图形 API | Direct3D 11（Windows 默认）/ Vulkan (vulkan-hpp) |
| 2D 渲染 | 自研 yuri.graphics（实例化 SDF 图元 + 解析抗锯齿路径网格 + SVG + FreeType 字形图集） |
| 窗口与输入 | 自研 yuri.platform（Linux 走 Wayland / waylandpp，Windows 走 Win32），不依赖窗口库 |
| 构建系统 | CMake ≥ 4.0.0 + Ninja |
| 编译器 | MSVC ≥ 19.38 / GCC ≥ 15.0 / Clang ≥ 19.0 |

## 公共模块

所有对外模块统一使用 `yuri.` 前缀；应用代码通常只需要导入聚合模块：

```cpp
import yuri.core;          // 核心设施（信号槽）、日志、工具与性能分析
import yuri.configuration; // 通用与 Vulkan 配置
import yuri.platform;      // 平台抽象层：事件类型、事件循环、原生窗口
import yuri.graphics;      // 2D 绘制：类型、路径、文本、画布、SVG 与渲染后端抽象
import yuri.vulkan;        // Vulkan API、上下文与细节封装
import yuri.ui;            // 完整 UI 框架：控件、布局、动画、主题、DSL、窗口
import yuri.application;   // 事件循环
import yuri.log;           // 仅使用日志时的轻量入口

using namespace yuri;      // 之后可写 ui::components::Button、graphics::Canvas
```

## 维护编辑器类型

在 [metadata/yuri-ui.json](metadata/yuri-ui.json) 中维护控件、属性、事件和 SDK 导出。
函数的 `signature` 是主签名，`overloads` 按顺序列出额外重载。在框架根目录运行以下命令。

```powershell
yuc types --out types
yuc types --check
```

`types/yuri-ui.d.ts`、`types/raw.d.ts` 和 `web-types.json` 由 `yuc types` 自动生成，请勿手动修改。
将它们与元数据一起提交。`--check` 只读校验这三个文件，缺失或过期时返回非零退出码。

应用直接引用框架提供的 Vue 类型和 Web Types。C++ 接口由 `yuc` 扫描应用和框架
`src/` 下的手写模块导出，无需登记 JSON。应用模块 `test_export` 对应
`@app/test_export`，框架模块 `yuri.platform` 对应 `@yuri/platform`，函数名保留 C++ 拼写。

在应用根目录运行 `yuc types` 可以单独更新 `generated/types/` 中的类、结构体和函数声明。
`yuc build src/app.vue --root src` 与 CMake 构建会同时更新这些声明和 `generated/cppm/`
中的 Vue 视图模块。生成目录不参与扫描。增量索引保存在 `.cache/yuc/`，未变化的文件保留
原时间戳。`generated/` 和 `.cache/` 均无需提交。

### 模板事件

`<Button @click="copy">` 和 `<button @click="copy">` 都会调用当前组件
`<script setup>` 中的 `function copy(): void`。框架的 `click` 信号没有参数，
对应 `ButtonEmits` 的 `click` 和 `ButtonProps.onClick`。如果函数需要参数，
请在模板里显式传入，例如 `@click="select(1)"`。

[types/vue.d.ts](types/vue.d.ts) 为 Vue 语言工具提供模板类型，跟随框架维护。
应用继承框架的 `tsconfig.json` 即可使用，运行时无需安装 Vue。
使用 Vue Language Tools 时，可在框架或应用根目录运行 `vue-tsc --noEmit` 检查模板。
框架的 [事件测试](test/fixtures/template_events.vue) 包含预期报错的写法，供 `vue-tsc` 校验。

## 项目结构

```
pixel-journey/
├── cmake/                          # CMake 构建配置
│   ├── compiler_options.cmake      # 编译器选项
│   ├── cxx_modules.cmake           # C++23 模块支持
│   ├── dependencies.cmake          # 第三方依赖 (Vulkan, FreeType, Fontconfig, libpng、libjpeg-turbo、expat)
│   ├── wayland.cmake               # Wayland 后端的依赖与协议生成 (waylandpp、xkbcommon、wayland-scanner++)
│   ├── source_files.cmake          # 源文件收集
│   └── toolchain.cmake             # 工具链配置 (vcpkg)
├── script/                        # 着色器生成脚本 (build_shaders.py、build_dx11_shaders.py)
├── examples/                       # 独立控件展示应用，后续扩展为控件 Gallery
│   ├── CMakeLists.txt              # yuri_demo 构建目标
│   └── main.cpp                    # 演示应用入口（普通翻译单元）
├── docs/                           # 文档
├── bench/                          # 渲染性能基准 (render_bench)
├── src/                            # 框架源码：目录路径 = 模块路径 = 命名空间路径
│   ├── configuration/              # yuri.configuration   通用配置、Vulkan 配置
│   ├── log/                        # yuri.log             日志
│   ├── core/                       # yuri.core            信号槽、ServiceCollection、类型特征
│   ├── utils/                      # yuri.utils           UUID、定时器、线程池
│   ├── profiling/                  # yuri.profiling       FPS 计数、帧时钟、渲染统计
│   ├── win32/                      # win32                Win32/DWM/PSAPI/D3D11/DXGI 系统屏障 (仅 Windows)
│   ├── vulkan/                     # yuri.vulkan          vulkan-hpp 屏障 (api、detail、context)
│   ├── platform/                   # yuri.platform        平台抽象层：事件类型、原生窗口、事件循环
│   │   ├── wayland/                #   yuri.platform.wayland   Wayland 后端 (waylandpp)
│   │   └── win32/                  #   yuri.platform.win32     Win32 后端 (基于 import win32;)
│   ├── graphics/                   # yuri.graphics        2D 绘制库
│   │   ├── types/                  #   颜色、几何类型、画笔、路径 (贝塞尔曲线)、图片 (PNG/JPEG)
│   │   ├── geometry/               #   曲线展平、描边展开、抗锯齿三角化
│   │   ├── text/                   #   FreeType 字体、字体度量与字形图集
│   │   ├── canvas/                 #   绘制列表与 2D 画布 (旋转、路径、图层与模糊)
│   │   ├── svg/                    #   SVG 子集解析与渲染
│   │   └── rhi/                    #   渲染后端抽象 (rhi/vulkan 与 Windows 下的 rhi/dx11)
│   ├── ui/                         # yuri.ui              完整 UI 框架
│   │   ├── core/                   #   Widget、MouseWidget、MouseRouter、WindowBase、Property
│   │   ├── components/             #   控件：Box、Button、Label、ScrollArea、ProgressBar 等
│   │   ├── layout/                 #   布局系统 (layout.core：对齐、边距、尺寸约束)
│   │   ├── animation/              #   动画系统
│   │   ├── theme/                  #   主题
│   │   ├── dsl/                    #   声明式 UI DSL
│   │   ├── render/                 #   渲染节点 (背景、边框、文本、SVG)
│   │   ├── runtime/                #   UI 调度器 (跨线程投递、延迟任务、唤醒事件循环)
│   │   ├── window/                 #   Window：原生窗口、交换链与按需渲染的帧调度
│   │   └── algorithm/              #   算法工具 (线性插值 lerp)
│   └── application/                # yuri.application     事件循环
├── test/                           # CTest 自动化测试 (mouse_dispatch_test、graphics_test)
├── CMakeLists.txt                  # 主构建配置
├── LICENSE                         # MITNC-1.0 许可证
└── README.md
```

## UI 框架架构

整个框架从底向上分为六层，`yuri.ui` 是建立在 2D 绘制库之上的完整 UI 框架。窗口与输入不依赖任何窗口库，
由 `yuri.platform` 抽象、各平台后端自行实现：

```
┌──────────────────────────────────────────────────────────────────┐
│  yuri.application    事件循环：按需渲染、唤醒、延迟任务               │
├──────────────────────────────────────────────────────────────────┤
│  yuri.ui             窗口 · 控件 · 布局 · 渲染节点 · 动画 · 主题 · DSL │ ← 完整 UI 框架
├──────────────────────────────────────────────────────────────────┤
│  yuri.graphics       类型 · 路径几何 · 文本 · 画布 · SVG · RHI       │ ← 2D 绘制库
├──────────────────────────────────────────────────────────────────┤
│  yuri.platform       事件类型 · 原生窗口 · 事件循环（抽象接口）        │
│    ├ platform.wayland   Wayland 后端 (waylandpp)                   │
│    └ platform.win32     Win32 后端                                 │
├──────────────────────────────────────────────────────────────────┤
│  yuri.vulkan                   第三方库屏障                         │
├──────────────────────────────────────────────────────────────────┤
│  yuri.core · utils · profiling · log · configuration   基础设施     │
└──────────────────────────────────────────────────────────────────┘
```

`yuri.ui` 内部的分工：

```
┌─────────────────────────────────────────┐
│  Widgets   │  Widget / MouseWidget, Button, Splitter │  ← 可交互控件
├─────────────────────────────────────────┤
│  Layout    │  HBox, VBox, Constraints     │  ← 空间布局
├─────────────────────────────────────────┤
│  Render    │  Background, Border, Text    │  ← 绘制节点
├─────────────────────────────────────────┤
│  Animation │  LinearAnimation, Manager    │  ← 动画系统
├─────────────────────────────────────────┤
│  Algorithm │  lerp (数值/颜色插值)        │  ← 数学工具
└─────────────────────────────────────────┘
```

- **数据流**: 平台事件 → WindowEvent → MouseRouter → MouseWidget 处理器 → Layout 标记脏 → 布局更新 → RenderNode → yuri.graphics 画布
- **绘制流**: Canvas 录制 → DrawList（64 字节实例 + 路径网格）→ RHI → Vulkan 实例化绘制与解析抗锯齿
- **动画流**: AnimationManager → lerp 插值 → Widget 属性更新 → 向所属窗口请求重绘
- **按需渲染**: 只有收到重绘请求才绘制一帧；零星重绘等合成器回传帧回调再画下一帧，动画期间由交换链的队列限速、跟随刷新率。空闲时事件循环阻塞，不占处理器、不产生帧
- **鼠标分发**: 纯 `Widget` 不参与鼠标；需要鼠标的控件继承 `MouseWidget`，悬停路径和按键捕获集中保存在宿主的路由器里

2D 渲染库的架构见 [渲染框架](docs/graphics.md)；窗口、平台事件与按需渲染见 [窗口、平台与事件](docs/window.md)；
一次鼠标事件从平台后端到控件处理器的完整链路见 [鼠标事件分发](docs/mouse-dispatch.md)。

## 性能

`render_bench` 在同一台机器上把本框架和删除 Skia 之前的版本交替运行，五个离屏场景（1280×720）的结果如下。
帧率在进程之间波动很大，所以比较的是每一对运行的新旧比值，取 6 对的中位数：

| 场景 | 每帧绘制 | Skia 帧率 | yuri.graphics 帧率 | 倍数 | CPU 构帧时间（Skia → 本框架） |
|---|---|---|---|---|---|
| `demo_ui` | 分栏加 3 个按钮 | 8,835 | 17,580 | 1.99× | 11 µs → 约 1 µs |
| `rects_1000` | 1000 个圆角填充加 1000 个描边 | 1,075 | 3,881 | 3.59× | 545 µs → 42 µs |
| `ui_cards_text` | 120 张带文字和进度条的卡片 | 1,842 | 4,294 | 2.33× | 264 µs → 24 µs |
| `text_heavy` | 200 行文本 | 3,219 | 5,784 | 1.78× | 111 µs → 23 µs |
| `stress_5000` | 裁剪内的 5000 个图元 | 490 | 1,226 | 2.50× | 1344 µs → 106 µs |

对比双方都是 Vulkan 后端、离屏三缓冲。这组场景只有矩形、圆角、描边和文本，不含路径、图层与模糊，
代表的是界面类的绘制负载。场景、指标含义、测试环境、测量方法和其余指标的对比见[性能基准](docs/benchmark.md)。

Windows 上（RTX 4060 Laptop GPU，MSVC Release）用同一套场景对比 Direct3D 11 后端与 `main` 分支的 Skia（关闭验证层），
五个场景的帧率倍数依次是 1.69×、20.46×、7.55×、2.87×、25.14×。这一组里双方都受 CPU 限制，与 Linux 上的
GPU 受限不可直接比较，数字与方法见性能基准的“Windows 上的对比”一节。

## 快速开始

Linux 版打开窗口需要原生 Wayland 会话；自动化测试和离屏基准不需要，可以跑在无头环境里。
构建需要 waylandpp、`wayland-protocols` 1.32+、`wayland-scanner++` 和 xkbcommon
（Arch 安装 `waylandpp` 和 `wayland-protocols`；waylandpp 同时提供 `wayland-client++`、`wayland-cursor++`
和 `wayland-scanner++`）。

```bash
# 克隆项目
git clone https://github.com/love-yuri/pixel-journey.git
cd pixel-journey

# 构建项目
mkdir build && cd build
cmake .. -G Ninja -DBUILD_DEMO=ON
cmake --build .

# 运行控件示例
./examples/yuri_demo

# 运行自动化测试
ctest --output-on-failure
```

> **Windows**: 使用 MSVC + Ninja + vcpkg 可直接在 VS 开发者终端中构建，默认使用 Win32 平台层与
> Direct3D 11 渲染后端（亦可通过 `--backend vulkan` 切换至 Vulkan）。所有 Win32/DX11 系统头文件集中封装在
> `src/win32/win32.cppm`（`import win32; win32::xxx`）以避免重复编译。

第三方依赖只有 waylandpp 与 xkbcommon（Linux）、Vulkan / Direct3D 11（Windows SDK）、FreeType、Fontconfig（Linux）、libpng、libjpeg-turbo 和 expat，
不依赖任何窗口库；着色器以预编译的 SPIR-V / DXBC 形式内嵌在源码中，构建时不需要着色器编译器。

## 控件示例

[控件展示应用](docs/demo.md) 位于独立的 `examples/` 目录，入口为 `examples/main.cpp`，构建目标为 `yuri_demo`。当前展示左右分栏布局，后续在此扩展控件分类、展示页面和交互示例。

`BUILD_DEMO` 默认 `OFF`，`BUILD_TESTING` 默认 `ON`，可独立控制演示应用和自动化测试的构建。例如，只构建演示应用时使用 `-DBUILD_DEMO=ON -DBUILD_TESTING=OFF`。性能基准由
`BUILD_BENCHMARK` 控制，默认 `OFF`。

## 项目特性

- C++23 全标准特性，含 Modules (.cppm)
- 基于 Vulkan 的 GPU 加速渲染
- 自研 2D 渲染器 yuri.graphics：GPU 实例化绘制矩形/圆角/描边/圆/线段/旋转矩形/椭圆，解析抗锯齿的路径填充与描边（贝塞尔曲线、圆头/方头端点、尖角/圆角/斜切连接），描边文字，带透明度与高斯模糊的离屏图层，SVG 子集渲染，PNG/JPEG 图片与 mipmap，FreeType 文本
- 自研平台层：Wayland / Win32 事件循环与事件分发，跨线程 UI 调度器（唤醒、延迟任务）
- 按需渲染：空闲时零帧零占用，动画跟随显示器刷新率
- 可选参与的鼠标分发：纯 Widget 零开销，`MouseWidget` 按需继承，事件由内向外传播可中止
- 灵活的布局系统（HBox / VBox / Stack / Splitter / 约束）
- 帧动画系统与全局动画管理器
- 现代 CMake 构建，支持跨平台编译

## 许可证

[MIT + NO CLAUDE License (MITNC-1.0)](LICENSE) · Copyright 2025 夏亦寒

许可证第 2 条将 Anthropic、其关联方及为其利益运行的 Claude、Claude Code 等系统排除在授权范围外。第三方组件沿用各自的许可证。
