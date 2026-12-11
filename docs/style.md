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

- 文件名使用 `snake_case`：`render_text.cppm`、`widget_base.cppm`、`progress_bar_node.cppm`。
- 现有源码全部是 `.cppm`（模块接口单元或实现单元），新增文件沿用 `.cppm`；`.ixx` 属历史遗留，
  不再新增。
- 每个目录有一个聚合模块，只做重导出：

```cpp
export module yuri.ui.components;

export import :box;
export import :button;
export import :text;
// ...
```

- 应用代码只导入聚合模块（`import yuri.ui;`、`import yuri.core;`），库内部使用分区
  （`import :base;`）或具体模块（`import yuri.ui.layout;`）。

### 2.2 单元内的声明顺序

1. 可选的全局模块片段 `module;`，只放第三方或平台 C 头文件（模块屏障）。
2. 模块声明：`export module yuri.ui.dsl:label;`，分区名与文件名一致。
3. `import std;`。
4. 导入项目模块。
5. 模块级 `using` 声明，紧跟 import 之后。
6. 公开声明：`export namespace ui::components { ... }`。
7. 实现：重新打开同名命名空间但不加 `export`。

```cpp
export module yuri.ui.dsl:label;

import std;
import :base;
import yuri.skia.api;
import yuri.ui.layout.core;
import yuri.ui.components;

using namespace ui;
using namespace ui::components;

export namespace ui::dsl {

/** 文字节点。 */
class TextNode final : public NodeBase {
  // ...
};

/** 创建文字节点。 */
TextNode Label(std::string_view text);

} // namespace ui::dsl

namespace ui::dsl {

TextNode Label(const std::string_view text) {
  return TextNode(text);
}

} // namespace ui::dsl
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

Vulkan、Skia、GLFW、平台头文件只在模块全局片段中包含，随后以 C++ 模块重新导出，业务代码
不直接 `#include` 第三方头文件。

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
   void PlayerBar::draw_volume_bar(SkCanvas *canvas, const float x, const float cy,
     const float w) const {
   ```

   除非多行参数对齐得很整齐（如多个长参数逐行对齐）。

3. 变量声明尽量一行写完。
4. 指针、引用贴类型书写（`Widget *parent`、`const Theme &theme`），由 clang-format 的
   `PointerAlignment: Right` 保证。
5. 数值与状态更新保持幂等：setter 先比较再写入，避免无意义地标记布局失效或触发信号。
6. 渲染相关的新字段若需要变更，遵循“几何与颜色分离”的既有做法：只有几何变化时才重新布局
   内容区域。

## 8. 提交前自查清单

1. 文件与模块命名、分区命名是否符合 `snake_case`。
2. 新增函数是否都有 Doxygen 注释，新增变量是否都有右侧中文注释。
3. 类成员是否按 `public` → `protected` → `private` 排列，连接类成员是否在最后。
4. 是否对改动文件执行了 `clang-format -i`。
5. 是否完成干净构建，并手动验证受影响的控件、页面或播放流程。
6. 提交信息使用中文 Conventional Commits，例如 `feat(yuri-music): 新增用户资料卡`，
   无关改动拆开提交。
