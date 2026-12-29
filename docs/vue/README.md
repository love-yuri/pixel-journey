# Vue 单文件组件

本目录是 Yuri UI 的 Vue 单文件组件（`.vue`）使用文档。设计约定见 [设计文档](../vue.md)。
`.vue` 文件由原生 `yuc`（C# / .NET 11 Native AOT）校验并编译成 C++23 模块，最终由现有 Yuri UI
控件、布局和渲染器显示；应用构建与运行不依赖 Node.js、npm、TypeScript、浏览器、Vue 运行时或常驻编译器。

- [快速 Demo](#快速-demo)
- [示例工程](#示例工程)
- [支持的组件与属性速查](#支持的组件与属性速查)
- [命令行、CMake 与预览器](#命令行cmake-与预览器)
- [新建项目](#新建项目)
- [诊断与错误](#诊断与错误)

## 快速 Demo

下面是一个完整可运行的计数器 `counter.vue`：

```vue
<script setup lang="ts">
import { ref } from 'yuri-ui';

const count = ref(0);

function add(): void {
  count.value++;
}

function reset(): void {
  count.value = 0;
}
</script>

<template>
  <VBox class="gap-3 p-4">
    <Label class="total">已点击 {{ count }} 次</Label>
    <HBox class="gap-2">
      <Button @click="add">加一</Button>
      <Button :enabled="count > 0" @click="reset">重置</Button>
    </HBox>
  </VBox>
</template>

<style scoped>
.total {
  font-size: 20px;
  color: #e85579;
}
</style>
```

初始显示“已点击 0 次”，重置按钮禁用；点击“加一”后文本变为“已点击 1 次”且重置按钮启用；
点击“重置”恢复初始状态。每次挂载生成独立的组件实例，两个计数器互不影响。脚本中读写 ref 必须显式使用
`.value`；模板中按 Vue 习惯自动解包。

以下命令假设应用项目将计数器放在 `examples/counter.vue`，入口为 `examples/app.vue`，
且已将 `yuc` 加入 PATH。

```bash
# 校验模板、脚本、样式和 preview 数据
yuc check examples/counter.vue

# 生成 C++23 模块与 manifest.json
yuc build examples/counter.vue --out build/generated

# 生成 UI IR 并离屏渲染快照
yuc ir examples/counter.vue --out build/counter.ir.json
yuri-ui-preview --ir build/counter.ir.json --snapshot build/counter.png

# 重新生成并提交 UI 库的类型声明（业务模块声明在应用项目中单独刷新）
yuc types --out types

# 监听修改并连接/启动预览器
yuc watch examples/app.vue --preview
```

UI 仓库不包含编译器源码。`yuc` 在独立的 C# 编译器仓库中构建和发布，使用时将其可执行文件加入 PATH
（或通过 CMake 的 `-DYUC_EXECUTABLE=<path>` 指定）。

CMake 接入示例（`yuc` 需要已加入 PATH，或通过 `YUC_EXECUTABLE` / 函数参数 `YUC` 指定）：

```cmake
include("${YURI_SOURCE_DIR}/cmake/yuri-ui-views.cmake")

yuri_add_views(yuri_demo FILES src/app.vue ROOT src)
```

C++ 侧只需要创建窗口并挂载生成的页面：

```cpp
import yuri.ui;
import yuri.application;
import yuri.views.app;

void run_demo(const yuri::Application &app) {
  yuri::ui::Window window(1080, 720, "Yuri UI Vue Demo");
  window.content().set_layout(new yuri::ui::layout::LayersLayout());
  yuri::ui::dsl::mount_into(window.content(), yuri::views::app::create_app());
  window.show();
  app.run();
}
```

## 示例工程

下面以应用项目的 `examples/` 目录为例说明文件组织。框架仓库自身不提供 `yuri_demo` 目标。

| 文件 | 作用 |
|---|---|
| [`examples/app.vue`](../../examples/app.vue) | demo 根页面：标题栏 + 计数器卡片 + 歌单卡片，带 `<preview>` 尺寸 1080×720 |
| [`examples/counter.vue`](../../examples/counter.vue) | 计数器子组件：`ref` 状态、两个函数、`:enabled` 绑定 |
| [`examples/example.vue`](../../examples/example.vue) | 歌单父组件：`ref` 数组/当前歌曲/播放状态，`v-for` + `:key`，动态 `:class`，调用子组件事件并传入行 ID |
| [`examples/song_item.vue`](../../examples/song_item.vue) | 歌单行子组件：`defineProps`、`toRefs(props)`、`defineEmits`、动态 `:class`、`<preview lang="json">` |
| [`examples/main.cpp`](../../examples/main.cpp) | 只负责启动窗口并挂载生成的 `yuri::views::app::create_app()` |

`yuri_add_views` 会沿入口的导入关系收集组件。修改 `.vue` 后重新构建会增量更新生成模块，
构建工程不需要 Node.js 或 npm。

## 支持的组件与属性速查

节点标签与控件映射：

| 标签 | 生成控件 | 说明 |
|---|---|---|
| `div` | `Widget` + `VBox`/`HBox`（有背景/圆角或动态内边距时外层包 `Border`） | 默认纵向排列；`flex` 横向、`flex-col` 纵向 |
| `span` | `Label` | 单行文本/插值 |
| `h1`–`h6` | `Label`（`role=Heading1`–`Heading6`） | 预设不同字号并加粗的标题文本，可用 `class`、`:class` 或显式 `role` 覆盖 |
| `button` | `Button` | 只接受文本/插值，支持 `@click` |
| `VBox` / `HBox` | 纵向/横向盒布局 | 支持 `spacing`、`padding` 属性 |
| `Label` | 文本控件 | 支持 `text`、`color`、`size`、`role` |
| `Button` | 按钮控件 | 支持 `text`、`variant`、`enabled`、`@click` |
| 局部导入的 `.vue` 组件 | 生成的 C++ 组件实例 | 支持 props 与自定义事件，不支持插槽和 `class` |

所有节点支持通用属性：`width`、`height`、`min-width`、`max-width`、`min-height`、
`max-height`、`flex`、`enabled`、`visible`，以及 `class` / `:class`。完整规则见
[Vue 语法支持](vue-syntax.md)。

## 命令行、CMake 与预览器

### `yuc`

| 命令 | 说明 |
|---|---|
| `yuc check <file.vue...> [--shorthand]` | 递归检查导入的局部组件；错误返回非零状态；`--shorthand` 仅兼容旧版 `void` 函数声明 |
| `yuc types --out <dir>` | 刷新项目业务模块声明（如 `app-player.d.ts`）；UI 库的完整声明与 Web Types 位于框架 `types/` 并随仓库提交 |
| `yuc build <file.vue...> --out <dir> [--root <dir>] [--single] [--depfile <file>]` | 生成 C++23 模块与 `manifest.json`；内容未变时保留时间戳 |
| `yuc plan <file.vue...> --out <dir> [--root <dir>]` | 以 JSON 输出输出路径、模块名和传递依赖，供 CMake 配置阶段使用 |
| `yuc ir <file.vue...> [--out <file>] [--root <dir>]` | 输出版本化 UI IR（`formatVersion: 1`） |
| `yuc watch <file.vue...> --preview [--port <n>]` | 监听变化并增量发送 IR；编译失败发送诊断并保留上一次可用界面 |
| `yuc create <name>` | 从框架仓库或本地工作目录创建新项目（见下文） |

模块名和输出路径按源文件相对 `--root`（默认当前工作目录）的路径生成，例如 `examples/example.vue`
在根目录执行时生成 `examples/example.cppm` 与模块 `yuri.views.examples.example`；
不同目录的同名组件不会冲突。各命令都支持 `--metadata <file>` 覆盖元数据路径；
存在 `yuc.json` 的项目默认读取依赖目录中的 `metadata/yuri-ui.json`，并合并项目根目录
`metadata/yuri-ui.json`（或 `yuc.json` 的 `metadata` 字段）登记的应用模型与命令，不修改框架源文件。

元数据位于 [`metadata/yuri-ui.json`](../../metadata/yuri-ui.json)，登记原生组件、
属性 setter/类型、可绑定性与信号，以及业务模块导出。

### CMake

`cmake/yuri-ui-views.cmake` 提供 `yuri_add_views`，使用前需要在应用的 `CMakeLists.txt` 中显式包含：

```cmake
# 禁用import std的dev提示
if(COMMAND cmake_diagnostic)
  cmake_diagnostic(SET CMD_EXPERIMENTAL IGNORE)
endif()

include("${YURI_SOURCE_DIR}/cmake/yuri-ui-views.cmake")

yuri_add_views(<target>
  FILES app.vue       # 只需列出入口，可指定多个
  [ROOT <dir>]        # 模块名和输出相对路径的根目录，默认当前源码目录
  [OUTPUT_DIRECTORY <dir>]  # 默认 <ROOT>/generated
  [SHORTHAND]         # 兼容旧版 void 函数声明
  [YUC <yuc路径>]     # 指定 yuc；否则用缓存变量 YUC_EXECUTABLE，再否则在 PATH 中查找
  [METADATA <file>]   # 指定元数据文件，默认框架目录的 metadata/yuri-ui.json
)
```

例如，`ROOT src` 让 `src/app.vue` 和它导入的 `src/parts/row.vue` 分别生成
`src/generated/app.cppm` 和 `src/generated/parts/row.cppm`。配置时就会将它们加入目标的
`CXX_MODULES` 文件集。将 `src/generated/` 加入应用的 `.gitignore`，不要再递归收集这些模块。
旧版脚手架若显式指定了构建目录，删掉 `OUTPUT_DIRECTORY` 即可使用默认位置。
不同目标使用同一个 `ROOT` 时，请分别指定独立的输出目录。CMake 4.4 起 `import std;` 属于实验特性，
上面的 `cmake_diagnostic(SET CMD_EXPERIMENTAL IGNORE)` 用于关闭对应的实验性提示。

以目标 `yuri_demo` 为例，配置完成后可按需执行以下命令。

```sh
# 只更新生成源码
cmake --build build --target yuri_demo_views
# 持续监听并更新生成源码
cmake --build build --target yuri_demo_watch
# 在另一终端停止监听
cmake --build build --target yuri_demo_stop_watch
# 编译应用，未启动监听时也会自动生成
cmake --build build --target yuri_demo
```

Ninja 通过依赖文件追踪传递导入。输入变化时，`yuc build` 在构建目录重新生成该目标的组件，
只将内容变化的模块原子替换到源码目录。普通文案和样式修改无需重新配置 CMake。
导入图变化时，新的模块清单会触发重配置。移除导入后，只清理本目标生成且内容未被修改的旧文件。
手动删除生成文件后，下次构建会补齐。

`<target>_watch` 每半秒检查输入，生成失败时保留最后一次成功的源码。
它只更新源码，运行中的界面预览可另开终端执行 `yuc watch src/app.vue --preview`。
避免同时用 `yuc watch --out` 直接写入同一目录。

### `yuri-ui-preview`

`preview/` 下的独立 C++ 程序，链接 `yuri_lib`，解释经过校验的 UI IR：

```bash
# 直接打开 IR 或生成离屏快照
yuri-ui-preview --ir build/app.ir.json
yuri-ui-preview --ir build/app.ir.json --snapshot build/app.png
yuri-ui-preview --ir build/example.ir.json --component SongItem --snapshot build/song.png

# 启动本地 IPC 服务，等待 yuc watch 连接
yuri-ui-preview --host 127.0.0.1 --port 37921
```

- `--component <id|ClassName>`：单独预览子组件，读取子组件的 `<preview lang="json">` 尺寸和 props。
- `--snapshot <out.png>`：不打开窗口，离屏渲染并保存 PNG。
- IPC 使用 127.0.0.1 上换行分隔的 JSON 消息：`ir`（完整 IR）、`update`（改变的组件块）、
  `diagnostics`（编译错误，保留上一次可用界面）。较旧构建号的更新会被丢弃。
- 热更新时按组件路径、列表主键、ref 名称和类型保留状态；缺少组件块时显示占位提示。

## 新建项目

```bash
yuc create music_demo
cd music_demo
yuc check src/app.vue
yuc watch src/app.vue --preview
cmake -S . -B build -G Ninja
cmake --build build --target music_demo
```

`yuc create` 支持 `--output <dir>`、`--libs-dir <dir>`、`--repo <url-or-path>` 与
`--ref <tag-or-commit>`（旧写法 `yuc new project <name>` 仍作为兼容别名保留）：

- 默认依赖目录为 `libs/yuri-ui`，传入 `--libs-dir third_party` 后变为
  `third_party/yuri-ui`，并同步写入 `CMakeLists.txt` 与 `yuc.json`；
- 默认仓库为 `https://github.com/love-yuri/pixel-journey.git`。`--repo` 可指向本机框架目录
  （例如本地 `pixel-journey` 目录）：未显式传 `--ref` 时直接复制该目录的工作区文件（包含未提交修改，
  无需先提交即可测试）；传入 `--ref` 时按 Git 仓库检出指定标签或提交。也可用 `--framework-dir <dir>` 指定本地框架目录；
- 未传 `--ref` 时优先读取发布包记录的配套版本（可执行文件旁的 `framework-ref.txt`），
  开发构建跟随仓库默认分支；
- 目标目录必须不存在或为空目录，失败时保留用户已有文件。

项目目录包含 `yuc.json`（入口、依赖目录、框架提交）、`tsconfig.json`、`package.json`、`.gitignore`、
`CMakeLists.txt`、`src/main.cpp` 与 `src/app.vue`。UI 库的类型声明位于克隆的框架目录
`<libs-dir>/yuri-ui/types/yuri-ui.d.ts`（随 Git 提交），项目 `tsconfig.json` 通过 `extends`
引用框架的 `composite` tsconfig，`package.json` 只登记 JetBrains 自动发现所需的 `web-types` 路径（指向框架根目录的 `web-types.json`）。
`tsconfig.json`、`package.json` 与 `.d.ts` 只用于编辑器，删除后 `check`、`build`、`ir` 和 `watch` 仍可运行。

## 诊断与错误

所有校验错误都带 `文件:行:列`、错误码、原因与可替代写法的建议，例如：

```text
examples/bad.vue:2:5: error [SCRIPT_ERROR]: 普通变量 "count" 不能作为响应式数据源
  提示：如果它会变化，请改为 const count = ref(0)
```

- 未支持的属性、事件、指令、标签、CSS 属性/选择器、Tailwind 类名都会显式报错，不会静默丢弃。
- `yuc check`、`yuc build` 和 `yuc plan` 在存在错误时返回非零状态；
  `yuc watch --preview` 会把诊断发给预览器并继续监听。
- SDK 与原生组件的声明位于 `types/yuri-ui.d.ts`，随 UI 库源码提交；`web-types.json`
  提供 JetBrains 的组件属性补全。项目 `tsconfig.json` 开启 `composite` 并通过 `extends` 引用框架
  `tsconfig.json`，不再需要 `vue-tsc` 或 npm 安装步骤。保留用户修改过的 `tsconfig.json`，
  仅在缺失时重新生成，发现路径差异时给出提示。

## 支持范围文档

- [支持的 CSS 语法](css.md)：选择器、属性、值格式、层叠顺序、动态 class 与不支持项。
- [支持的 Vue 语法](vue-syntax.md)：SFC 块、标签、指令、属性、props/emits、preview 数据与局部组件。
- [Vue 中的 TypeScript 语法](typescript.md)：导入、ref/props/emits、函数、表达式与类型检查。
- [支持的 Tailwind 语法](tailwind.md)：内置工具类、尺度、颜色、任意值、优先级与不支持项。

## 限制

- 首版不承诺兼容浏览器 DOM、任意 JavaScript、完整 CSS 级联、Vue Router、Pinia 或 Web 组件库。
- 复杂业务逻辑交给 C++23 Modules；`.vue` 脚本只支持本文记录的子集。
- 暂不支持插槽、多个根节点、响应式媒体查询/伪类/过渡动画、Tailwind Preflight 与状态/响应式变体。
- Kotlin IDE 插件与 LSP 属于后续阶段；当前使用编辑器 Vue 插件 + 生成的 `.d.ts` / `web-types.json` 提供补全。
