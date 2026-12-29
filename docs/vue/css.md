# 支持的 CSS 语法

`.vue` 文件的 `<style scoped>` 支持一个明确的 CSS 子集。所有样式只作用于当前组件模板中的节点；
超出子集的属性、值、选择器和 at-rule 会在编译期报错，不会静默丢弃。

```vue
<style scoped>
.row {
  background-color: #ffffff;
  border-radius: 12px;
  padding: 12px;
  gap: 12px;
}

.current {
  background-color: #ffeaf1;
}

.title {
  color: #172033;
  font-size: 16px;
}
</style>
```

## 1. 样式块规则

| 项目 | 规则 |
|---|---|
| 块类型 | 只接受 `<style scoped>`；没有 `scoped` 会报 `UNSCOPED_STYLE` |
| 语言 | 只接受默认 CSS；`lang="scss"`、`less` 等会报错 |
| 选择器 | 只接受单个类选择器 `.name`，支持逗号分隔多个单类选择器 `.a, .b` |
| 作用域 | 规则只匹配声明所在组件的模板节点；局部子组件的样式由子组件自己的 scoped 样式负责 |
| 类名校验 | 模板中静态 `class` 和 `:class` 对象里出现的每个类名，都必须在本组件 scoped 规则或受支持的 Tailwind 工具类中找到定义，否则报 `UNKNOWN_CLASS` |
| 不支持的写法 | 标签选择器、后代/子选择器、伪类/伪元素、属性选择器、`@media`/`@supports`/`@apply`/`@import` 等 at-rule 全部报 `UNSUPPORTED_STYLE` |

### 1.1 样式层叠顺序

同一节点的属性按以下顺序计算（后面的层覆盖前面的层）：

1. 控件主题默认值
2. Tailwind 工具类（按工具类解析结果）
3. 当前组件的 scoped 规则（按样式表中的规则顺序，后写的规则优先）
4. 显式控件属性（如 `:height="..."`、`color="..."`、`padding="..."`）

同一节点同时写的多个 scoped 类，按样式表规则顺序决定优先级。`class` 字符串的书写顺序不改变 scoped 规则
的优先级；对于同层同优先级的 Tailwind 工具类，当前实现按解析顺序保留最后一个，建议避免在同一个节点上
写相互冲突的工具类（如同时写 `p-2 p-4`）。

## 2. 支持的 CSS 属性

| 属性 | 值类型 | 说明 |
|---|---|---|
| `background-color`、`background` | 颜色 | 映射到背景色，支持透明度 |
| `color` | 颜色 | 文字/前景色 |
| `font-size` | 长度 | 文字字号 |
| `gap`、`row-gap`、`column-gap` | 长度 | 当前都映射为容器的统一间距；无换行布局时行列间距等价 |
| `padding` | 长度 1~4 个 | 外边内边距简写：`top [right [bottom [left]]]` |
| `padding-left`、`padding-right`、`padding-top`、`padding-bottom` | 长度 | 单边内边距 |
| `margin` | 长度 1~4 个 | 外边距简写，只由父布局预留 |
| `margin-left`、`margin-right`、`margin-top`、`margin-bottom` | 长度 | 单边外边距 |
| `width`、`height` | 长度（非负） | 期望宽高；`100%`、`auto` 等百分比/关键字不支持 |
| `min-width`、`max-width`、`min-height`、`max-height` | 长度（非负） | 尺寸约束 |
| `border-radius` | 长度（非负） | 背景和边框的统一圆角；不裁剪子控件 |
| `display` | `flex`、`block`、`none` | `none` 隐藏节点并退出布局/命中；`flex` 设为弹性排列（`div` 未写方向时默认横向，`VBox`/`HBox` 保留标签方向） |
| `flex-direction` | `row`、`column` | 容器的排列方向；`row-reverse` / `column-reverse` 不支持 |
| `align-items` | `stretch`、`flex-start`、`center`、`flex-end` | 交叉轴对齐，映射到子节点的对齐属性 |
| `justify-content` | `flex-start`、`center`、`flex-end` | 主轴对齐；`space-between` 会报错（首版布局不支持均分两端） |
| `flex` | 非负数字、`auto`、`none` | 弹性伸缩权重；`none` 为 0，`auto` 为 1，也可写单个数字如 `1` |

不支持的 CSS 属性（如 `transform`、`position`、`overflow`、`box-shadow`、`font-family`、`font-weight`、
`transition`、`animation`、`border`、`opacity`、`z-index` 等）会报 `UNSUPPORTED_STYLE`。

## 3. 支持的值格式

### 3.1 长度

- `px`：`12px`
- `rem` / `em`：按根字号换算；当前根字号固定为 `16`，所以 `0.75rem` 为 `12`、`1rem` 为 `16`
- `pt`：按 `96/72` 换算为逻辑像素
- 数字 `0`
- `calc()`：支持 `+`、`-`、`*`、`/` 和括号嵌套，可混合长度与数字，例如 `calc(0.25rem * 3)`
- 负数长度：属性本身要求非负的值（宽高、圆角等）会报错；margin/padding 的简单解析按非负处理

### 3.2 颜色

- `#rgb`、`#rgba`、`#rrggbb`、`#rrggbbaa`
- `rgb(r, g, b)`、`rgba(r, g, b, a)`，逗号分隔，通道支持 `0~255` 或百分比，alpha 为 `0~1`
- 颜色名：`transparent`、`white`、`black`、`red`、`green`、`blue`、`gray`/`grey`、`yellow`、`orange`、`purple`
- 变量形式：`var(--color-<palette>[-<shade>])`，例如 `var(--color-slate-500)`、`var(--color-white)`
  使用内置 Tailwind 调色板

颜色统一转换为 `0xAARRGGBB`；`#RRGGBBAA` 会转换为 ARGB。

### 3.3 简写

```css
padding: 12px;                 /* 四边 12 */
padding: 12px 8px;             /* 上下 12，左右 8 */
padding: 8px 12px 16px 20px;   /* top right bottom left */
margin: 4px 8px 4px 8px;
```

`padding-top` / `padding-left` 等分开声明可以与 `padding` 合并；同层按样式表顺序覆盖。

## 4. 动态 `:class`

动态 class 使用静态可枚举的对象语法：

```vue
<div class="row" :class="{ current }">
```

```vue
<button class="like" :class="{ liked }">收藏</button>
```

```vue
<Label :class="{ 'is-active': active, primary: count > 0 }">标题</Label>
```

规则：

- `:class` 只接受对象语法：`{ current }` 简写或 `{ key: condition }`；条件必须是布尔表达式。
- 对象里的键必须在编译期可静态确定，可以用字符串字面量写带连字符的类名；不支持 `:class="someString"`、
  数组语法或运行时拼接类名。
- 每个键都必须在 scoped CSS 或受支持的 Tailwind 工具类中存在，否则报 `UNKNOWN_CLASS`。
- 动态 class 生效时覆盖静态层的同名属性；条件变为 `false` 后恢复下层值（静态 class、Tailwind 或控件默认值）。
- 支持动态切换的属性：背景色、文字颜色、字号、圆角、间距、内边距、外边距、宽高、`flex`、显示隐藏，
  以及 Button 的外观属性。
- 暂不支持动态切换 `flex-direction`、`align-items`、`justify-content`（会在编译期报
  `UNSUPPORTED_DYNAMIC_STYLE`），需要切换布局方向时请用 `v-if` 切换不同容器。
- 布局尺寸/间距变化会触发布局重算；纯颜色/字号变化只请求重绘。
- Button 的 CSS 外观在撤销动态 class 后会恢复控件主题默认值；Label 撤销动态颜色/字号后恢复当前 `role` 对应的主题值。

## 5. 显式控件属性与样式的关系

`width`、`height`、`min-width`、`max-width`、`min-height`、`max-height`、`flex`、`enabled`、`visible` 同时支持
静态属性和动态绑定，优先级高于 class 样式。Label 的 `color` / `size`、Button 的 `enabled` 等控件属性
也覆盖 class 样式。注意：

- `:color` 动态表达式暂不支持，请使用 class / `:class` 控制颜色；静态 `color="#e85579"` 可用。
- 内联 `style="..."` 不支持，请改用 class 与 scoped CSS。
- 布局属性（`spacing`、`padding`）在 `VBox` / `HBox` 上既可以写静态属性也可以由 class 提供；动态 class 提供的
  内边距会通过 `Border` 包装实现。

## 6. 与 Tailwind 的关系

scoped 规则与 Tailwind 工具类可以混用：

```vue
<template>
  <div class="card flex items-center gap-3 rounded-xl p-3">
    <span class="title flex-1">标题</span>
  </div>
</template>

<style scoped>
.card {
  background-color: #ffffff;
}
</style>
```

- Tailwind 工具类负责常用布局、间距、尺寸、圆角和颜色；scoped 规则负责组件自有类名和文案样式。
- scoped 规则优先级高于 Tailwind 工具类，例如 `.card { background-color: ... }` 会覆盖同节点的 `bg-white`。
- Tailwind 的完整列表、尺度和颜色见 [Tailwind 语法支持](tailwind.md)。

## 7. 常见诊断

| 错误码 | 触发情况 |
|---|---|
| `UNSCOPED_STYLE` | `<style>` 未写 `scoped` |
| `UNSUPPORTED_STYLE` | 不支持的选择器、at-rule、CSS 属性或无法解析的值 |
| `UNKNOWN_CLASS` | 模板使用的类名既不在 scoped 规则中，也不是受支持的 Tailwind 工具类 |
| `UNSUPPORTED_DYNAMIC_STYLE` | 动态 class 试图切换布局方向、主轴/交叉轴对齐等首版不支持动态切换的属性 |
| `INVALID_ATTRIBUTE` | 静态属性值无法解析（如数字属性写了非数字、颜色无法解析、枚举值不在允许列表） |
| `TYPE_MISMATCH` | 动态属性绑定类型与控件属性要求不符 |

## 8. 限制总结

- 不支持 `@media` / 响应式断点、伪类（`:hover` 等）、过渡动画、主题变量（除颜色 `var(--color-*)` 外）。
- 不支持完整 CSS 级联/选择器组合、多个类选择器组合、后代/子代/通配选择器。
- 不支持百分比、`vw`/`vh`、`auto` 等依赖父布局求解的值。
- 不支持 `transform`、`position`、`overflow`、`box-shadow`、`border`、`font-family`、`font-weight`、
  `opacity`、`z-index` 等属性。
- 圆角只作用于背景和边框，不裁剪子控件；需要裁剪时使用 C++ DSL 的 `Border::clip_content`。
