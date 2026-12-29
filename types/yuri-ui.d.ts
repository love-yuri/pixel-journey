// Yuri UI 的 TypeScript 声明，随 UI 库源码提交。
// 由 yuc types 从 metadata/yuri-ui.json 生成，请勿手工修改。

/** 可读写响应式引用；脚本读写 .value，模板自动解包。 */
export interface Ref<T> {
  value: T;
}

/** 只读响应式引用，用于 props 与只读原生状态。 */
export interface ReadonlyRef<T> {
  readonly value: T;
}

/** 创建组件实例内的响应式状态。 */
export declare function ref<T>(value: T): Ref<T>;
export declare function ref<T>(): Ref<T | undefined>;

/** 把 props 转为保持连接的只读 ref。 */
export declare function toRefs<T extends object>(
  props: T
): { [K in keyof T]: ReadonlyRef<T[K]> };

/** Vue 模板中识别组件所需的构造签名。 */
export type DefineComponent<Props = Record<string, unknown>> = {
  new (...args: any[]): { $props: Props };
  $props: Props;
};

/** 全部原生节点共享的通用布局属性。 */
export interface CommonProps {
  class?: string;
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

export interface VBoxProps extends CommonProps {
  "spacing"?: number;
  "padding"?: number;
}

export interface HBoxProps extends CommonProps {
  "spacing"?: number;
  "padding"?: number;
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
  "onClick"?: () => void;
}

export declare const VBox: DefineComponent<VBoxProps>;
export declare const HBox: DefineComponent<HBoxProps>;
export declare const Label: DefineComponent<LabelProps>;
export declare const Button: DefineComponent<ButtonProps>;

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

declare module 'vue' {
  export interface GlobalComponents {
    VBox: DefineComponent<VBoxProps>;
    HBox: DefineComponent<HBoxProps>;
    Label: DefineComponent<LabelProps>;
    Button: DefineComponent<ButtonProps>;
    div: DefineComponent<DivProps>;
    span: DefineComponent<SpanProps>;
    button: DefineComponent<ButtonProps>;
    h1: DefineComponent<H1Props>;
    h2: DefineComponent<H2Props>;
    h3: DefineComponent<H3Props>;
    h4: DefineComponent<H4Props>;
    h5: DefineComponent<H5Props>;
    h6: DefineComponent<H6Props>;
  }
}
