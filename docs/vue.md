# Yuri UI 的 Vue 单文件组件支持指南

**迁移目标**　用 C# 和 .NET 11 Native AOT 重写 `yuc`，让开发者只用 Git、已发布的原生工具和
[C++ 构建环境](../README.md) 就能新建、检查、预览和编译 `.vue` 项目。Vue 3、CSS 和
Tailwind CSS 4 只提供常用语法。编译和运行均由 Yuri UI 自己完成。

**当前进度**　仓库已有 TypeScript 版 `yuc`、原生预览器和 C++ 生成链路。
本文规定下一版的实现与验收标准。`yuc create`（兼容旧 `yuc new project`）和根目录的 C# 工程均为迁移目标。
[现有示例说明](vue/README.md) 可用于核对旧版行为。其中依赖 npm 的命令仅适用于旧版。

## 1. 用户工作流

发布包提供宿主机可执行文件 `yuc` 和 `yuri-ui-preview`，Windows 下带 `.exe` 后缀。
将它们放在同一目录并加入 PATH。应用开发者无需安装 .NET SDK、Node.js、npm 或 TypeScript。
构建应用仍需要本机 C++23 模块工具链、CMake、Ninja 和对应平台的图形依赖。

```sh
yuc new project music_demo
cd music_demo
yuc check src/app.vue
yuc watch src/app.vue --preview
```

在另一个终端进入项目根目录，构建原生程序。

```sh
cmake -S . -B build -G Ninja
cmake --build build --target music_demo
```

### 1.1 新建项目

```text
yuc new project <name> [--output <dir>] [--libs-dir <dir>] [--repo <url-or-path>] [--ref <tag-or-commit>]
```

| 参数 | 约定 |
|---|---|
| `name` | 项目名和 CMake 目标名。默认在当前目录下创建同名目录 |
| `--output` | 指定项目根目录，允许不存在的目录或空目录 |
| `--libs-dir` | 相对项目根的依赖目录，默认 `libs`，也可用 `third_party` |
| `--repo` | 默认 `https://github.com/love-yuri/pixel-journey.git`，允许传本地 Git 仓库做离线验证 |
| `--ref` | 指定兼容的标签或提交。未传时优先使用发布包记录的配套版本，开发构建可跟随仓库默认分支 |

例如，下面的命令将 UI 源码放在 `radio/third_party/yuri-ui/`。

```sh
yuc new project radio --libs-dir third_party
```

默认项目结构如下。

```text
music_demo/
├── CMakeLists.txt
├── .gitignore
├── yuc.json                      # 入口、依赖路径和锁定的框架提交
├── tsconfig.json
├── libs/yuri-ui/                 # 框架源码与 metadata/yuri-ui.json
├── src/
│   ├── main.cpp                  # 创建窗口并挂载生成的根组件
│   ├── app.vue                   # 可以直接点击的计数器
│   └── generated/                # CMake 配置时生成的 C++ 模块
└── generated/types/              # 创建项目时即生成，供编辑器索引
    ├── yuri-ui.d.ts
    ├── components.d.ts
    ├── web-types.json
    └── app-player.d.ts           # 仅在项目登记 @app/player 时生成
```

`new project` 按下列顺序完成初始化。

1. 先校验目标名、目标目录和依赖路径，拒绝覆盖非空目录或把依赖写到项目外。
2. 通过 Git 克隆框架，检出指定版本并记录实际提交。用参数列表调用 Git，支持带空格的路径。
   检查所需 CMake 文件、元数据和支持的 IR 版本。下载失败或版本不兼容时报告原因，保留用户已有文件。
3. 根据同一依赖路径生成 CMake、入口、示例、类型配置及忽略规则。选择 `third_party` 后不能残留
   写死的 `libs/yuri-ui`。将依赖目录、实际提交和入口写入 `yuc.json`，供 `types`、`watch` 和重新检出时读取。
4. 调用与 `yuc types`、`yuc check` 相同的内部逻辑，首次打开 IDE 即可解析导入。
   成功后输出项目路径、框架版本、预览与构建命令。失败返回非零退出码并给出恢复步骤。

## 2. 组件语法与响应式数据

保留 `.vue` 供编辑器识别；纯布局组件可以省略 `<script setup lang="ts">`，存在脚本时由 C# 编译器按 Yuri UI 的语法子集解析。
动态数据源使用 `ref`，简单交互留在组件中，网络、存储、音频等业务逻辑由 C++23 Modules 提供。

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

初始显示“已点击 0 次”，重置按钮禁用。点击加一后，文本和重置按钮同步更新。
点击重置后，两处都恢复初始状态。第二个计数器实例的值始终独立。

### 2.1 ref 的读写语义

`const count = ref(0)` 固定的是绑定身份。脚本中读写 ref 必须显式访问 `.value`，写操作只允许出现在
事件或函数体中；模板按 Vue 习惯自动解包 ref，直接写 `{{ count }}` 和 `:enabled="count > 0"`。

| 源码 | 语义 | C++ 生成示意 |
|---|---|---|
| `const count = ref(0)` | 每个挂载实例独立存储 | `yuri::ui::Property<double> count_{0.0};` |
| `count.value++` | 对可写数值 ref 执行一次 `updateRef` | `count_.set(count_.get() + 1.0);` |
| `count.value--` | 同一操作，增量为 −1 | `count_.set(count_.get() - 1.0);` |
| `count.value = 0` | 通过 `setRef` 更新值 | `count_.set(0.0);` |
| `:enabled="count > 0"` | 生成依赖 count 的只读表达式 | `count_ > 0.0` |

在 C# 语义分析阶段解析作用域和类型；`count++`、`count = 0`、脚本中直接读取 `count` 等遗漏 `.value`
的写法会报 `REF_VALUE_REQUIRED`，并提示改为显式 `.value`。这样脚本与标准 TypeScript / Vue 语义一致，
无需给 [Property](../src/ui/core/property.cppm) 添加运算符。若以后为 C++ 调用者提供 `operator++`，
仍要复用属性通知路径，避免重复写入和重复通知。

- 自增减只支持独立语句：`count.value++` / `count.value--`；`const old = count.value++` 报错。
- 只读 props、只读原生状态、非数值 ref 的自增、给 ref 重新绑定另一个 ref 都要在编译期报错。
  局部参数遮蔽外层同名 ref 时按局部符号处理；函数中使用外层 ref 仍需写 `.value`。
- 动态绑定要求依赖 ref 或其派生值。静态属性直接折叠，事件处理函数和组件名无需包装成 ref。
  对象、数组通过整体赋值或 C++ 明确通知更新，暂不跟踪任意深层写入。
- 旧版 `--shorthand` 仅保留用于兼容 `void add() {}` 函数声明，不影响 ref 规则。

### 2.2 已有接口与示例

`yuri-ui` 导出 `ref`、`toRefs`。新增 API 必须登记类型、读写权限、原生调用和预览行为。
用[播放器示例](../test/fixtures/player_view.vue) 验证 `@app/player` 的只读状态和命令。
C++ 对外开放的模型由元数据描述，未登记的 C++ 符号不可直接调用。

先读 [examples/example.vue](../examples/example.vue)，再读 [examples/song_item.vue](../examples/song_item.vue)。
两个文件展示目标语法，并已通过 [examples/app.vue](../examples/app.vue) 接入 `yuri_demo` 演示工程：
`examples/main.cpp` 只负责创建窗口和挂载生成的 `create_app()`，构建时由 `yuri_add_views` 把
`app.vue`、`counter.vue`、`example.vue`、`song_item.vue` 编译成原生 C++ 模块，无需手工修改 C++ 界面代码。

- 父组件用 `ref` 保存歌曲列表、当前歌曲 ID 和播放状态。点击当前行切换暂停，再点另一行立即切换歌曲。
- 子组件用 `defineProps` 声明输入，`toRefs(props)` 从 `yuri-ui` 导入，生成保持连接的只读 ref。
  `defineEmits` 声明 `toggle-play` 和 `toggle-like`。父组件负责把事件与当前行的 ID 关联。
- 收藏示例使用 `songs.value = songs.value.map(...)` 返回新数组。脚本只需额外支持这个常见子集，
  即数组长度、按行映射、三元选择和已有记录的字段覆盖。避免保存行对象的临时引用。
  这个例子只有三行，大列表可以改用 C++ 数据源按 ID 更新并通知。
- 子组件内的 `<preview lang="json">` 提供独立预览的尺寸和 props，不参与父组件挂载或发布代码生成。

`yuc` 根据相对路径解析 `import SongItem from './song_item.vue'`，为每个文件生成独立模块。
同一个组件多次挂载只编译一次，各实例拥有各自的状态和订阅。循环导入需报告完整路径。

## 3. 迁移范围

以计数器和歌单示例为首批验收用例。扩展语法前先给出需要它的页面、对应的原生行为和测试样例。

| 范围 | 首批约定 | 后续按需增加 |
|---|---|---|
| 单文件组件 | 单根 `template`、可选 `script setup lang="ts"`、`style scoped`、可选 `preview` | 多个预览场景、具名插槽 |
| 节点 | `div`、`span`、`button`、`VBox`、`HBox`、`Label`、`Button`、局部导入组件 | 图片、滚动、菜单、现有 C++ 自定义控件 |
| 数据 | 插值、`:prop`、静态 class、`:class="{ current }"`、只读 props、`ref` 和 `toRefs` | `computed`、原生输入控件的 `v-model` |
| 分支与列表 | `v-if`、`v-else`、`v-show`、带稳定 `:key` 的 `v-for` | 显式 `LazyColumn` 与行插槽 |
| 事件 | `@click`、简单函数调用、`defineEmits` 声明的事件 | 双击、长按和带参数的原生信号 |
| 样式 | 单类选择器、间距、尺寸、横纵排列、对齐、圆角、字号和颜色 | 悬停、主题变量、响应式断点、过渡 |

不承诺兼容浏览器 DOM、任意 JavaScript、完整 CSS 级联、Vue Router、Pinia 或 Web 组件库。
未支持的属性、事件、指令和样式应报告文件、行列、原因和可替代的写法，不能静默丢弃。

### 3.1 映射到现有框架

| 输入 | 生成目标 |
|---|---|
| `div` / `flex flex-col` / `flex` | 默认按列排列，显式 flex 按行，flex-col 按列，使用 [VBox / HBox](dsl/box.md) |
| 带背景和圆角的容器 | 通过 [Border](dsl/border.md) 包裹布局，容器的外部约束和 flex 只应用一次 |
| `span`、`Label`、按钮文本 | [Label](dsl/label.md) 和 [Button](dsl/button.md) 的文本绑定，插值组合为字符串表达式 |
| `v-if` / `v-else` | `When(...).then(...).otherwise(...)`，离开时销毁分支 |
| `v-show` | 保留实例，隐藏时折叠并退出布局与命中测试 |
| `v-for` | `ForEach` 与主键，虚拟化单独使用 `LazyColumn`，缺少或重复主键要报错 |
| `:enabled` / `@click` | 属性绑定与 `on_click`，其他控件按元数据连接 setter 和信号 |

### 3.2 CSS 和 Tailwind CSS 4

在 C# 中移植现有工具类解析规则和 scoped CSS 子集。以元数据中的间距、根字号和控件样式为依据，
从模板提取静态类和动态对象中可枚举的类名，直接产出样式 IR。禁止运行 Tailwind CLI、PostCSS
或依赖 npm 的样式构建步骤。动态拼接且无法静态枚举的类名应提示改用明确的候选类。

1. 合并顺序约定为控件主题默认值、Tailwind 工具类、当前组件的 scoped 规则、显式控件属性。
   同层按工具类规则优先级或 scoped 源码顺序处理。class 字符串顺序不决定优先级。
2. `scoped` 规则只匹配本组件拥有的节点。动态类变化后重新计算受影响的属性，取消 class 时恢复下层值。
   尺寸变化请求布局，纯颜色变化只请求重绘。

首批工具类至少覆盖示例中的 `flex`、`flex-col`、`flex-1`、`items-center`、`gap-*`、
`p-*`、`w-*` 和 `rounded-xl`。其中 `flex-1` 按盒布局剩余空间分配，尚不承诺所有 CSS Flexbox 行为。
只诊断实际使用的工具类和作者编写的规则，避免因未使用的 Tailwind 主题定义阻断构建。

## 4. 根目录新增 C# 编译器

仓库根目录的 `yuc` 当前是 Unix 启动脚本，与计划中的 `yuc/` 目录同名。
迁移的第一步是把旧启动脚本移到旧工具目录，保留可用的旧入口供行为对照。
切换完成后移除旧 Node 包装脚本和 `yuc.cmd`，把发布二进制放入独立的 `bin/` 或发行目录。

建议先用单一 C# 工程，按职责分目录。

```text
yuc/
├── Yuc.csproj                  # net11.0，AssemblyName=yuc，PublishAot=true
├── Program.cs                  # CLI 分发、诊断、退出码
├── Projects/                   # new project、模板、Git、配置
├── Parsing/                    # SFC、模板、脚本、表达式、样式
├── Semantics/                  # 作用域、ref、模型和类型检查
├── IR/                         # 与预览器兼容的版本化数据结构
├── CodeGen/                    # C++ 模块、依赖清单、IDE 声明
└── Preview/                    # 文件监听、本地通信、诊断
```

只有开发编译器才需要 .NET 11 SDK 和 Native AOT 的平台链接工具。以下命令为迁移后的构建入口。

```sh
dotnet build yuc/Yuc.csproj
dotnet run --project yuc/Yuc.csproj -- check examples/app.vue
dotnet publish yuc/Yuc.csproj -c Release -r win-x64 -o artifacts/win-x64
```

按宿主平台分别发布。Linux x64 在 Linux 环境发布 `linux-x64`，Android 交叉编译使用宿主机工具。
使用 `System.Text.Json` 源生成或显式读写 JSON，确保裁剪后的可执行文件能读写元数据和 IR。
发布产物也要跑验收用例，不能只测试 `dotnet run`。

### 4.1 编译链

```text
.vue → C# 分块与词法分析 → 模板、脚本、样式语法树
                                      ↓
C++ API 元数据 → 符号解析、类型检查、ref 归一化、样式计算
       ↓                              ↓
编辑器声明                      UI IR (formatVersion 1)
                                  ├── C++23 模块 → yuri_lib
                                  └── JSON → yuri-ui-preview
```

1. 在 C# 里实现所需的解析子集。保留源文件偏移和行列，正确处理字符串、注释、嵌套表达式和组件导入。
   不执行用户脚本，不调用 Node、TypeScript Compiler API、Vue 编译器，也不嵌入 JS 引擎。
2. 建立组件作用域，校验导入、ref、props、事件、函数和分支。覆盖歌单使用的数组、对象、
   箭头函数与对象展开。循环导入报告完整路径，类型错误定位到原始 `.vue`。
3. 保留原生运行期 [yuri.ui.views](../src/ui/views/views.cppm) 和 [C++ DSL](dsl/README.md)。
   每个组件生成独立模块、实例状态、事件和挂载入口。多源绑定去重订阅，控件销毁断开连接。
   C++ 代码生成必须转义字符串和校验标识符，不能直接把脚本文本拼进 C++。
4. 复用 [原生预览器](../preview/preview.cppm) 的 IR 格式和操作名称。保持 C++ 类名、模块名、
   主键和属性通知行为稳定，输出内容未变化时不重写文件。

### 4.2 保留旧命令的接口

| 命令 | 输出或行为 |
|---|---|
| `yuc check <file.vue...>` | 递归校验组件与预览数据，错误返回非零并包含文件、行列、原因和修正建议 |
| `yuc types --out generated/types` | 从元数据再生 IDE 声明和 Web Types，无需安装 npm 包 |
| `yuc plan <file.vue...> --root <dir> --out <dir>` | stdout 输出 CMake 需要的纯 JSON，含模块路径、输出和传递依赖，诊断写 stderr |
| `yuc build <file.vue...> --out <dir>` | 生成 `.cppm` 和 `manifest.json`，保留 `--root`、`--single` 和 `--depfile` |
| `yuc ir <file.vue> --out <file.json>` | 输出版本化 UI IR |
| `yuc watch <file.vue> --preview [--port <n>]` | 启动或连接预览器，监听入口和依赖，传输更新与诊断 |

各命令保持现有 `--metadata` 路径覆盖能力。新项目默认读取克隆目录的
[metadata/yuri-ui.json](../metadata/yuri-ui.json)，合并应用登记的模型和命令，避免修改框架源文件。

## 5. CMake 与子项目

迁移 [yuri-ui-views.cmake](../cmake/yuri-ui-views.cmake) 时保留 `yuri_add_views` 的调用面。
新建项目的关键配置如下，路径按实际的 `--libs-dir` 生成。

```cmake
cmake_minimum_required(VERSION 4.0)

# 禁用import std的dev提示
if(COMMAND cmake_diagnostic)
  cmake_diagnostic(SET CMD_EXPERIMENTAL IGNORE)
endif()

set(YURI_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/yuri-ui")

include("${YURI_SOURCE_DIR}/cmake/toolchain.cmake")
include("${YURI_SOURCE_DIR}/cmake/cxx_modules.cmake")
include("${YURI_SOURCE_DIR}/cmake/yuri-ui-views.cmake")

project(music_demo LANGUAGES CXX)

add_subdirectory("${YURI_SOURCE_DIR}" yuri-ui EXCLUDE_FROM_ALL)

add_executable(music_demo src/main.cpp)
target_link_libraries(music_demo PRIVATE yuri_lib)

yuri_add_views(music_demo
  FILES src/app.vue
  ROOT "${CMAKE_CURRENT_SOURCE_DIR}/src"
  METADATA "${YURI_SOURCE_DIR}/metadata/yuri-ui.json"
)
```

默认输出目录为 `<ROOT>/generated`，因此上面会生成到 `src/generated/`，并直接作为应用的
C++23 模块源码参与编译。需要调整时再显式传入 `OUTPUT_DIRECTORY`。

`yuri_add_views` 不会由框架根 `CMakeLists.txt` 自动提供，使用它的应用需要像上例一样先显式
`include("${YURI_SOURCE_DIR}/cmake/yuri-ui-views.cmake")`。

- 按函数参数 `YUC`、缓存变量 `YUC_EXECUTABLE`、PATH 的顺序查找宿主机工具。
  删除 Node 回退和 `*.ts` 文件依赖。仅在调用 `yuri_add_views` 时要求 `yuc`。
- 通过 `CMAKE_CURRENT_FUNCTION_LIST_DIR` 定位框架默认元数据，避免将宿主应用的
  `CMAKE_SOURCE_DIR` 当成框架根目录。框架作为子目录时默认关闭自身示例和测试，
  `EXCLUDE_FROM_ALL` 单独使用仍会执行配置。
- 配置时调用 `yuc build`，按生成清单把 `<ROOT>/generated` 下的模块加入
  `FILE_SET TYPE CXX_MODULES`。构建时跟踪编译器、元数据和传递导入，清单变化时触发重配置。
  `cmake --build build --target music_demo_watch` 可持续更新生成源码。

## 6. 自动生成 IDE 配置

`tsconfig.json` 和 `.d.ts` 只用于编辑器。即使删除它们，`check`、`build`、`ir` 和 `watch`
也必须可用。`new project` 自动生成如下配置。后续 `types` 刷新声明，保留用户编辑过的项目配置，
缺失时可重新生成，发现路径不匹配时提示差异。

```json
{
  "compilerOptions": {
    "target": "ESNext",
    "module": "ESNext",
    "moduleResolution": "Bundler",
    "strict": true,
    "noEmit": true,
    "paths": {
      "yuri-ui": ["./generated/types/yuri-ui.d.ts"],
      "@app/*": ["./generated/types/app-*"]
    }
  },
  "include": ["src/**/*.vue", "generated/types/**/*.d.ts"]
}
```

框架仓库自身还需覆盖 `examples/**/*.vue` 和 `test/fixtures/**/*.vue`。
上面的别名把 `@app/player` 映射到 `app-player.d.ts`，把 `@app/models` 映射到
`app-models.d.ts`。路径、模块名与生成文件要由同一份登记信息决定。

```ts
// generated/types/yuri-ui.d.ts
export interface Ref<T> { value: T }
export interface ReadonlyRef<T> { readonly value: T }
export declare function ref<T>(value: T): Ref<T>;
export declare function ref<T>(): Ref<T | undefined>;
export declare function toRefs<T extends object>(
  props: T
): { [K in keyof T]: ReadonlyRef<T[K]> };
```

- 独立生成 SDK、组件和 C++ 模型声明。禁止在声明中依赖未安装的 `vue` 包，
  移除 `"types": ["vue"]`、`import type ... from 'vue'` 和 `vue-tsc` 验收步骤。
  C++ 导出字段、只读状态、命令签名与事件参数均来自编译器使用的元数据。
- `components.d.ts` 描述原生组件的 props 与事件。针对支持 Vue 的编辑器，可额外生成自包含的
  `GlobalComponents` 声明和 [Web Types](https://plugins.jetbrains.com/docs/intellij/polysymbols-web-types.html)。
  若需要 JetBrains 自动发现，可生成只含名称、`private` 和 `web-types` 路径的 `package.json`，
  不添加脚本、依赖或安装步骤。
- **CLion 的边界**　脚本统一使用 `count.value++` / `count.value = 0`，符合标准 TypeScript 语义，
  声明文件可以直接提供类型提示；模板自动解包保持 Vue 写法。完整模板类型检查、工具类提示和原生跳转
  需单独验证，后期 Kotlin 插件可提供虚拟文档、源码位置映射和 `yuc check` 诊断。无需为此把 TS 工具链
  带回构建流程。

## 7. 原生预览与热更新

保留 `yuri-ui-preview` 及现有本地 TCP 协议。默认连接 `127.0.0.1:37921`，按行发送 JSON。
首次使用 `ir`，后续使用 `update` 合并变化和移除的组件块，失败时发送 `diagnostics`。
通过构建序号丢弃过时更新。预览只解释校验过的操作，业务命令使用模拟实现。

```sh
yuc ir examples/app.vue --out build/app.ir.json
yuri-ui-preview --ir build/app.ir.json --snapshot build/app.png
yuc watch examples/app.vue --preview
```

- **首次打开**时校验版本、组件工厂、props 和预览数据，构建控件树并显示。孤立预览子组件时，
  从 `<preview lang="json">` 读取数据，未连接的事件显示在事件日志中。
- **编辑样式**时更新受影响的样式，保留当前播放行和收藏状态。编辑结构时先按组件路径、
  实例主键、ref 名称和类型匹配状态，不兼容的部分使用初值。先断开旧订阅再挂载，避免点击触发两次。
- **编译失败**时保留上一次可用界面，显示文件、行号与错误。丢弃迟到的旧版本更新。
- **编辑原生 C++** 时，新增或修改的组件工厂和原生行为需要重新编译相关目标。
  缺少预览工厂时显示带组件名的占位提示，不能调用真实业务服务。

## 8. 迁移顺序与验收清单

| 顺序 | 完成标准 |
|---|---|
| 1. 保存行为基线 | 固化现有示例的 IR、模块名、依赖清单和诊断样例。旧编译器仅作迁移参考，最终测试不调用它 |
| 2. 移植编译器 | 在根目录 `yuc/` 构建 .NET 11 工程。移植原编译器测试到 .NET，覆盖模板、样式、导入环、错误定位、类型和增量生成 |
| 3. 验证显式 .value | `count.value++`、`count.value = 0` 生成正确 IR 与 C++；`count++`、`count = 0` 和脚本中直接读取 ref 报 `REF_VALUE_REQUIRED`。验证两个实例独立、每次点击只更新一次、参数遮蔽、只读写入和非数值错误 |
| 4. 验证原生链路 | 构建 `yuri_demo`、`vue_test`、`yuri-ui-preview`。运行 [C++ 集成测试](../test/vue_test.cppm)，检查歌单切换、收藏、播放器绑定、预览快照和热更新失败恢复 |
| 5. 验证脚手架 | 分别用默认 `libs` 和 `--libs-dir third_party` 新建项目，覆盖本地仓库、带空格路径、无效版本和非空目录。首轮配置、编译、点击和重新生成类型均成功 |
| 6. 切断旧依赖 | 用发布出的 Native AOT 工具，在无 Node、npm、TypeScript、.NET SDK 的应用构建环境中重复新建、检查、预览和编译。确认纯 C++ 目标也能独立构建 |

迁移通过后撤下旧 `tools/yuc` 的 TS 源码、JS 发行物、启动脚本、npm 构建配置和锁文件，
同步更新示例说明与 CI。保留 `.vue`、用于编辑器的配置和声明、元数据、原生预览器及 C++ 测试。
