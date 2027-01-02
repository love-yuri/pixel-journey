// 本文件由 yuc types 自动生成，请勿手动修改。
// 请修改框架的 metadata/yuri-ui.json，再运行 yuc types --out types。

/** 可读写响应式引用；脚本读写 .value，模板自动解包。 */
export interface Ref<T> {
  value: T;
}

/** 只读响应式引用，用于 props 与只读原生状态。 */
export interface ReadonlyRef<T> {
  readonly value: T;
}

/** 创建组件实例内的响应式状态，脚本读写 .value，模板中自动解包。 */
export declare function ref<T>(value: T): Ref<T>;
export declare function ref<T>(): Ref<T | undefined>;

/** 把 props 转成保持连接的只读 ref。 */
export declare function toRefs<T extends object>(props: T): { [K in keyof T]: ReadonlyRef<T[K]> };

export interface DefaultSlots {
  default?: () => any;
}

export interface ContainerSlots extends DefaultSlots {
  /** 右键时按需构建原生菜单，可包含 MenuItem 和 MenuSeparator。 */
  contextmenu?: () => any;
}

/** Vue 模板中识别组件所需的构造签名。 */
export type DefineComponent<Props = Record<string, unknown>, Emit = {}, Slots = DefaultSlots> = {
  new (...args: any[]): { $props: Props; $emit: Emit; $slots: Slots };
  $props: Props;
};

/** 全部原生节点共享的通用布局属性。 */
export interface CommonProps {
  class?: string;
  "title"?: string;
  "width"?: number;
  "height"?: number;
  "min-width"?: number;
  "max-width"?: number;
  "min-height"?: number;
  "max-height"?: number;
  "flex"?: number;
  "enabled"?: boolean;
  "visible"?: boolean;
}

/** 锚点容器的弹窗，v-model 控制打开与关闭。 */
export interface PopupProps {
  "placement"?: 'top' | 'bottom' | 'left' | 'right';
  "gap"?: number;
  "modelValue": boolean;
  "onUpdate:modelValue"?: (value: boolean) => void;
}

/** 仅用于容器的 #contextmenu 插槽。 */
export interface MenuItemProps {
  /** 模板事件 @click 的处理函数。 */
  "onClick": () => void;
}

export interface MenuItemEmits {
  (event: "click"): void;
}

/** 仅用于容器的 #contextmenu 插槽。 */
export interface MenuSeparatorProps {
}

export interface VBoxProps extends CommonProps {
  "spacing"?: number;
  "padding"?: number;
  /** 模板事件 @click 的处理函数。 */
  "onClick"?: () => void;
}

export interface VBoxEmits {
  (event: "click"): void;
}

export interface HBoxProps extends CommonProps {
  "spacing"?: number;
  "padding"?: number;
  /** 模板事件 @click 的处理函数。 */
  "onClick"?: () => void;
}

export interface HBoxEmits {
  (event: "click"): void;
}

export interface ScrollAreaProps extends CommonProps {
  "reset-key"?: string;
  "spacing"?: number;
  "padding"?: number;
  /** 模板事件 @click 的处理函数。 */
  "onClick"?: () => void;
}

export interface ScrollAreaEmits {
  (event: "click"): void;
}

export interface LayersProps extends CommonProps {
  /** 模板事件 @click 的处理函数。 */
  "onClick"?: () => void;
}

export interface LayersEmits {
  (event: "click"): void;
}

export interface LazyColumnProps extends CommonProps {
  "item-height"?: number;
  "overscan"?: number;
  "prefetch"?: number;
  /** 模板事件 @reach-end 的处理函数。 */
  "onReach-end"?: () => void;
}

export interface LazyColumnEmits {
  (event: "reach-end"): void;
}

export interface LabelProps extends CommonProps {
  "text"?: string;
  "color"?: string;
  "size"?: number;
  "role"?: 'Display' | 'Title' | 'Body' | 'Caption' | 'Heading1' | 'Heading2' | 'Heading3' | 'Heading4' | 'Heading5' | 'Heading6';
}

export interface ButtonProps extends CommonProps {
  "text"?: string;
  "variant"?: 'Default' | 'Primary' | 'Ghost';
  /** 模板事件 @click 的处理函数。 */
  "onClick"?: () => void;
}

export interface ButtonEmits {
  (event: "click"): void;
}

export interface SliderProps extends CommonProps {
  "value"?: number;
  "modelValue"?: number;
  "onUpdate:modelValue"?: (value: number) => void;
  /** 模板事件 @changed 的处理函数。 */
  "onChanged"?: (arg0: number) => void;
}

export interface SliderEmits {
  (event: "changed", arg0: number): void;
  (event: "update:modelValue", arg0: number): void;
}

export declare const Popup: DefineComponent<PopupProps>;
export declare const MenuItem: DefineComponent<MenuItemProps, MenuItemEmits>;
export declare const MenuSeparator: DefineComponent<MenuSeparatorProps>;
export declare const VBox: DefineComponent<VBoxProps, VBoxEmits, ContainerSlots>;
export declare const HBox: DefineComponent<HBoxProps, HBoxEmits, ContainerSlots>;
export declare const ScrollArea: DefineComponent<ScrollAreaProps, ScrollAreaEmits, ContainerSlots>;
export declare const Layers: DefineComponent<LayersProps, LayersEmits, ContainerSlots>;
export declare const LazyColumn: DefineComponent<LazyColumnProps, LazyColumnEmits>;
export declare const Label: DefineComponent<LabelProps>;
export declare const Button: DefineComponent<ButtonProps, ButtonEmits>;
export declare const Slider: DefineComponent<SliderProps, SliderEmits>;

export interface DivProps extends CommonProps {
}

export interface SpanProps extends LabelProps {
}

export interface H1Props extends LabelProps {
}

export interface H2Props extends LabelProps {
}

export interface H3Props extends LabelProps {
}

export interface H4Props extends LabelProps {
}

export interface H5Props extends LabelProps {
}

export interface H6Props extends LabelProps {
}

export interface YuriComponents {
  Popup: DefineComponent<PopupProps>;
  MenuItem: DefineComponent<MenuItemProps, MenuItemEmits>;
  MenuSeparator: DefineComponent<MenuSeparatorProps>;
  VBox: DefineComponent<VBoxProps, VBoxEmits, ContainerSlots>;
  HBox: DefineComponent<HBoxProps, HBoxEmits, ContainerSlots>;
  ScrollArea: DefineComponent<ScrollAreaProps, ScrollAreaEmits, ContainerSlots>;
  Layers: DefineComponent<LayersProps, LayersEmits, ContainerSlots>;
  LazyColumn: DefineComponent<LazyColumnProps, LazyColumnEmits>;
  Label: DefineComponent<LabelProps>;
  Button: DefineComponent<ButtonProps, ButtonEmits>;
  Slider: DefineComponent<SliderProps, SliderEmits>;
  div: DefineComponent<DivProps, {}, ContainerSlots>;
  span: DefineComponent<SpanProps>;
  button: DefineComponent<ButtonProps, ButtonEmits>;
  h1: DefineComponent<H1Props>;
  h2: DefineComponent<H2Props>;
  h3: DefineComponent<H3Props>;
  h4: DefineComponent<H4Props>;
  h5: DefineComponent<H5Props>;
  h6: DefineComponent<H6Props>;
}

declare module 'vue' {
  export interface GlobalComponents extends YuriComponents {}
}
