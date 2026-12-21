# 代码样式

本文是 `libs/pixel-journey` 的权威代码规范。修改代码前先读本文，提交前对每个改动文件
运行一次 `clang-format -i <file>`。`AGENTS.md` 的 “Coding Conventions” 指向本文。

## 1. 工具与提交前检查

| 项 | 约定 |
|---|---|
| 语言 | C++23，全面使用 C++ 命名模块（`.cppm`） |
| 格式化 | `.clang-format`：2 空格缩进、100 列、不使用制表符、指针右对齐、`BinPackParameters: false` |
| 静态检查 | `.clang-tidy` 以 `readability-*` 为基线，逐条关闭与项目习惯冲突的检查（如魔法数字、identifier length、成员函数转 static 提示） |
| 文档语言 | 中文（注释、用户可见文案、文档、提交信息） |

提交前依次确认：

1. `clang-format -i <changed-file>`，不要手工对齐缩进。
2. 模块依赖有改动时重新配置并全量编译：`cmake --build build --clean-first`。
3. 至少完成一次干净构建，并手动验证受影响的页面、控件或交互。

## 2. 文件与模块组织

### 2.1 文件

- 文件名使用 `snake_case`：`text.cppm`、`widget_base.cppm`、`progress_bar.cppm`。
- 现有源码全部是 `.cppm`（模块接口单元或实现单元），新增文件沿用 `.cppm`；`.ixx` 属历史遗留，
  不再新增。
- 目录路径、模块路径、命名空间路径一一对应，全部挂在根 `yuri` 下：

| 对象 | 模块 | 接口单元 | 命名空间 |
|---|---|---|---|
| 顶层区域 | `yuri.a` | `src/a/a.cppm` | `yuri::a` |
| 顶层区域的分区 | `yuri.a:p` | `src/a/p.cppm` | 与所属模块相同 |
| 子模块 | `yuri.a.b` | `src/a/b/b.cppm` | `yuri::a::b` |
| 子模块的分区 | `yuri.a.b:p` | `src/a/b/p.cppm` | 与所属模块相同 |

  单文件模块同样放在自己的目录里（`src/log/log.cppm`、`src/application/application.cppm`）。
- 基础层（`yuri.core`、`yuri.utils`、`yuri.log`、`yuri.configuration`、`yuri.application`）的类与函数直接放在根
  命名空间 `yuri` 下（`yuri::Signal`、`yuri::Application`），成组的工具另起子空间（`yuri::timer`、`yuri::uuid`、
  `yuri::profiling`、`yuri::meta`）。
- 对外的主 API 可以平铺在区域命名空间里，不必跟着子模块再分一层：`yuri::graphics::Canvas`（声明在
  `yuri.graphics.canvas`）、`yuri::graphics::Font`（声明在 `yuri.graphics.text`）、`yuri::ui::Widget`
  （声明在 `yuri.ui.core`）。
- 第三方库的命名空间保持原样，不强行改挂：vulkan-hpp 的 `vk::`（`yuri.vulkan` 的辅助类型也放在其中）、
  waylandpp 的 `wayland::`。后两者只出现在平台后端的全局模块片段里，不向上层导出。Win32 API 不同：
  全部系统头文件封装在 `src/win32/win32.cppm`（`export module win32;`），使用方 `import win32;` 后写
  `win32::xxx`（规则见 §2.4）。
- 文件名与模块叶子名或分区名一致。唯一的例外是 `src/graphics/canvas/canvas2d.cppm`：它是分区
  `yuri.graphics.canvas:canvas`，而 `canvas.cppm` 已被接口单元占用。
- 每个目录有一个聚合模块，只做重导出：

```cpp
export module yuri.ui.components;

export import :box;
export import :button;
export import :text;
// ...
```

- 应用代码只导入聚合模块（`import yuri.ui;`、`import yuri.graphics;`、`import yuri.core;`），库内部使用分区
  （`import :base;`）或具体模块（`import yuri.ui.layout;`、`import yuri.graphics.types;`）。

### 2.2 单元内的声明顺序

1. 可选的全局模块片段 `module;`，只放第三方或平台 C 头文件（模块屏障）。
2. 模块声明：`export module yuri.ui.dsl:label;`，分区名与文件名一致。
3. `import std;`。
4. 导入项目模块。
5. 模块级 `using` 声明，紧跟 import 之后。
6. 公开声明：`export namespace yuri::ui::components { ... }`。
7. 实现：重新打开同名命名空间但不加 `export`。

```cpp
export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.graphics.types;
import yuri.ui.layout.core;
import yuri.ui.components;

using namespace yuri::ui;
using namespace yuri::ui::components;

export namespace yuri::ui::dsl {

/** 文字节点。 */
class TextNode final : public NodeBase {
  // ...
};

/** 创建文字节点。 */
TextNode Label(std::string_view text);

} // namespace yuri::ui::dsl

namespace yuri::ui::dsl {

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace yuri::ui::dsl
```

### 2.3 模块内可见性

- 仅供模块内部使用的辅助函数、类型和变量放在导出块之后，省略 `export`，依靠模块链接
  保证唯一性，**不要**使用匿名命名空间（`namespace {}`）。
- 全局单例由模块级变量持有，不做 `static`：

```cpp
// 不要使用 static 和匿名空间，模块保证唯一，移植头文件需特殊处理，ODR 直接报错就行
auto animation_manager_instance = std::make_shared<AnimationManager>(); // 动画管理器实例
export AnimationManager *animation_manager = animation_manager_instance.get(); // 全局动画管理器
```

### 2.4 模块屏障

Vulkan、waylandpp、xkbcommon、FreeType、Fontconfig、libpng 只在模块全局片段中包含，业务代码
不直接 `#include` 第三方头文件。上层需要的名字由屏障逐个导出（`vulkan/api/core.cppm` 的 `using vk::Instance;`、
`text/freetype.cppm` 的 `using ::FT_Bitmap;`）；平台后端不导出任何第三方名字，对外只有一个 `connect()`。

#### Win32 屏障（`src/win32/win32.cppm`）

Windows 头文件体量很大，每多一个包含它的模块单元就多一次完整编译，所以所有 Win32 / DWM / PSAPI / D3D11 / DXGI
头文件只在 `win32.cppm` 的全局片段里包含一次，`export module win32;`。除它之外的任何单元都不得
`#include <windows.h>`、`<d3d11.h>`、`<dxgi.h>`、`<dwmapi.h>`、`<psapi.h>`，一律 `import win32;`。

- 需要新的系统类型或函数时，先在屏障里加 `using ::名字;`，再到使用方调用。
- 宏不能跨模块导出，按下面的规则改写成屏障里的名字：

  | 宏的种类 | 例子 | 改写 |
  |---|---|---|
  | 常量宏 | `WM_SIZE`、`VK_SHIFT`、`INFINITE`、`CW_USEDEFAULT` | `constexpr` 加 `k` 前缀小驼峰：`win32::kWmSize`、`win32::kInfinite` |
  | 函数式宏 | `GET_X_LPARAM`、`FAILED`、`SUCCEEDED` | `constexpr` 函数：`win32::get_x_lparam()`、`win32::failed()` |
  | 返回指针的“宏” | `IDC_ARROW` | `inline` 函数：`win32::idc_arrow()` |
  | 带 `K32` 前缀别名的函数 | `K32GetProcessMemoryInfo` | 薄包装：`win32::get_process_memory_info()` |
  | 带前缀的枚举项（不是宏） | `D3D11_MAP_WRITE_DISCARD`、`DXGI_SWAP_EFFECT_FLIP_DISCARD` | 原名 `using`，保持与 SDK 文档一致：`win32::D3D11_MAP_WRITE_DISCARD` |

- COM 接口指针用屏障自带的 `win32::ComPtr<T>`（不引入 WRL）：`put()` 取输出地址，`as()` 查询接口。
- `SetProcessDpiAwarenessContext` 这类按系统版本动态取的函数，函数指针类型也在屏障里定义并导出。

模块语法上容易踩的几个点：

- **不能导入别的模块的分区**。`import yuri.ui.core:widget_base;` 的冒号写法只在 `yuri.ui.core` 自己的单元里有效，
  其他模块写 `import yuri.ui.core;`。模块内部跨分区使用的不导出函数，在靠前的分区声明、靠后的分区定义，
  定义放在不加 `export` 的命名空间块里（见 `window_base.cppm` 末尾的 `attach_tree`）。
- **接口模块和它的后端不能互相导入**。CMake 把 `yuri.platform` → `yuri.platform.wayland` → `yuri.platform` 的分区
  判定为循环依赖，所以后端不挂在接口模块下面，由上层在编译期选择（`Application` 选平台后端）。
- **前置声明与定义的导出必须一致**。先声明后定义的导出类，前置声明也要写 `export class Widget;`，否则定义处报
  “cannot export redeclaration”。
- **全局片段里的第三方名字在模块里逐个引入**。写 `using ::wayland::surface_t;` 这样的声明，不用 `using namespace`；
  外层命名空间与第三方命名空间同名时（`yuri::platform::wayland` 与 `wayland`），不带 `::` 的名字会解析到自己。

## 3. 命名规范

| 元素 | 规则 | 示例 |
|---|---|---|
| 函数 | `snake_case` | `set_font`、`add_task`、`size_constraints` |
| 类型 | `PascalCase` | `ThreadPool`、`PlayerBar`、`SongInfo` |
| 变量 | `snake_case` | `player_bar`、`cover_image` |
| 常量 | `k` + `PascalCase` | `kBarHeight`、`kCoverSize` |
| 文件、模块分区 | `snake_case` | `song_item.cppm`、`components:song_item` |

1. **函数**：成员函数、全局函数、辅助函数统一 `snake_case`。
   - 简单属性读取直接用属性名，不加 `get_` 前缀，如 `height()`、`size_constraints()`；
     对应 setter 使用 `set_` 前缀。
   - 返回布尔值的判断函数使用 `is_` / `has_` / `can_` 前缀，如 `is_focused()`、`needs_redraw()`。
   - 鼠标处理器统一为 `on_mouse_<动作>`，坐标是本控件坐标；能向外传播的处理器
     （`on_mouse_press`、`on_mouse_release`、`on_mouse_move`、`on_mouse_wheel`）返回 `bool`，`true` 表示已处理。
     左右键不各写一个函数，用 `MouseButton` 参数区分。
   - 构造函数、析构函数、运算符遵循 C++ 语法；重写虚函数与第三方接口保留其要求的名称。
   - 例外：DSL 节点工厂函数按类型命名（`Label`、`Button`、`VBox`、`Stack`），使声明式写法
     读起来接近构造器；返回节点对象的工厂不加 `make_` 前缀。
2. **类型**：`PascalCase`；标签与胶囊类型用 `enum class`，枚举项为 `PascalCase`。
3. **变量**：
   - 类的 `private` 和 `protected` 成员变量统一加 `_` 后缀，不区分单词数量，如 `name_`、
     `size_constraints_`、`render_text_`；静态成员变量同样遵守。
   - `public` 数据成员、参数、局部变量和普通全局变量不加 `_` 后缀，如 `item_clicked`、
     `player_bar`、`cover_image`。
   - 常量按常量规则命名，不因访问权限添加 `_` 后缀。
4. **常量**：`constexpr` 优先于 `const`，命名用 `k` 前缀大驼峰。

### 跨模块内联

**命名模块的 purview 里，类内定义的成员函数不再隐式 `inline`**。这是 C++20 的语言规则而不是编译器的优化选择：
[class.mfct]/1 规定类内定义的成员函数只有在附着于全局模块时才是 inline 成员函数。头文件里的老经验“写在类里就是
inline”在 `.cppm` 里不成立，所以下面这样的函数是一个普通的非 inline 函数：

```cpp
[[nodiscard]] bool contains(const float x, const float y) const noexcept { ... }
```

定义它的模块单元里有函数体，照常内联；**其他任何模块单元**（别的模块，以及同模块的另一个分区）只拿到一条声明，
调用它就是真实的函数调用。显式写 `inline`、`constexpr`、`consteval`，或者类外定义时写上 `inline`，它才重新成为
inline 函数，各个模块单元都能内联它。

实测 Clang 23 与 GCC 16 结果相同：对 32 个对象逐个调用 `contains()` 的扫描循环，不写 `inline` 时约 45 ns，
写 `inline` 后约 17 ns。

因此：

- **只给热路径上的调用加**：每个绘制项、每个文本块、每个控件每帧的绘制、每个输入事件、每个动画步会执行的调用。
  每帧只有一次的调用（`Canvas::begin`、`DrawList::reset`）、布局、初始化和状态变更里的调用不加，收益为零。
  其中的小成员函数（取值、坐标包含判断、简单状态查询）显式写 `inline`，能在编译期求值的写 `constexpr`。
  按这条处理过的有 `Canvas`/`DrawList`/`Matrix`、`TextBlob`/`Font`/字形图集、`Path`/`SvgDocument` 的访问器、
  渲染节点的 `draw`、`MouseRouter::hover()`/`leave()`、`WindowBase::handle_event()` 和 `CubicBezier::solve()`。
- 非字面类型（有非平凡析构的类，例如 `Widget`）的成员函数用 `inline` 而不是 `constexpr`。
- 判断某个函数有没有被内联，看**链接后的可执行文件**的反汇编里有没有对它的 `call`：
  `objdump -d -C <可执行文件> | grep 'call.*函数名'`。模块里的函数在输出中带模块名，形如
  `Widget@yuri.ui.core::contains`，所以要按函数名去找，而不是按 `类名::函数名`。
- **不要在 `.o` 文件上这样查**：可重定位目标文件里 objdump 把外部调用打印成 `call <当前函数+偏移>`，被调函数名
  只在加了 `-r` 之后的重定位行里出现，按函数名 grep 永远是 0 个结果，看起来像“全部内联”。要查目标文件就用
  `objdump -dr`，或者用 `llvm-nm -C <目标文件>` 看它有没有对该函数的未定义引用（`U`）。
- `inline` 只是允许内联，加完要在可执行文件里确认调用点的 `call` 真的消失了。函数体大的（几百字节以上，例如带
  vector 扩容路径的 `DrawList::allocate_atlas_quads()`）标了也不会内联，不要留一个不起作用的 `inline`。
- 声明和调用它的代码在一个分区、定义在另一个分区的函数不能标 `inline`：调用方所在的分区看不到函数体，编译直接
  报 `inline function not defined`。`frame_sink` 就是这种（声明在 `:widget_base`，定义在 `:window_base`）。
- clang-tidy 的 `readability-redundant-inline-specifier` 在 `.clang-tidy` 里是禁用的。它按头文件世界的规则认为类内
  定义的成员函数已经隐式 inline，于是把显式的 `inline` 报成多余；在命名模块里这是误报，不要重新打开。
- GCC 有一个恢复旧行为的开关 `-fmodule-implicit-inline`，但在 GCC 16.2.1 上实测没有效果，不要依赖它。
  MSVC 没有验证过，按语言规则应当相同。

### 渐进统一命名

- 在功能开发或修复时，顺带统一本次已经修改文件的命名，并同步必要的调用处与重写声明。
- 不为统一命名批量修改无关文件；命名调整随对应功能一起提交，避免全仓库重命名。
- 存量接口若已被大量调用方依赖（如 `RenderBorder::setColor`），先随功能迁移调用点，
  再统一改名，不在无关改动中顺手重命名。

## 4. 类成员排列

1. 类内的成员函数和成员变量统一按 `public` → `protected` → `private` 组织；没有成员的访问
   区块可省略。
2. `class` 的各访问区块必须显式写出访问说明符；`struct` 的默认 `public` 可省略，
   `protected` 和 `private` 仍需显式声明。同一访问权限的成员集中声明，避免交替出现多个
   相同访问区块。
3. 成员变量的生命周期依赖顺序要保持显式：需要最后析构的成员（如事件连接 `Connection`、
   `Scope`）放在成员列表最后，析构顺序才能保证先断开连接再销毁其它成员。

```cpp
class ScrollArea : public Widget {
public:
  // ...
protected:
  // ...
private:
  Connection theme_conn_; // 主题订阅连接，最后析构
};
```

## 5. 注释规范

1. **所有函数**必须添加完整的 Doxygen 注释（`/** ... */`）；有形参时需要多行注释，每个形参
   写 `@param`，返回值写 `@return`，可能抛出的异常写 `@throws`。不同函数之间间隔一行。
2. 成员函数仅在**声明**处写注释，实现处不重复。
3. 全局函数或独立函数的 Doxygen 注释放在**定义**前。
4. 代码关键实现需要行内注释，说明“为什么”而不是复述代码。
5. **所有变量**（类成员、全局变量、全局常量）右侧必须添加中文注释，同类声明尽量对齐。
6. 注释、文档和用户可见文案使用中文，保留既有文案风格。

```cpp
/**
 * 设置按钮是否允许交互，并更新对应状态的样式。
 * @param enabled 是否允许交互
 */
void set_enabled(bool enabled);
```

## 6. 函数规范

1. 成员函数该加 `const` 的必须加（`const` 成员函数、`const` 参数）。
2. 函数定义的值参数即使不修改也要加 `const`。
3. 不访问类资源的成员函数应改为独立函数，定义放在命名空间里、类之外。
4. 文件内的局部辅助函数直接定义，无需单独写前向声明。文件顺序为：先所有类声明，再局部
   辅助函数定义，最后类成员函数的类外实现。
5. 类成员函数的声明和实现严格分离，除非短到可以一行写完（如仅一行的内联 getter）。

```cpp
class A {
public:
  /** 创建实例。 */
  A();

private:
  int value_; // 初始值
};

/** 返回默认值。 */
int default_value() {
  return 0;
}

A::A() : value_(default_value()) {
}
```

## 7. 代码风格

1. 参数传递：小类型按值传递，大对象按 `const` 引用传递；需要转移所有权的用值参数加
   `std::move`。
2. **代码尽量一行写完**，不要出现参数拆行却不整齐的写法：

   ```cpp
   // BAD：参数拆行但不够美观
   void PlayerBar::draw_volume_bar(yuri::graphics::Canvas *canvas, const float x, const float cy,
     const float w) const {
   ```

   除非多行参数对齐得很整齐（如多个长参数逐行对齐）。

3. 变量声明尽量一行写完。
4. 指针、引用贴类型书写（`Widget *parent`、`const Theme &theme`），由 clang-format 的
   `PointerAlignment: Right` 保证。
5. 数值与状态更新保持幂等：setter 先比较再写入，避免无意义地标记布局失效或触发信号。
6. 渲染相关的新字段若需要变更，遵循“几何与颜色分离”的既有做法：只有几何变化时才重新布局
   内容区域。
7. 单行语句在 if else for里都需要加{} 不允许出现一行单独写不加括号

## 8. 提交前自查清单

1. 文件与模块命名、分区命名是否符合 `snake_case`。
2. 新增函数是否都有 Doxygen 注释，新增变量是否都有右侧中文注释。
3. 类成员是否按 `public` → `protected` → `private` 排列，连接类成员是否在最后。
4. 是否对改动文件执行了 `clang-format -i`。
5. 是否完成干净构建，并手动验证受影响的控件、页面或播放流程。
6. 提交信息使用中文 Conventional Commits，例如 `feat(yuri-music): 新增用户资料卡`，
   无关改动拆开提交。
