# 支持的 Vue 语法

本文记录 `yuc` 支持的单文件组件结构、模板标签、指令、属性、事件、props/emits、预览数据和局部组件规则。
脚本和表达式内部的语言子集见 [TypeScript 语法支持](typescript.md)，样式见 [CSS 语法支持](css.md) 与
[Tailwind 语法支持](tailwind.md)。

## 1. 单文件组件结构

一个 `.vue` 文件由以下块组成：

```vue
<script setup lang="ts">
import { ref } from 'yuri-ui';
const count = ref(0);
</script>

<template>
  <VBox class="gap-3 p-4">
    <Label>已点击 {{ count }} 次</Label>
  </VBox>
</template>

<style scoped>
.total {
  color: #e85579;
}
</style>

<preview lang="json">
{
  "width": 560,
  "height": 88,
  "props": {}
}
</preview>
```

| 块 | 要求 |
|---|---|
| `<script setup lang="ts">` | 可选，纯布局组件可以省略；存在时最多一个，且必须写 `lang="ts"`；不支持普通 `<script>` 块 |
| `<template>` | 必须存在且只有一个根元素；不能是纯文本或连续多个根元素 |
| `<style scoped>` | 可选，可以多个；每个块都必须写 `scoped`，只支持普通 CSS |
| `<preview lang="json">` | 可选，最多一个；JSON 对象，提供独立预览尺寸和 props；不参与父组件挂载和 AOT 生成 |

纯静态布局组件可以省略 `<script setup lang="ts">`，也可以保留空块；各块的出现顺序不限。
不支持 `<template>` 之外的渲染块、具名插槽、多个 `<template>` 根、模板中的 `<component>` / 动态组件等。

## 2. 模板标签

### 2.1 HTML 风格标签

| 标签 | 角色 | 映射 |
|---|---|---|
| `div` | 容器 | 默认纵向盒布局（`VBox`）；含 `flex` 时横向，`flex-col` 纵向；有背景/圆角或动态内边距时外层用 `Border` 包裹布局 |
| `span` | 文本 | `Label` |
| `h1`–`h6` | 标题文本 | `Label`，默认角色依次为 `Heading1`–`Heading6`（各级字号递增，使用粗体字体）；可用 `role` 显式覆盖 |
| `button` | 按钮 | `Button`，只接受文本或插值，支持 `@click` |

`div` 只接受元素子节点；非空白文本或插值必须放进 `span` / `Label` / `button` / `Button`。
`span` / `Label` / `button` / `Button` 只接受文本和 `{{ }}` 插值，不能包含元素子节点。

### 2.2 原生组件标签

| 标签 | 控件 | 属性 | 事件 |
|---|---|---|---|
| `VBox` | 纵向盒布局 `Widget` + `VBoxLayout` | `spacing`、`padding` + 通用属性 | 无 |
| `HBox` | 横向盒布局 `Widget` + `HBoxLayout` | `spacing`、`padding` + 通用属性 | 无 |
| `Label` | `Label` 文本控件 | `text`、`color`、`size`、`role` + 通用属性 | 无 |
| `Button` | `Button` 按钮控件 | `text`、`variant`、`enabled` + 通用属性 | `@click` |

- `VBox` / `HBox` 默认 `spacing`（间距）为 0，`padding` 为 0。
- `Label` 的 `role` 取值：`Display`、`Title`、`Body`、`Caption`（默认 `Body`）。
- `Button` 的 `variant` 取值：`Default`、`Primary`、`Ghost`（默认 `Default`）；`variant` 只能写静态值，动态绑定报错。
- 原生组件标签大小写敏感；`button` 与 `Button` 等价映射到按钮控件，`span` 与 `Label` 等价映射到文本控件。

### 2.3 通用属性

以下属性适用于全部原生标签、HTML 映射标签以及根容器：

| 属性 | 类型 | 说明 |
|---|---|---|
| `width`、`height` | number | 期望宽高（逻辑像素） |
| `min-width`、`max-width`、`min-height`、`max-height` | number | 尺寸约束 |
| `flex` | number | 弹性伸缩权重（0 不参与伸缩；默认 0，等价于 CSS `flex-grow: 0`） |
| `enabled` | boolean | 是否允许子树参与命中；Button 会切换禁用样式 |
| `visible` | boolean | 是否显示（隐藏后退出布局与命中测试） |

属性写法：

- 静态：`width="120"`、`enabled="false"`、`role="Title"`、`color="#e85579"`、`padding="12"`。
- 动态：`:width="count"`、`:enabled="count > 0"`、`:visible="show"`。
- `:height="68"` 这类字面量表达式会在编译期折叠为静态值，不创建订阅。
- 未知属性、未知事件、静态值类型不符、动态表达式类型不符都会给出源码位置诊断。
- 静态 `style="..."` 不支持，必须使用 class 与 scoped CSS。
- 动态 `:color` 不支持，请用 class 或 `:class`；`color="..."` 静态值支持颜色格式。
- `Button` 的 `variant` 不支持动态绑定。

### 2.4 局部导入组件

```ts
import SongItem from './song_item.vue';
```

```vue
<SongItem
  v-for="song in songs"
  :key="song.id"
  :title="song.title"
  :artist="song.artist"
  :liked="song.liked"
  @toggle-like="toggleLike(song.id)"
/>
```

规则：

- 仅支持默认导入 `.vue` 文件（相对路径）；必须存在，循环导入会报告完整路径。
- 同一个 `.vue` 文件只编译一次，生成独立模块；每个挂载点创建独立组件实例。
- 标签名使用导入绑定的名字，大小写敏感；支持自闭合 `<SongItem />`。
- 传入的属性必须是子组件 `defineProps` 声明的 prop；缺少必填 prop、未知 prop、未知事件都会报错。
- 绑定表达式按声明类型做类型检查；动态 props 以只读表达式传入，父状态变化会更新子组件。
- 父组件监听子组件 `defineEmits` 声明的事件；事件回调只在父组件作用域执行，能把行变量传给父函数。
- 子组件首版不支持 `class`、`v-show` 和子节点/插槽；需要外层样式或显示控制时用 `div` 包裹。

## 3. 指令

| 指令 | 支持情况 | 语义 |
|---|---|---|
| `v-if` / `v-else-if` / `v-else` | 支持，条件必须是布尔表达式 | 编译为 `When(...).then(...).otherwise(...)`；条件为假时销毁分支控件；`v-else-if`/`v-else` 必须紧跟在兄弟 `v-if` 后面 |
| `v-show` | 支持，条件必须是布尔表达式 | 保留控件实例，隐藏时退出布局和命中测试；与显式 `visible` 绑定按 `&&` 合并 |
| `v-for="item in source"` | 支持 | 数据源必须是数组（ref 数组或数组表达式）；行变量只读；编译为 `ForEach`，按键复用/重排 |
| `v-for` 的 `:key` | 必需 | 必须写成绑定形式 `:key="row.id"`；主键类型为 number/string/boolean；缺失主键报错；预览器运行期发现重复主键会在日志报错 |
| `v-bind` / `:prop` | 支持静态参数名 | 绑定属性或事件值必须为纯读表达式；不支持修饰符、动态属性名 |
| `:class` | 只支持对象语法 | `{ current }` 或 `{ 'is-active': cond }`；条件布尔；键静态可枚举 |
| `v-on` / `@event` | 支持函数引用或函数调用 | 只允许调用脚本函数、`emit(...)` 或元数据登记的命令；不支持内联赋值/语句和事件修饰符 |
| `v-model`、`v-html`、`v-text`、`v-slot`、`v-pre`、`v-cloak` 等 | 不支持，报错 | 需要使用输入控件时通过 C++ 自定义控件或后续版本接入 |
| 动态属性名 `:[name]`、`:style`、静态 `key` | 不支持，报错 | — |

### 3.1 `v-if` / `v-else-if` / `v-else`

```vue
<Label v-if="show">显示中</Label>
<Button v-else @click="toggle">已隐藏</Button>

<VBox v-if="mode === 1"><Label>一</Label></VBox>
<VBox v-else-if="mode === 2"><Label>二</Label></VBox>
<VBox v-else><Label>其他</Label></VBox>
```

- 条件表达式类型必须是 `boolean`；不支持数字/字符串真值判断。
- 分支链只能包含相邻的兄弟元素；空白和注释会被忽略。
- 条件改变时销毁旧分支、创建新分支；分支内组件状态随销毁重置。
- `v-if` 与 `v-for` 不能写在同一个节点上（请用外层容器或拆分节点）。

### 3.2 `v-for` 与 `:key`

```vue
<Label v-for="item in items" :key="item.id">{{ item.title }}</Label>
```

- 首版只支持 `item in source`，**不支持** `(item, index) in source` 下标变量语法（会报错）。
- `source` 可以是 ref 数组（模板自动解包）、`songs` 这类成员表达式或行数据中的数组。
- 行变量是只读作用域值，按稳定 `:key` 跟踪；列表更新时同键且数据相等的行复用。
- 列表节点的外部布局约束 `flex` 默认 0；行内 `flex-1` 等写法作用于每一行。
- 缺少 `:key` 或主键类型不是标量会在编译期报错。

### 3.3 事件

```vue
<Button @click="add">加一</Button>
<Button :enabled="count > 0" @click="reset">重置</Button>
<Button @click="togglePlayback(song.id)">播放</Button>
<Button @click="emit('toggle-play')">播放</Button>
```

- `@click="handler"` 中 `handler` 必须是脚本中声明的无参函数；需要参数时写 `@click="handler(a, b)"`。
- 模板事件里不能直接写 `count.value++`、`count.value = 1` 或 `if (...)`；写操作必须放在脚本函数中。
- 事件回调在 UI 线程执行；`@click` 只在 `Button` / `button` 上可用，容器或文本节点的事件会报 `UNKNOWN_EVENT`。
- 事件处理表达式的参数按作用域求值，可以读取当前 `v-for` 行变量和组件状态。
- 不支持双击、长按、滚轮、键盘等事件；需要的原生信号请使用 C++ DSL 自定义控件。

## 4. 插值与表达式

- 文本插值：`{{ expr }}`，只允许纯读表达式，不能调用函数、赋值、自增减或 `new`。
- 文本节点可以混合字面量和插值：`已点击 {{ count }} 次` 会生成字符串拼接表达式并订阅 `count`。
- 支持读取：ref（模板自动解包）、props（`toRefs` 解构别名或直接 prop 名）、`props.field`、行变量、
  元数据只读状态、成员访问、`.length`、数组下标、算术/比较/逻辑/三元表达式。
- 表达式不支持函数调用（事件处理器除外）、对象字面量（`:class` 除外）、数组字面量、模板字符串和赋值。
- 类型检查：`:prop` 必须与目标属性类型一致；插值/文本拼接的输入会转成字符串；
  条件指令和 `:class` 条件必须是 `boolean`；`v-if` 条件同样要求 `boolean`。

## 5. props 与 emits

### 5.1 `defineProps`

```ts
const props = defineProps<{
  title: string;
  artist: string;
  duration: string;
  liked: boolean;
  current: boolean;
  playing: boolean;
}>();
```

- 必须在 `<script setup>` 顶层用 `const` 接收；只能调用一次。
- 首版要求类型参数为**内联对象类型字面量**；属性类型支持 `number`、`string`、`boolean`、数组和对象类型。
- 带 `?` 的属性为可选（`required: false`）；父组件未传时使用类型默认值（`0`、空字符串、`false`、空数组/空对象）。
- props 是只读的：脚本中不能给 prop 赋值（包括 `toRefs` 得到的只读 ref），模板中也不能写入。
- 父组件传入的动态 prop 保持响应式连接；不要在子组件中复制初值后使用本地副本，修改请求应通过 `defineEmits` 交给父组件。

### 5.2 `toRefs`

```ts
import { toRefs } from 'yuri-ui';

const props = defineProps<{ title: string; liked: boolean }>();
const { title, liked } = toRefs(props);
```

- 只支持 `const { ... } = toRefs(props)` 解构；左侧必须是对应 `defineProps` 返回的 props 对象。
- 支持重命名：`const { title: heading } = toRefs(props);`；props 名与本地名分别映射。
- 不支持剩余语法 `...rest` 或嵌套解构。
- 解构结果在脚本中按只读 ref 使用（`title.value`），模板中自动解包为 `title`。
- 子组件模板也可以直接使用 `defineProps` 声明的 prop 名（等价于只读 propRef），或写 `props.title`；
  使用 `toRefs` 是推荐玩法，可以保持“所有可变数据源都是 ref、props 解构仍为只读 ref”的统一语义。

### 5.3 `defineEmits`

```ts
const emit = defineEmits<{
  'toggle-play': [];
  'toggle-like': [];
}>();
```

```vue
<Button @click="emit('toggle-play')">播放</Button>
```

- 必须在顶层 `const` 接收；只能调用一次。
- 支持对象类型字面量中的 `'事件名': [参数类型]` 声明；事件名可为字符串字面量或标识符。
- 脚本和模板中都可以调用 `emit('事件名')`；事件名未声明、参数数量或类型不符会报错。
- 首版事件处理按无参数模型工作：`[]` 是主要玩法；父组件 `@event="handler"` 连接无参函数，
  带参数的 emit 可以声明和调用，但父级模板处理器不自动绑定 emit 参数，建议首版使用无参事件或把参数并入父级状态。
- 子组件未连接的事件在独立预览时写入事件日志（`[event] event-name(...)`）。

## 6. `<preview lang="json">`

```vue
<preview lang="json">
{
  "width": 560,
  "height": 88,
  "title": "SongItem",
  "props": {
    "title": "春日来信",
    "artist": "南风",
    "duration": "03:42",
    "liked": true,
    "current": true,
    "playing": false
  }
}
</preview>
```

| 字段 | 类型 | 说明 |
|---|---|---|
| `width` | 正数 | 独立预览/离屏快照的宽度（逻辑像素） |
| `height` | 正数 | 独立预览/离屏快照的高度 |
| `title` | 字符串 | 可选预览标题 |
| `props` | 对象 | 独立预览时的初始 props；键必须是 `defineProps` 声明的字段，值按声明类型校验 |

- JSON 语法错误、未知字段、`width`/`height` 非正数、未声明的 prop、prop 值类型不符都会在编译期报错。
- 只有独立预览该组件（`yuri-ui-preview --ir ... --component SongItem` 或直接对子组件文件运行 `yuc ir`）时
  才使用 `<preview>` 的 props；父组件挂载或 AOT 生成时忽略它。
- `<preview>` 数据不进入发布代码生成；编译失败不影响上次可用界面（预览器保留）。

## 7. 模板中的写操作限制

- 模板属性/插值和 `:class` 条件必须是纯读表达式，不能调用函数、赋值、自增减或修改对象字段。
- 修改状态只能在脚本函数中通过 `count.value = ...`、`count.value++` 显式操作 .value 完成，或通过元数据登记的命令/emit
  通知外部；`v-show`/`v-if` 只是读取条件。
- 事件处理可以调用脚本函数或 `emit(...)`；多步逻辑写进脚本函数。

## 8. 常见诊断

| 错误码 | 示例原因 |
|---|---|
| `UNKNOWN_TAG` | 未知标签 `<Stylus>` |
| `UNKNOWN_ATTRIBUTE` | `<VBox mystery="1">` 或组件不支持的属性 |
| `UNKNOWN_EVENT` | 在容器/文本上绑定 `@click`，或子组件未声明的事件 |
| `UNKNOWN_CLASS` | 类名未在 scoped CSS 或 Tailwind 支持列表中 |
| `UNSUPPORTED_DIRECTIVE` | `v-model`、`v-html` 等不支持指令 |
| `UNSUPPORTED_ATTRIBUTE` | `style` 内联属性、动态 `:color`、`variant` 动态绑定 |
| `TYPE_MISMATCH` | `:enabled="title"`（string 传 boolean）等 |
| `MISSING_PROP` / `UNKNOWN_PROP` | 子组件缺少必填 prop 或传入未声明 prop |
| `INVALID_CHILD` | 容器直接包含文本/子元素放进了文本控件 |
| `UNKNOWN_PROP`、`INVALID_PROP` | `defineProps` 类型或 `<preview>` 数据错误 |

所有模板诊断都会带文件、行列与建议；详细示例见 [README](README.md#诊断与错误)。
