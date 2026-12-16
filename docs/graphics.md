# 渲染框架（yuri.graphics）

`yuri.graphics` 是自研的 2D 绘制库。变换、裁剪、路径、文本、SVG 这些后端无关的绘制接口建在一层很薄的
渲染后端抽象（RHI）之上，当前提供 **Vulkan**（跨平台，Linux 默认）与 **Direct3D 11**（Windows 默认）两个后端。
它为界面场景设计：CPU 侧每帧复用同一份绘制列表、不分配内存，GPU 侧用实例化绘制把上千个图元合并成一次绘制调用，
路径和描边用解析抗锯齿而不是多重采样。

与 Skia 的性能对比见[性能基准](benchmark.md)，代码在 `src/graphics/`。

## 一帧的数据流

```text
控件树   Widget::render → RenderNode::draw
   │  调用 Canvas 的绘制接口，坐标是逻辑像素
   ▼
Canvas                     变换、裁剪、透明度、图层；曲线展平、描边展开、三角化
   │
   ▼
DrawList                   每帧复用，只重置长度：QuadInstance × N、PathVertex × M、批次列表
   │
   ▼
rhi::Swapchain / OffscreenTarget      begin_frame() 返回这个 Canvas，end_frame() / submit() 交给后端
   │
   ▼
VulkanDeviceCore::record_draw_list    上传实例和顶点，按批次录制，处理图层与模糊
   │
   ▼
GPU                       Quad 管线（8 种 SDF 图元）· Mesh 管线（解析抗锯齿）· Blur 管线
```

绘制接口按产出分两类。**SDF 实例**每个图元固定 64 字节，同类相邻的自动合成一个批次；
**路径网格**是带抗锯齿边距的三角形，用于任意形状：

| Canvas 接口 | 产出 |
|---|---|
| `draw_rect()`、`draw_round_rect()` | 1 个实例（`FilledRect` 或 `StrokedRect`）；大面积的空心描边拆成 4 条边带 |
| `draw_circle()`、`draw_oval()`、`draw_line()` | 1 个实例 |
| 带旋转的矩形、非等比缩放下的圆 | 1 个实例（`RotatedRect` 或 `Ellipse`） |
| `draw_image_rect()` | 1 个实例（`Image` 批次，相邻的同一张图片合批） |
| `draw_text_blob()` | 每个字形 1 个实例（`Glyph`） |
| `draw_path()`、`draw_svg()` | 三角网格顶点（`Mesh` 批次） |
| `save_layer()` | `BeginLayer` / `EndLayer` 批次 |

## 模块

目录路径、模块路径、命名空间路径一一对应：

| 模块 | 目录 | 职责 |
|---|---|---|
| `yuri.graphics.types` | `types/` | `Color`、`Point`/`Size`/`Rect`/`RRect`/`Matrix`、`Paint`、`Path`/`PathBuilder`、`Image` |
| `yuri.graphics.geometry` | `geometry/` | 曲线展平 `flatten_path`、描边展开 `stroke_contour`、三角化 `tessellate_fill` |
| `yuri.graphics.text` | `text/` | FreeType/Fontconfig 屏障、`Typeface`/`Font`/`FontMetrics`、字形图集 `GlyphAtlas`、`TextBlob` |
| `yuri.graphics.canvas` | `canvas/` | `DrawList` 与 `Canvas` |
| `yuri.graphics.svg` | `svg/` | expat 解析的 SVG 子集，展开成填充三角形 |
| `yuri.graphics.rhi` | `rhi/` | 抽象接口 `RenderDevice`、`Swapchain`、`OffscreenTarget` 与后端工厂 |
| `yuri.graphics.rhi.vulkan` | `rhi/vulkan/` | Vulkan 实现，唯一接触 Vulkan 的图形模块 |
| `yuri.graphics.rhi.dx11` | `rhi/dx11/` | Direct3D 11 实现（仅 Windows 构建，经 `import win32;` 访问 D3D11/DXGI） |

依赖自下而上：`types → geometry → text → svg → canvas → rhi → rhi.vulkan / rhi.dx11`（`Canvas` 导入 `svg`，
`draw_svg()` 直接把文档展开成顶点）。Vulkan 相关的第三方屏障（vulkan-hpp 的 `vk::`、`yuri::vulkan::vulkan_context()`）
在 `src/vulkan/`，只有 `rhi.vulkan` 导入它；Windows 下的 Win32/D3D11/DXGI 屏障统一在 `src/win32/win32.cppm`
（`import win32;`），只有 Windows 专用模块导入它。

## 类型

- **`Color`** 是 `std::uint32_t`，布局 `0xAARRGGBB`，本身不预乘。预乘发生在三处：GPU 顶点着色器解包颜色时、
  `Image` 的像素、混合因子（`One / OneMinusSrcAlpha`）。颜色插值用 `lerp_premul()`，在预乘空间里做。
- **几何类型** `Point`、`Size`、`Rect`、`RRect`、`Matrix` 都是平凡的值类型，成员函数绝大多数是 `constexpr`。
  `Rect` 是左闭右开；`Matrix` 是仿射矩阵，`map_rect()` 顺带算出轴对齐包围盒。
- **`Paint`** 的字段：`color`、`stroke_width`、`style`（填充或描边）、`stroke_cap`、`stroke_join`、`blur_sigma`。
  透明度不是独立字段，取 `color` 的 Alpha。`blur_sigma` 只在 `save_layer()` 里使用。
  `anti_alias` 字段目前没有任何读取点，抗锯齿恒开。
- **`Path`** 是动词序列加控制点：`Move`、`Line` 各占 1 个点，`Quad` 占 2 个，`Cubic` 占 3 个，`Close` 不占。
  用 `PathBuilder` 逐段构造后 `detach()`。
- **`Image`** 是预乘的 RGBA8 像素加完整的 mipmap 链。`from_encoded()` 识别 PNG 签名（libpng）和 JPEG 签名
  （libjpeg-turbo）；PNG 的 16 位、调色板、透明表、灰度都会先转成 8 位 RGBA。mipmap 在 CPU 上生成，
  每一级是上一级的 2×2 盒式平均，一直到 1×1，所有层连续存放在一个缓冲里。`level(i)` 返回第 `i` 级。

## 矢量几何

`draw_path()` 和 `draw_svg()` 在 CPU 上把形状变成三角形，三步都在 `geometry.cppm` 里，输出统一的 `FillVertex`：
`x`、`y`、`color` 和 5 个边距。

### 曲线展平 `flatten_path()`

单遍遍历路径的动词，把二次、三次贝塞尔曲线变成折线。每条曲线的段数由曲率一次估出，不做递归细分：
`segment_count = clamp(ceil(sqrt(flatness / tolerance)), 1, 上限)`，二次曲线上限 64 段，三次曲线 128 段。
`tolerance` 是路径空间里的长度，调用方传入 `0.1 / 缩放`，折合设备空间约 0.1 像素。

### 描边展开 `stroke_contour()`

一条描边被拆成一串**互不重叠的凸片段**，每个片段是一条闭合多边形：

| 片段 | 形状 |
|---|---|
| 线段 | 四边形，拐角处是梯形 |
| 拐角 | 圆角是扇形；尖角是四边形，半角的余弦小于 `1 / miter_limit` 时退化为斜切；斜切是三角形 |
| 端帽 | 平头不生成片段；圆头是半圆扇形；方头是向外延伸半个线宽的矩形 |

片段之间只共享接缝边。`Contour::boundary` 把接缝边标出来，它们不参与抗锯齿，所以半透明的描边在拐角处
不会叠加变深。

每个顶点还带着 `Contour::rim`：它两侧轮廓边的方向。相邻两个片段的共享顶点拿到的是同一对边，
三角化时算出的外扩位移因此完全相同，外扩之后既不留缝，也不重叠。曲率半径小于半个线宽时翻折到内侧的长边
同样标成接缝，不外扩。

### 三角化 `tessellate_fill()`

- 每条轮廓独立做耳切。**不处理洞、自交和奇偶规则**，重叠的轮廓会重复填充。
- 顶点沿轮廓的斜接方向向外扩半个像素（斜接长度上限 4 像素），边距在移动之后的位置上取值。
- 每个三角形挑选与它相关的最多 5 条轮廓边：先是三角形自己的轮廓边，再是顶点的另一条邻边，
  最后是凸角处相邻的边。`edge[k]` 是顶点到第 `k` 条轮廓边直线的有符号距离，外侧为正，未使用的槽位填 `-1e4`。

### 解析抗锯齿

片元着色器对每条边算覆盖度 `cover = clamp(0.5 - edge, 0, 1)`，再按相邻两条边法线的夹角把它们合起来：
夹角的余弦越接近 1，越取两者的小值；越接近 −1，越取两者的乘积。效果是曲线上（相邻边几乎同向）覆盖度
不会衰减，薄片的两条边（法线反向）各算各的，细线两侧都保留。抗锯齿带是以轮廓为中心的 1 像素。

## 画布与绘制列表

`Canvas` 维护一个状态栈，每帧由 `begin(width, height)` 开始：

```cpp
struct Canvas::State {
  Matrix matrix;     // 局部坐标到设备像素
  Rect clip_rect;    // 设备像素空间的裁剪矩形
  ClipCornerRadii clip_radii; // 四角圆角裁剪半径，0 表示直角
  float opacity;     // 绘制内容的图层不透明度；图层的不透明度在合成时才应用，所以它恒为 1
  bool layer_open;   // 本层是否打开了需要合成的离屏图层
};
```

- **保存与恢复**：`save()` 压栈，`restore()` 弹栈并自动闭合其间打开的图层。
- **变换**：`translate()`、`scale()`、`rotate()`、`concat()` 都是右乘到当前矩阵上。
- **裁剪**：`clip_rect()` 与 `clip_rrect()` 都与当前裁剪区域求交，只为仍落在原角上的结果角保留圆角；
  被矩形切出的直边不会按新切口重新裁圆。裁剪矩形写进每个实例，所以裁剪不会打断合批。
- **图层**：`save_layer(bounds, paint)` 不带透明度和模糊时退化为 `save()`，否则往绘制列表里写一对
  `BeginLayer` / `EndLayer`，中间的内容画进离屏纹理，再按透明度、圆角裁剪和模糊合成回来。
  图层完全不透明度接近 0 或范围是空时，直接清空裁剪，跳过其后的全部绘制。
- **提前剔除**：图元落在裁剪矩形之外时直接丢弃，不写进绘制列表。
- **描边边带**：没有圆角裁剪、且中心空洞面积不小于 768 像素²的描边矩形，拆成顶、底、左、右 4 条互不重叠的
  边带，跳过中心空洞的光栅化。
- **文本落位**：只有平移时纵向吸附到整数像素；横向在字体启用亚像素定位时保留 1/4 像素相位，否则也吸附。

`DrawList` 每帧复用：`reset()` 只清空长度，不释放容量。三种数据各是一个数组，另有一个批次列表：

| 批次 | 数据 | 合并规则 |
|---|---|---|
| `QuadAtlas` | `QuadInstance` | 相邻的同类批次自动合并；形状和字形共用字形图集纹理 |
| `QuadImage` | `QuadInstance` | 相邻批次引用同一张图片时合并 |
| `Mesh` | `PathVertex` | 相邻的网格批次合并 |
| `BeginLayer` / `EndLayer` | 图层范围、裁剪、模糊半径、透明度 | 不合并 |

```cpp
struct alignas(16) QuadInstance {   // 64 字节 = 1 条缓存行
  float bounds[4];        // (x0, y0, x1, y1)；旋转矩形和椭圆时是 (中心 x, 中心 y, 半宽, 半高)
  float clip_rect[4];     // 像素空间的裁剪矩形
  float uv_rect[4];       // 纹理坐标、线段端点，或旋转矩形和椭圆的两条局部坐标轴
  std::uint32_t color;    // 0xAARRGGBB
  std::uint32_t radius_stroke; // 低 16 位圆角半径、高 16 位描边宽度，12.4 定点
  std::uint32_t type_clip;     // 低 8 位图元类型、高 16 位最大圆角裁剪半径
  std::uint32_t flags;         // 四角非均匀时的圆角相对半径（每角 8 位），0 表示四角相等
};

struct PathVertex {                // 48 字节
  float x, y;             // 像素坐标
  std::uint32_t color;
  float clip_rect[4];
  float edge[5];          // 到 5 条轮廓边的有符号距离
};
```

圆角半径、描边宽度等参数用 12.4 定点打包，范围 0 到 4095.9375 像素。

## 文本

文本被预先烘焙成 `TextBlob`：每个字形在字形图集里有一块位图，绘制时每个字形是一条 64 字节的实例。
同一份文本每帧只做坐标变换，不再访问 FreeType。

### 第三方屏障与字体加载

- FreeType 和 Fontconfig 的头文件只出现在 `yuri.graphics.text:freetype` 的全局模块片段里，对外只导出用到的
  FreeType 类型和函数；Fontconfig 的名字不出屏障。
- FreeType 库是进程级单例，第一次使用时初始化，进程退出时释放。Fontconfig 每次查询现建现毁。
- `Typeface::load_from_file()` 加载字体文件。`font::load_from_file(path, prefer_bold_fallback)` 在加载失败时用
  Fontconfig 匹配 `sans-serif` 作为回退；`font::default_font()` 和 `font::bold_font()` 是框架自带的入口。
- 没有按任意族名匹配字体、缺字形时逐码点回退到别的字体、字距调整、整形（shaping）和双向文本。

### 字形与字形图集

- `Typeface::glyph()` 先按缓存键查图集，未命中才让 FreeType 栅格化一个 **8 位灰度位图**（不是彩色位图）写进图集。
  缓存键是 64 位：字体面、字号、描边宽度、相位、是否 hinting、Unicode 码点。
- hinting 可开关。关闭时使用线性度量和 `FT_LOAD_NO_HINTING`，字形轮廓不受像素网格约束。
- 描边字形用 FreeType 的 stroker 沿轮廓居中展开后再栅格化：圆头、圆角，斜接上限 4。描边宽度 0.25 到 63.75 像素，
  步进 1/4 像素。
- `GlyphAtlas` 是一张 2048×2048 的 R8 纹理，行架装箱：当前行放不下就换行，整张放不下就清空重建并把纪元
  `epoch()` 加一。字形之间留 1 像素，左上角保留一块纯色像素作回退。

### `TextBlob`

- `TextBlob::make(text, font)` 解码 UTF-8，逐码点取字形，生成 `PositionedGlyph`（位置、宽高、图集坐标），
  并记下烘焙时的图集纪元。空格没有位图，不占实例。
- 每次绘制开头调用 `ensure_fresh()`：纪元变了（图集被清空过）就按保存的原始文本重新烘焙。
- 一个 `TextBlob` 同时只缓存一组填充字形和一组描边字形，相位或描边宽度变了就重新烘焙。
- `Font` 的默认字号是 14，`pixel_size()` 把字号四舍五入并限制在 1 到 4095。`measure_text()` 逐码点累加步进得到
  总宽度；`FontMetrics` 提供 `ascent`、`descent`、`leading`、`height`。

### 落位与截断

- 文本测量与省略号截断由 `yuri.graphics.text` 的排版辅助函数提供：`text_bounds()` 返回可见墨迹边界，
  `measure_text_width()` / `measure_text_size()` 返回宽度与布局尺寸，`line_height()` 返回不含行间间距的行高，
  `ellipsize_text()` 返回不超过指定宽度的文字并在放不下时以省略号结尾。`RenderText` 与上层窗口共用这套 API，
  `Canvas` 和 `TextBlob` 只见到截断后的文本；`RenderText` 在文本或区域变化时截断、测量、对齐并重建 `TextBlob`。
- `Canvas::draw_text_blob()` 决定吸附规则：矩阵只有平移时纵向吸附到整数像素；字体开启水平亚像素定位时横向量化到
  1/4 像素并挑选对应相位的字形，否则也吸附。矩阵带缩放或旋转时不吸附，按画布的缩放拉伸字形位图。
- 框架内的控件没有开启亚像素定位，界面上的文本相位恒为 0。

## SVG

`SvgDocument` 用 expat 解析一个 SVG 子集，把它展开成填充三角形后交给 Mesh 管线，与 `draw_path()` 走同一条
路径抗锯齿流程。

- **元素**：`path`、`rect`（`rx`/`ry`）、`circle`、`ellipse`、`line`、`polyline`、`polygon`，以及嵌套的 `g`、`a`、
  `svg`。path 支持 `M L H V C S Q T A Z`，圆弧每段不超过 90°，转成三次贝塞尔；圆、椭圆和圆角矩形也转成
  三次贝塞尔。其余元素连同子树一起跳过。
- **属性**：`fill`、`stroke`、`color`、`stroke-width`、`stroke-miterlimit`、`stroke-linecap`、`stroke-linejoin`、
  `opacity`、`fill-opacity`、`stroke-opacity`、`display`，以及内联的 `style` 属性。长度只认无单位和 `px`。
  `transform` 支持 `matrix`、`translate`、`scale`、`rotate`、`skewX`、`skewY`。样式沿树继承，`opacity` 和
  `display` 不继承。
- **`currentColor`** 在绘制时替换：文档里有 `color` 属性取它，否则取调用方传入的回退色。
- **缓存**：`rebuild()` 一次性完成全部图形的曲线展平、填充三角化、描边展开，把顶点缓存在文档里。
  每帧的 `emit()` 在矩阵轴对齐、缩放与缓存相差不超过 0.1% 时直接复用缓存，只做平移和着色；缩放变化或矩阵
  非轴对齐时重新三角化。描边在文档坐标系里按用户单位展开，随矩阵一起缩放。
- **不支持**：渐变、裁剪路径、遮罩、滤镜、文本、`use` 引用、外部 CSS 文件；`rgba(...)` 形式的颜色不被识别；
  `fill-rule` 不解析，所以轮廓之间的洞不会出现。

## 渲染后端抽象

`yuri.graphics.rhi` 只定义三个接口，调用方用 `unique_ptr` 持有它们：

| 接口 | 作用 |
|---|---|
| `RenderDevice` | `create_swapchain(desc)`、`create_offscreen_target(width, height, 飞行中帧数)`、`wait_idle()` |
| `Swapchain` | `begin_frame()` 返回复用的 `Canvas*`；`end_frame(是否采集 GPU 时间)` 提交并呈现，返回是否需要重建；`recreate()`、`set_present_mode()` |
| `OffscreenTarget` | `begin_frame()`、`submit()`、`wait_idle()`、`readback_bgra()` / `readback_rgba()` |

`rhi::default_device()` 在第一次调用时按当前平台默认后端创建设备（Windows 默认 `Direct3D11`，Linux 默认 `Vulkan`，
可在首次调用前用 `rhi::set_default_backend()` 切换），之后一直复用。环境变量 `YURI_GPU` 可按适配器名称子串指定
使用的 GPU（未设置时取枚举到的第一个硬件设备）。`SwapchainDesc` 带着 `NativeWindowHandle`、像素尺寸、
是否透明和呈现模式；`NativeWindowHandle` 的类型来自 `yuri.platform`，所以 RHI 层不依赖任何窗口库。

离屏目标用于测试和基准：每个飞行中帧各有一张设备本地的 BGRA8 图像，`readback_*()` 同步读回像素，
自动化测试靠它做像素断言。

## Vulkan 后端

### 着色器

后端只有三个着色器程序，GLSL 源码和预编译的 SPIR-V 都在 `shaders.cppm` 里，构建时不需要着色器编译器。

| 管线 | 输入 | 技术 |
|---|---|---|
| Quad | 每实例 64 字节，`TriangleStrip`，`draw(4, 实例数)` | 解析距离场：圆角矩形、椭圆（圆是精确的）、圆角裁剪；片元着色器按图元类型分支 |
| Mesh | 每顶点 48 字节，`TriangleList` | 边距插值加屏幕空间导数的解析抗锯齿 |
| Blur | 不绑定顶点缓冲，一个覆盖全屏的大三角形 | 可分离高斯模糊，权重在片元内归一化 |

三个管线的公共状态：单采样、不剔除、动态视口和裁剪区、预乘混合 `Out = Src + Dst × (1 − Src.a)`。
视口变换放在 16 字节的推送常量里。Quad 和 Mesh 管线按（颜色格式， 最终布局）缓存。

8 种图元由 `PrimitiveType` 的数值对应到片元着色器里的分支：实心矩形、描边矩形、字形、图片、圆、线段、
旋转矩形、椭圆。SDF 的覆盖度是 `clamp(0.5 − d, 0, 1)`，距离不小于 0.5 的片元直接丢弃。

### 每帧流程

**窗口交换链**

1. `begin_frame()`：轮转到下一帧槽，无限等待这一槽的围栏（上一轮用它的工作已经完成），读取这一槽上一轮的
   GPU 耗时，`acquireNextImageKHR` 取一张交换链图像，然后 `canvas_.begin()`。交换链过期时返回空指针。
2. 控件树往这个 `Canvas` 里录制。
3. `end_frame()`：重置这一槽的命令池并开始录制，`record_draw_list()`，提交，呈现。提交时等待
   “图像可用”信号量，触发“绘制完成”信号量和这一槽的围栏。呈现返回“过期”或“次优”时告诉调用方重建。

**离屏目标**

`begin_frame()` 取下一槽并等它的围栏；`submit()` 录制后带围栏提交，立即返回；`wait_idle()` 等全部槽。

**帧槽与同步**

- 飞行中帧数：窗口等于交换链的图像数（请求 `minImageCount + 1`），每张图像一个槽；离屏是调用时指定的数量。
- 每个槽独占一个命令池、一条主命令缓冲、一个围栏和一个“图像可用”信号量；每张交换链图像另有一个
  “绘制完成”信号量。没有使用事件或时间线信号量。
- 上传缓冲持久映射，从 64 KiB 起按 2 倍增长，只增不减。实例、网格顶点、图片像素和字形图集的脏行带
  都经它上传。

**呈现与重建**

- 呈现模式有 `Fifo`、`Mailbox`、`Immediate`，不支持时依次回退到 `Fifo`；`ui::Window` 固定用 `Fifo`。
- 透明窗口请求预乘 Alpha 合成（不支持时退回不透明），清屏色和混合都是预乘的。
- `recreate()` 先销毁帧缓冲等资源（保留 Surface，等待设备空闲）再重建。按需渲染和帧回调不在这层，
  由 `ui::Window` 负责，见[窗口、平台与事件](window.md)。

### 录制 `record_draw_list()`

1. **准备**：回收不再使用的图片纹理和图层纹理，上传字形图集的脏行带，为带图片的批次确保纹理存在，
   把全部实例和网格顶点拷进这一槽的上传缓冲。
2. **`QuadAtlas` / `QuadImage`**：绑定 Quad 管线和实例缓冲，一次 `draw(4, 批次实例数)` 画完整个批次。
   图片批次绑定这张图片的描述符集，其余绑定字形图集。
3. **`Mesh`**：绑定 Mesh 管线和顶点缓冲，`draw(批次顶点数)`。
4. **`BeginLayer`**：从纹理池取一个图层槽位，把渲染目标切到它的帧缓冲。空图层、超过最大嵌套深度
   （4 层）或范围无效的图层不建纹理，内容直接画进当前目标。
5. **`EndLayer`**：需要时做模糊，然后把图层当作一张预乘纹理合成回打开这一层时的目标，即主目标或外层图层；
   嵌套的图层因此逐层合成，内层的不透明度作用在外层之内。透明度用实例颜色的 Alpha，
   圆角裁剪用 Quad 管线的圆角裁剪。

**图层纹理池**按帧槽独立维护，尺寸向上对齐到 64 像素，以减少动画中的重复分配；申请时复用尺寸相同且空闲的
槽位，录制过程中不销毁，下一次录制这一槽时回收上一帧没用到的。

**模糊**是可分离的高斯：先水平、再垂直各一遍，采样半径是 `min(32, ceil(2.5 σ))`。σ 小于 0.25 不做。
模糊图层按需降低渲染分辨率：图层纹理上的 σ 超过 6 时逐级减半，最多降到 1/8，在低分辨率上做模糊。

### 字形图集、图片与计时

- **字形图集**是一张 2048×2048 的 R8 纹理。字形由 FreeType 在 CPU 上栅格化时写入 CPU 侧的影子里；
  CPU 维护脏行的并集，每次录制开始前把这段行带一次上传，所以一段脏带只传一次。
- **图片纹理**按 `Image::id()` 缓存，第一次用到时连同全部 mipmap 层级一次上传，三线性采样。
  `Image` 销毁后纹理再保留 6 次录制才回收。采样是线性过滤加 mip 线性过滤。
- **GPU 计时**默认关闭，打开后每帧在命令流的前后各写一个时间戳查询。只有 `render_bench` 打开它；
  窗口路径传入的是 `render_stats->monitoring()`，而 `begin_monitoring()` 目前没有调用方。

## Direct3D 11 后端

Direct3D 11 后端位于 `src/graphics/rhi/dx11/`（模块 `yuri.graphics.rhi.dx11`），仅在 Windows 上编译，全部系统
类型与接口通过 `import win32;` 从 `src/win32/win32.cppm` 获取。它是 Windows 下的默认渲染后端，与 Vulkan 后端
共享同一份 64 字节 `QuadInstance`、48 字节 `PathVertex`、图元类型编号与 12.4 定点打包契约，离屏快照逐像素一致。

- **着色器**：6 个 HLSL SM 5.0 着色器源码与预编译 DXBC 字节码内嵌在 `src/graphics/rhi/dx11/shaders.cppm`，
  修改 HLSL 后用 `python3 script/build_dx11_shaders.py`（依赖 Windows SDK 的 `fxc.exe`）重新生成；构建与运行
  期都不依赖 `d3dcompiler`。视口常量中 `scale_y = -2 / (height * downscale)` 翻转 Y 轴以匹配 DX11 NDC。
- **动态上传**：实例缓冲、网格顶点缓冲、图层合成缓冲和视口/模糊常量缓冲均为 `D3D11_USAGE_DYNAMIC`，每帧通过
  `D3D11_MAP_WRITE_DISCARD` 触发驱动内部重命名，无 GPU 停顿；视口常量在尺寸未变时跳过映射。字形图集的脏行带通过
  `UpdateSubresource` 增量上传到 `DXGI_FORMAT_R8_UNORM` 纹理；图片连同完整 mipmap 链一次创建为 `D3D11_USAGE_IMMUTABLE`。
- **离屏图层与嵌套**：与 Vulkan 相同的 64 像素对齐图层池与降采样可分离高斯模糊；录制时维护目标栈，支持嵌套图层
  逐层合成回外层目标，切换 RTV/SRV 前主动解绑以避免 D3D11 读写冒险。
- **交换链与节奏**：不透明窗口采用 `DXGI_SWAP_EFFECT_FLIP_DISCARD` 三缓冲（支持时启用 `ALLOW_TEARING` 供
  `PresentMode::Immediate` 使用）；透明窗口配合 `DwmEnableBlurBehindWindow` 使用 `DXGI_SWAP_EFFECT_DISCARD`。
  垂直同步下若窗口被完全遮挡导致 `Present(1)` 连续瞬间返回，以 `DwmFlush()` 兜底按显示器刷新率限速，避免动画空转。
- **离屏目标与同步**：多缓冲 `DXGI_FORMAT_B8G8R8A8_UNORM` 纹理配 `D3D11.4` `ID3D11Fence` 阻塞等待（不支持的系统回退
  事件查询轮询），GPU 耗时用 `TIMESTAMP_DISJOINT` + 首尾 `TIMESTAMP` 查询采集，像素读回经延迟创建的 `STAGING` 纹理完成。

## 设计要点

- **实例打包**：每个图元就是一条 64 字节的实例，裁剪矩形随实例走。上千个图元合并成一次实例化绘制，
  CPU 侧每帧只是往数组里追加，切换裁剪不会打断批次。
- **解析抗锯齿**：不靠多重采样，形状在片元着色器里用距离场求覆盖度，路径用轮廓边距。曲线处覆盖度不衰减，
  细描边两侧都保留。
- **CPU 侧不分配**：`DrawList`、画布的临时缓冲、路由用的各个数组每帧复用；几何结果缓存在 `TextBlob`
  和 `SvgDocument` 的所有者那边，同一份内容每帧只做坐标变换。
- **热路径跨模块内联**：`Canvas`、`DrawList`、`Matrix`、`TextBlob` 等按绘制项调用的函数显式写了 `inline`，
  原因见[代码样式](style.md)的“跨模块内联”。
- **后端契约**：实例布局、顶点属性表、视口推送常量、图元类型编号、12.4 定点打包和呈现模式的集合，
  在 Vulkan 与 Direct3D 11 两个后端之间逐位一致。

## 已知限制

- **Windows 上 Vulkan 后端的透明窗口不透明**。交换链请求预乘合成，但 NVIDIA 驱动对 Win32 表面只报告
  `Opaque`，于是退回不透明；透明窗口在 Windows 上要用 Direct3D 11 后端。
- **MSVC 的 Debug 构建不提供 Vulkan 后端**，`create_device(BackendType::Vulkan)` 直接抛出说明。vulkan-hpp 的
  成员是模板，MSVC 在 Debug 下把经 IFC 导入的模板体在没有包含其头文件的 RHI 单元里本地实例化，生成的
  函数体不正确（第一处 `PhysicalDevice::getMemoryProperties()` 就崩溃）；Release 构建不受影响。
- 路径填充不处理洞、自交和奇偶规则，重叠的轮廓重复填充。
- `Paint::anti_alias` 不起作用，抗锯齿恒开。
- `Typeface` 和全局字形图集没有加锁：字体的创建、文本的烘焙和绘制需要在同一个线程上，或者由调用方自己同步。
- 字号允许到 4095 像素，但字形图集只有 2048 像素见方，单个字形的位图放不进图集时没有保护。
- SVG 没有文件大小和安全方面的限制，只适合加载可信来源的文档。
- 大面积空心描边拆边带、SDF 椭圆的一阶近似等优化都以像素为单位，缩放很小时观感未单独调校。

## 扩展

**增加一种 SDF 图元**：在 `PrimitiveType` 里加一个枚举值，分别在 `rhi/vulkan/shaders.cppm` 和 `rhi/dx11/shaders.cppm`
的 Quad 片元着色器里加对应的 `v_type` 分支，在 `Canvas` 里加入口并打包实例，然后运行
`python3 script/build_shaders.py`（SPIR-V）和 `python3 script/build_dx11_shaders.py`（DXBC）重新生成内嵌字节码。
枚举值和着色器分支必须一一对应。

**增加一个后端**：实现 `RenderDevice`、`Swapchain`、`OffscreenTarget` 三个接口即可，`Canvas` 及其上层不用改动。
`DrawList` 的数据布局和 `PrimitiveType` 的数值就是与后端的契约，不能单独修改。
