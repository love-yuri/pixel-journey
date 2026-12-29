# Vue 中的 TypeScript 语法

`<script setup lang="ts">` 可选，纯静态布局组件可以省略；存在时使用 TypeScript AST 解析和校验，只支持一个明确的脚本子集。所有校验都按符号来源
判断：声明来自 `ref`、`defineProps`、`defineEmits`、`toRefs` 还是普通变量，不只看变量名。

## 1. 导入

### 1.1 `yuri-ui` SDK

```ts
import { ref, toRefs } from 'yuri-ui';
```

- 只支持命名导入；默认导入、命名空间导入或导入未登记 API 会报错。
- 首版导出：`ref`、`toRefs`。
- 未知 API 会提示可用列表，例如 `import { computed } from 'yuri-ui'` 报：
  `未知的 yuri-ui API "computed"`，提示只支持 `ref`、`toRefs`。

### 1.2 局部组件

```ts
import SongItem from './song_item.vue';
```

- 只支持默认导入相对路径的 `.vue` 文件。
- 文件不存在、扩展名不是 `.vue`、导入非 `.vue` 文件、命名导入/混合导入都会报错。
- 循环导入会报告包含完整路径的导入链。
- 组件名按导入绑定名匹配模板标签，大小写敏感。

### 1.3 业务模块（元数据登记）

```ts
import { playing, setVolume, toggle } from '@app/player';
```

- 只接受元数据 `modules` 中登记的模块和导出；未知模块/导出报错并列出可用导出。
- 框架元数据不内置业务模块；应用可在项目根目录的 `metadata/yuri-ui.json`（或 `yuc.json` 的
  `metadata` 字段指定的文件）中登记自己的模块与导出。下面以应用登记的 `@app/player` 为例。
- `kind: state` 导出生成只读（或按元数据 `writable`)状态 ref，脚本中通过 `playing.value` 读取，
  模板中自动解包为 `playing`；只读状态不可赋值或自增减。
- `kind: command` 导出生成命令函数，参数个数和类型由元数据校验；代码生成直接调用对应 C++ 模块的函数，
  预览器按元数据 `preview` 动作模拟。

## 2. 顶层声明

`<script setup>` 顶层只允许导入、变量声明、`defineProps`、`defineEmits`、`toRefs` 解构和命名函数声明。
其他顶层语句（`if`、`for`、裸表达式、`class`/`interface`/`type` 别名等）报错。

### 2.1 `ref`

```ts
const count = ref(0);
const title = ref('标题');
const songs = ref([
  { id: 1, title: '春日来信', liked: false },
]);
```

| 规则 | 说明 |
|---|---|
| 必须 `const` | `let count = ref(0)` 报“ref 声明必须使用 const”，**禁止替换整个 ref** |
| 初值 | 字面量、对象字面量、数组字面量（可递归嵌套）；复杂表达式报错 |
| 显式类型 | 支持 `ref<number>(0)` 等泛型类型参数；不传参数时初值为 `null`（不建议） |
| 读取 | 脚本中必须使用 `count.value`、`title.value`；模板中自动解包为 `count`、`title` |
| 写入 | 脚本中必须使用 `count.value = 0`、`count.value++`、`count.value--`、`count.value += 2` 等显式写法 |
| 类型推断 | 数字统一为 `number`（生成 C++ `double`）、字符串 `string`、布尔 `boolean`、数组 `T[]`、对象结构体 `{...}` |
| 响应式 | 每个 `ref` 创建独立 `Property<T>`，只触发依赖它的绑定；标量整体赋值，数组/对象用整体替换或 C++ 更新 |

`const count = ref(0)` 固定的是绑定身份，脚本中读写 ref 的内容必须显式访问 `.value`；写操作只允许出现在事件或函数体中。
模板按 Vue 习惯自动解包 ref，因此模板中直接写 `{{ count }}` 和 `:enabled="count > 0"`。

- 自增减只支持独立语句：`count.value++` / `count.value--`；`const old = count.value++` 报错。
- 只读 props、只读原生状态、非数值 ref 的自增、给 ref 重新绑定另一个 ref（如 `count.value = ref(1)`）
  都会在编译期报错；脚本中遗漏 `.value` 会报 `REF_VALUE_REQUIRED`。
- 局部参数遮蔽外层同名 ref 时按局部符号处理；函数中使用外层 ref 仍需写 `.value`。

`ref()` 与 DSL 的 `ref(widget_ptr)` 控件引用相互独立：

- `ref(0)` 是组件状态，模板自动解包；
- C++ DSL 的 `.ref(widget_ptr)` 是控件指针回写，不出现在 `.vue` 脚本中。

### 2.2 普通变量

```ts
let count = 0; // 错误：普通变量不能作为响应式数据源
const count = 0; // 在模板中使用同样会报错，建议 const count = ref(0)
```

- `let` / `var` 在顶层直接报错（`SCRIPT_ERROR`），错误位置指向声明，并建议 `const count = ref(初始值)`。
- `const` 普通变量在脚本中可作为常量，但模板/绑定读取到它时会报 `NON_REACTIVE_VARIABLE` 并指出声明行。
- 所有可变化的数据源必须是 `ref`；静态字符串/数字应直接写在模板或 class 中。

### 2.3 `defineProps`

```ts
const props = defineProps<{
  title: string;
  artist: string;
  liked: boolean;
  current?: boolean;
}>();
```

- 顶层 `const` 接收；只能调用一次；必须是内联对象类型字面量（不支持外部 `interface` / `type` 别名）。
- 支持的字段类型：`number`、`string`、`boolean`、数组 `T[]`、内联对象类型 `{ field: T }`。
- `?` 表示可选（`required: false`）；父组件未传时取类型默认值。
- props 对象不能直接插值；脚本中用 `props.title` 读取，模板中可用 `props.title`、直接写 `title`，
  或通过 `toRefs(props)` 解构为本地只读 ref 别名。
- 所有 props 字段只读，不能赋值、自增减或传给可写位置。
- 父组件传入的 props 表达式保持响应式连接；父状态变化会自动刷新子组件绑定。

### 2.4 `toRefs`

```ts
const { title, liked: isLiked } = toRefs(props);
```

- 只支持 `const { ... } = toRefs(props)`；左侧必须是对应 `defineProps` 返回对象。
- 支持重命名；解构项必须是已声明的 prop 名；不支持剩余语法和嵌套解构。
- 本地名按只读 ref 使用：脚本中读取 `title.value`，模板中自动解包为 `title`；写入报只读错误。

### 2.5 `defineEmits`

```ts
const emit = defineEmits<{
  'toggle-play': [];
  'toggle-like': [];
}>();
```

- 顶层 `const` 接收；只能调用一次；类型参数是对象类型字面量，成员为 `'事件名': [参数类型]`。
- 事件名支持字符串字面量或标识符；参数槽支持类型元组（首版以空元组 `[]` 为主）。
- 调用：`emit('toggle-play')`；事件未声明、参数个数/类型不符会报错。
- `emit` 只在脚本函数和模板事件中作为调用使用；不能作为值传递或插值。

### 2.6 函数声明

```ts
function add(): void {
  count.value++;
}

function toggleLike(id: number): void {
  if (currentId.value === id) {
    playing.value = !playing.value;
    return;
  }
  currentId.value = id;
  playing.value = true;
}

function louder(): void {
  if (volume.value < 100) {
    volume.value = volume.value + 5;
    setVolume(volume.value / 100);
  }
}
```

| 规则 | 说明 |
|---|---|
| 形式 | 只支持命名 `function name(...) : T { ... }`；匿名函数、函数表达式、箭头函数声明报错。旧版 `void name(...) { ... }` 仅在 `--shorthand` 下兼容 |
| 参数 | 简单标识符，必须有显式类型注解（`number`、`string`、`boolean`、数组、对象）；不支持默认值/剩余参数 |
| 返回类型 | 支持 `void`、`number`、`string`、`boolean`、数组和对象；省略时视为 `void` |
| 递归 | 不支持；函数体分析时函数尚未登记，自调用会报未知函数 |
| 异步 | `async` 函数直接报错；`await`/`yield` 不支持 |
| 泛型 | 不支持 |
| 调用 | 可以调用已声明的本组件函数、元数据命令函数、`emit(...)`；参数数量和类型检查 |

函数中读写 ref 必须显式使用 `.value`；不能给 ref 重新绑定另一个 ref。函数在 UI 线程执行，事件回调
通过 C++ 生成的方法调用，生命周期由生成组件实例管理。

## 3. 函数体语句

只支持以下语句（支持嵌套块）：

| 语句 | 说明 |
|---|---|
| `const name = expr;` | 局部常量；可写类型注解并检查赋值兼容；`let`/`var` 报错 |
| `ref.value = expr;` | 给可写 ref 赋值；支持 `+=`、`-=`、`*=`、`/=`、`%=`（数值）及字符串 `+=` |
| `ref.value++` / `ref.value--` | 可写数值 ref 自增/自减；前缀写法同样支持 |
| `if (test) { ... } else { ... }` | 条件必须是 `boolean` 类型；支持 `else if` 链 |
| `return;` / `return expr;` | 返回类型为 `void` 时不能返回值；非 `void` 必须返回匹配类型（不强制所有路径都有 return） |
| `exprStmt` | 只允许函数/命令/`emit` 调用；未使用的算术或成员访问表达式报错 |

写操作限制：

- 不能替换整个 ref：`count.value = ref(1)` 或把另一个 ref 当作值写入会报错；写入值用 `count.value = 1`。
- 脚本中所有 ref 读写都必须带 `.value`；遗漏 `.value` 报 `REF_VALUE_REQUIRED`。
- 只读 props 不能赋值/自增减；元数据只读状态不能赋值。
- 不能修改对象字段：`song.liked = true` 报错；请整体替换（`songs.value = songs.value.map(...)`）或放到 C++ 模块。
- 不能使用 `for`、`while`、`do`、`switch`、`try/catch`、`throw`、`async/await`、`new`、`delete`、
  解构赋值、顶层裸表达式。
- 函数内局部常量只支持简单 `const name = expr`，不支持对象/数组解构声明。

## 4. 表达式

### 4.1 表达式类型

| 表达式 | 支持情况 |
|---|---|
| 数字/字符串/布尔/`null` 字面量 | 支持 |
| 数组字面量 | 支持；元素类型必须一致，空数组类型可显式标注；不支持数组展开 |
| 对象字面量 | 支持字段赋值、简写属性和单个对象展开 `{ ...song, liked: !song.liked }`；不支持方法/getter |
| 成员访问 `a.b` | 支持；对象字段、数组/字符串 `.length` |
| 下标 `a[i]` | 支持数组/字符串下标，下标必须是 `number` |
| 一元运算 | `!`（布尔）、`-`/`+`（数字） |
| 二元运算 | `+ - * / %`（数字；`+` 支持字符串拼接）、`== != === !==`（等价映射到 C++ `==`/`!=`）、`< <= > >=`（数字） |
| 逻辑运算 | `&&`、`||`（两侧必须是 `boolean`，模板/表达式中保留短路语义） |
| 三元表达式 | `test ? a : b`；`test` 必须为布尔，两支类型必须一致（或 `any`） |
| 数组 `.map` | 只支持 `array.map(item => expr)`（单参数箭头、表达式体），用于生成新数组；其他方法报错 |
| 函数调用 | 只允许调用本组件函数、`emit('事件名', ...)`、元数据命令；模板插值/绑定表达式禁止调用 |
| 模板字符串 | 不支持；模板插值直接写在 `<template>` 的 `{{ }}` 中 |
| `new` / `await` / `yield` / 正则 / 可选链 | 不支持 |

### 4.2 语法细节

- **脚本上下文**：
  - `count.value` 读取 ref；
  - `props.title` 或 `toRefs` 别名 `title.value` 读取 prop；
  - 元数据状态 `playing.value`；
  - 函数参数/局部常量直接使用名字。
- **模板上下文**：
  - ref 自动解包：`count`、`playing`；
  - `toRefs` 别名自动解包：`title`；也可直接使用 prop 名或 `props.title`；
  - `v-for` 行变量直接使用字段：`song.title`；
  - 不能调用函数（事件处理器除外），不能赋值/自增减。
- **对象展开**：
  ```ts
  songs.value = songs.value.map(song =>
    song.id === id ? { ...song, liked: !song.liked } : song
  );
  ```
  支持对象展开一个来源对象（例如行变量），覆盖指定字段；结果字段类型与来源对象一致时复用同一个
  C++ 结构体。不支持多个展开、数组展开。
- **模板自动解包**：脚本中必须显式使用 `.value`，模板中 ref 自动解包为值；
  对象字段 `.length` 在数组和字符串上都可用，类型为 `number`。
- **算术类型**：数字统一为 `number`（C++ `double`）；字符串只支持字符串 + 字符串，不支持数字 + 字符串。
- **比较类型**：`< <= > >=` 要求两侧为 `number`；`==`/`===` 检查两侧类型可比较；不比较对象/数组的引用相等。

## 5. 显式 .value 与兼容模式

### 5.1 脚本必须显式使用 `.value`

脚本中读写 ref 必须写 `.value`，不接受 `count++`、`count = 0` 这类简写：

```ts
import { ref } from 'yuri-ui';

const count = ref(0);

function add(): void {
  count.value++;
}

function reset(): void {
  count.value = 0;
}
```

- `count++`、`count = 0`、`const next = count + 1` 等都会报 `REF_VALUE_REQUIRED`，提示改为 `.value` 写法。
- `count.value++`、`count.value--`、`count.value = expr`、复合赋值与显式读取均支持。
- 模板保持 Vue 自动解包：`{{ count }}`、`:enabled="count > 0"` 无需写 `.value`。
- 不允许把另一个 ref 或 `ref(...)` 赋给已有 ref；只读 props、只读原生状态、非数值 ref 的自增都会报错。
- 参数遮蔽外层 ref 时按局部符号处理；函数中使用外层 ref 仍需写 `.value`。

### 5.2 旧版 `--shorthand`（兼容 `void` 函数声明）

CLI 的 `--shorthand` 与 CMake 的 `SHORTHAND` 仅用于兼容旧组件的 `void` 函数声明写法：

```ts
const count = ref(0);

void add() {
  count.value++;
}

void reset() {
  count.value = 0;
}
```

- 只识别顶层 `void name(...) { ... }` 函数声明，等价于 `function name(...): void { ... }`。
- 默认（不启用 `--shorthand`）使用 `void` 声明会报 `TypeScript 语法错误`；新组件请写 `function name(): void`。
- `--shorthand` 不影响 ref 规则，脚本中的 ref 始终需要显式 `.value`。

## 6. 类型检查规则

类型系统覆盖 `number`、`string`、`boolean`、`void`、`null`、`array`、`object`、`ref`、`function`、`any`。

- **赋值/传参**：
  - `number`、`string`、`boolean` 严格匹配；`any` 兼容所有类型。
  - 数组要求元素类型可赋值；对象要求目标字段都存在且字段类型可赋值（结构化检查）。
  - `boolean` 条件严格要求布尔表达式，不允许用数字/字符串当条件。
- **属性**：`:height` 等数字属性要求 `number`；`:enabled`/`:visible` 要求 `boolean`；
  `role`/`variant` 等枚举要求对应字面量取值；`color` 静态值必须能解析为颜色。
- **props**：父组件传入的表达式按子组件 `defineProps` 声明类型检查；缺少必填 prop 报 `MISSING_PROP`。
- **函数调用**：参数数量必须一致，每个参数按形参类型检查；返回值按声明类型使用。
- **`emit`**：事件必须声明；参数数量/类型按声明元组检查。
- **`ref` 初值**：支持字面量、数组、对象；不支持的初值表达式（如函数调用）报错。
- **失败信息**：包含 `文件:行:列`、错误码、需要类型与实际类型、建议；例如：
  ```text
  examples/bad.vue:11:24: error [TYPE_MISMATCH]: 属性 :enabled 的类型不匹配：需要 boolean，实际为 string
    提示：检查 ref 初值或 props 类型
  ```

## 7. 错误码速查

| 错误码 | 触发 |
|---|---|
| `SCRIPT_ERROR` | 顶层语句不支持、声明错误、函数/参数问题、类型/参数数量错误 |
| `UNSUPPORTED_EXPRESSION` | 不支持的表达式种类（模板字符串、箭头函数声明、赋值表达式等） |
| `UNSUPPORTED_CALL` | 未知函数、不支持的方法、调用非函数 |
| `SCRIPT_ERROR`（消息：未知的 yuri-ui API） | 未登记的 SDK 导出 |
| `NON_REACTIVE_VARIABLE` | 模板使用普通变量而非 ref/props |
| `TYPE_MISMATCH` | 赋值、传参、属性绑定类型不匹配 |
| `REF_VALUE_REQUIRED` | 脚本中读取或写入 ref 时遗漏 `.value` |
| `IMPORT_CYCLE` | 组件循环导入 |
| `COMPONENT_NOT_FOUND` | 局部组件文件不存在 |
| `FILE_NOT_FOUND` | 顶层入口文件不存在 |
| `SFC_PARSE_ERROR` | `.vue` 单文件组件语法错误 |

## 8. 不支持项总结

- 任意 JavaScript 运行时、DOM API、浏览器全局对象、`console`、`Math`、`Date`、`JSON` 等。
- 任意 npm 依赖、`import()` 动态导入、同步/异步任意模块。
- 递归函数、闭包工厂、箭头函数声明（仅 `.map` 表达式回调支持箭头）。
- class/interface/type 别名、枚举、命名空间、装饰器。
- 模板字符串、可选链、解构、展开数组、函数默认参数/剩余参数、`try/catch`、循环。
- 任意对象深层字段写入；对象/数组按整体替换或 C++ 端显式通知。
- 需要复杂业务逻辑时使用 C++23 Modules，通过元数据登记模块导出供 `.vue` 调用。
