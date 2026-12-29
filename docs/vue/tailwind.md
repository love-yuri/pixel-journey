# 支持的 Tailwind 语法

`yuc` 内置一个 Tailwind CSS 4 常用工具类解析器，不需要在构建工程里运行 Tailwind CLI，也不引入浏览器
Preflight 全局重置。解析参数来自 [`metadata/yuri-ui.json`](../../metadata/yuri-ui.json) 的
`styles.tailwind`：

- `rootFontSize`: 16（`rem` 换算基准）
- `spacingUnit`: 4（间距单位：`p-1` = 4px）
- `utilities`: 声明的工具类清单

当前实现只处理模板中实际出现的类名：静态 `class` 中的 token 以及 `:class` 对象里静态可枚举的键。
未识别的类名会报 `UNKNOWN_CLASS`，不会静默忽略；不支持运行时拼接类名。

## 1. 布局与排列

| 类名 | 生成样式 | 说明 |
|---|---|---|
| `flex` | `display: flex` + `flex-direction: row` | 横向弹性布局（映射到 `HBox`） |
| `flex-row` | `flex-direction: row` | 横向（默认 `flex` 已是横向） |
| `flex-col` | `flex-direction: column` | 纵向弹性布局（映射到 `VBox`）；`div` 默认纵向 |
| `flex-1` | `flex: 1` | 子节点分配剩余主轴空间（`flex-grow: 1`） |
| `flex-auto` | `flex: 1` | 同 `flex-1` |
| `flex-none` | `flex: 0` | 不参与主轴伸缩 |
| `block` | `display: block` | 与默认块级排列相同 |
| `hidden` | `display: none` | 隐藏节点，退出布局与命中测试 |
| `items-stretch` | `align-items: stretch` | 子节点交叉轴拉伸（默认） |
| `items-start` | `align-items: flex-start` | 子节点交叉轴靠起始边 |
| `items-center` | `align-items: center` | 子节点交叉轴居中（横向布局中垂直居中） |
| `items-end` | `align-items: flex-end` | 子节点交叉轴靠末尾边 |
| `justify-start` | `justify-content: flex-start` | 主轴靠起始边（默认排列方式） |
| `justify-center` | `justify-content: center` | 主轴整组居中 |
| `justify-end` | `justify-content: flex-end` | 主轴整组靠末尾 |
| `justify-between` | — | **会报错**：首版布局不支持 `space-between`，请改用多个容器或固定间距 |

`flex-grow` 默认为 0：没有写 `flex-1`/`flex-auto` 的子节点不会额外拉伸；`flex-1` 的节点在同一层
弹性容器中获得剩余主轴空间。`items-*` 作用于容器的直接子节点。

## 2. 间距

间距工具类采用 Tailwind 默认 4px 单位：

```text
数字 n（支持小数，如 gap-0.5）: n * 4px
px                           : 1px
0                            : 0px
[<length>]                   : 显式长度，支持 px/rem/calc() 等
```

支持的类名：

| 类名模式 | 生成的属性 | 示例 |
|---|---|---|
| `gap-<值>` | 容器子项间距 `spacing` | `gap-3` → 12px，`gap-1` → 4px，`gap-[calc(0.25rem*3)]` → 12px |
| `p-<值>` | 四边内边距 | `p-4` → 16px，`p-3` → 12px，`p-6` → 24px |
| `px-<值>` | 左右内边距 | `px-4` → 左右 16px |
| `py-<值>` | 上下内边距 | `py-2` → 上下 8px |
| `pt-<值>`、`pr-<值>`、`pb-<值>`、`pl-<值>` | 单边内边距 | `pt-2` → 顶部 8px |
| `m-<值>` | 四边外边距 | `m-2` → 8px |
| `mx-<值>` | 左右外边距 | `mx-2` → 左右 8px |
| `my-<值>` | 上下外边距 | `my-2` → 上下 8px |
| `mt-<值>`、`mr-<值>`、`mb-<值>`、`ml-<值>` | 单边外边距 | `mb-3` → 底部 12px |

说明：

- `p-3`、`gap-3` 等完整简写覆盖四边；`px-*` / `py-*` / `pt-*` 等单边工具类按各边值合并。
- `p` / `m` 的负值写法（如 `-mt-4`）不支持；可用 CSS 或显式属性。
- `space-x-*`、`space-y-*`、`divide-*` 不支持。

## 3. 尺寸

| 类名模式 | 说明 | 示例 |
|---|---|---|
| `w-<值>` | 期望宽度 | `w-16` → 64px，`w-20` → 80px，`w-72` → 288px，`w-[120px]` → 120px |
| `h-<值>` | 期望高度 | `h-10` → 40px，`h-[68px]` → 68px |

- 值采用与间距相同的缩放规则（数字 × 4px、`px`、`0`、显式 `[length]`）。
- `w-full`、`h-full`、`w-screen`、`w-1/2` 等百分比/视口/分数宽度不支持，会报未知类名；请改用显式
  `:width` / CSS 或 C++ 布局约束。
- 未提供 `min-w-*`、`max-w-*`、`min-h-*`、`max-h-*` 工具类；使用 CSS 属性或显式通用属性。

## 4. 圆角与字号

### 4.1 圆角

| 类名 | 圆角 |
|---|---|
| `rounded-none` | 0px |
| `rounded-sm` | 2px |
| `rounded` | 4px |
| `rounded-md` | 6px |
| `rounded-lg` | 8px |
| `rounded-xl` | 12px |
| `rounded-2xl` | 16px |
| `rounded-3xl` | 24px |
| `rounded-full` | 9999px |
| `rounded-[<length>]` | 显式长度 |

`rounded-*` 只设置背景和边框圆角，不裁剪子控件。

### 4.2 字号

| 类名 | 字号 |
|---|---|
| `text-xs` | 12px |
| `text-sm` | 14px |
| `text-base` | 16px |
| `text-lg` | 18px |
| `text-xl` | 20px |
| `text-2xl` | 24px |
| `text-3xl` | 30px |
| `text-4xl` | 36px |
| `text-5xl` | 48px |
| `text-[<length>]` | 显式字号，如 `text-[20px]` |

`text-*` 有歧义时按以下顺序解析：先匹配字号尺度，再匹配 `[length]` 字号，否则按颜色解析（见下节）。

## 5. 颜色

| 类名模式 | 说明 | 示例 |
|---|---|---|
| `bg-<颜色>` | 背景色 | `bg-white`、`bg-slate-100`、`bg-[#f3f5fa]`、`bg-[rgb(255,255,255)]` |
| `text-<颜色>` | 文字/前景色 | `text-slate-500`、`text-white`、`text-[#e85579]` |

支持的颜色值：

- 调色板：`white`、`black`，以及带 `50`、`100`、`200`、`300`、`400`、`500`、`600`、`700`、`800`、`900`、
  `950` 色阶的 `slate`、`gray`、`red`、`rose`、`pink`、`blue`、`green`、`emerald`、`amber`、`yellow`、
  `violet`、`purple`、`indigo`、`sky`、`teal`。例如 `text-slate-500`、`bg-rose-500`。
- 任意颜色：`bg-[#rrggbb]`、`bg-[#rrggbbaa]`、`bg-[#rgb]`、`text-[#e85579]`、`bg-[rgb(...)]`。
- CSS 颜色名（`transparent`、`white`、`black`、`red` 等）也可以作为任意颜色或 scoped CSS 值使用。

不支持透明度修饰符（如 `bg-black/50`）、`from/to/via` 渐变工具类、`ring-*`、`outline-*`、`shadow-*`、
`border-*` 等。

## 6. 完整支持列表汇总

当前内置解析器识别以下确切类名模式：

```text
flex  flex-row  flex-col  flex-1  flex-auto  flex-none
block hidden
items-stretch  items-start  items-center  items-end
justify-start  justify-center  justify-end  （justify-between 会被诊断为不支持）
gap-<n|px|0|[len]>
p-<...>  px-<...>  py-<...>  pt-<...>  pr-<...>  pb-<...>  pl-<...>
m-<...>  mx-<...>  my-<...>  mt-<...>  mr-<...>  mb-<...>  ml-<...>
w-<...>  h-<...>
rounded  rounded-none  rounded-sm  rounded-md  rounded-lg  rounded-xl  rounded-2xl  rounded-3xl  rounded-full  rounded-[len]
text-xs  text-sm  text-base  text-lg  text-xl  text-2xl  text-3xl  text-4xl  text-5xl  text-[len]
bg-<palette[-shade]>  bg-[color]  text-<palette[-shade]>  text-[color]
```

## 7. 层叠顺序与动态 class

与 scoped CSS 混用时：

1. 控件主题默认值
2. Tailwind 工具类
3. 当前组件 scoped 规则
4. 显式控件属性（`:height` / `height` / `enabled` 等）

- scoped 规则总是覆盖同节点的 Tailwind 工具类，例如 `.row { background-color: #ffffff; }` 覆盖
  `bg-slate-100`。
- 类名字符串里的书写顺序不用于决定 scoped 规则优先级；同层工具类冲突时按解析顺序保留最后一个，
  建议同一节点不要同时写冲突类（如 `p-2 p-4`）。
- `:class` 对象中的动态键可以是 Tailwind 类名：
  ```vue
  <Label :class="{ 'text-red-500': error, 'text-slate-500': !error }">状态</Label>
  ```
  条件为 `false` 后恢复静态 class / scoped / 主题默认值。
- 动态切换布局方向、`items-*`、`justify-*` 会在编译期报 `UNSUPPORTED_DYNAMIC_STYLE`；
  需要动态响应式/状态变体时请使用 `v-if` 或把不同状态写成不同类并配合 `:class` 切换颜色/尺寸/间距。

## 8. 不支持项

以下 Tailwind CSS 4 能力不在首版支持范围，使用时会报 `UNKNOWN_CLASS` 或编译期诊断：

- Preflight 全局重置、`@import "tailwindcss"` / `@theme` / `@apply` / `@source` 等构建流程
  （当前由 `yuc` 内置解析器按模板候选类直接归一化）。
- 响应式断点前缀（`sm:`、`md:`、`lg:`、`xl:`、`2xl:`）和容器查询。
- 状态/伪类变体（`hover:`、`focus:`、`active:`、`disabled:`、`group-hover:`、`peer-*`、`dark:` 等）。
- `!important` 修饰符、负值间距（`-mt-*`）、分数宽度（`w-1/2`）、百分比/视口单位工具类
  （`w-full`、`h-full`、`w-screen`）。
- 网格与定位（`grid`、`col-*`、`row-*`、`absolute`、`relative`、`top-*`、`inset-*` 等）。
- 边框/描边/阴影/滤镜/变换/动画/过渡（`border-*`、`ring-*`、`shadow-*`、`blur-*`、`transform`、
  `animate-*`、`transition-*` 等）。
- 字体族、字重（`font-bold` / `font-normal` 当前未实现，会报未知类名）、斜体、文本装饰、
  行高、字距等排版工具类。
- 任意属性语法 `[color:red]`、自定义 CSS 变量工具类（除 CSS 颜色 `var(--color-*)`）。
- 在运行时拼接工具类名（如 `:class="'p-' + size"`）——所有候选类必须是模板中静态可枚举的字符串。

需要上述能力时，请优先写成 scoped CSS 子集、显式控件属性，或通过 C++ 端与元数据登记自定义能力。
