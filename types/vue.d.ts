// 供 Vue 语言工具检查 Yuri UI 模板，仅提供类型，运行时由 yuc 编译。
declare module 'yuri-ui/vue' {
  import type { DefineComponent, ReadonlyRef, YuriComponents } from 'yuri-ui';

  export interface ComponentPublicInstance {}
  export interface GlobalDirectives {}

  type Unwrap<T> = T extends ReadonlyRef<infer Value> ? Value : T;
  export type ShallowUnwrapRef<T> = { [K in keyof T]: Unwrap<T[K]> };
  export function unref<T>(value: T): Unwrap<T>;

  // 模板中允许 width="208" 等静态值，语言工具会将 :reset-key 转为 resetKey。
  type Camel<S> = S extends `${infer A}-${infer B}` ? `${A}${Capitalize<Camel<B>>}` : S;
  type Attribute<T> = T extends number ? T | `${number}` : T extends boolean ? T | 'true' | 'false' : T;
  type TemplateProps<P> = {
    [K in keyof P as K | Camel<K>]: K extends 'class'
      ? string | Record<string, boolean | undefined>
      : Attribute<P[K]>;
  } & { key?: number | string };

  export type GlobalComponents = {
    [K in keyof YuriComponents]: DefineComponent<
      TemplateProps<YuriComponents[K]['$props']>,
      InstanceType<YuriComponents[K]>['$emit'],
      InstanceType<YuriComponents[K]>['$slots']
    >;
  };

  // 将子组件的 defineProps 和 defineEmits 传递给父模板。
  type EventArgs<E, K extends keyof E> = E[K] extends unknown[] ? E[K] : never;
  type Emit<E> = <K extends keyof E>(name: K, ...args: EventArgs<E, K>) => void;
  type Listeners<E> = {
    [K in keyof E & string as `on${Capitalize<Camel<K>>}`]?: (...args: EventArgs<E, K>) => void;
  };
  export function defineProps<P>(): Readonly<P>;
  export function defineEmits<E>(): Emit<E>;
  export function defineComponent<P = {}, E = {}>(options: {
    __typeProps?: P;
    __typeEmits?: E;
  }): DefineComponent<P & Listeners<E> & { key?: number | string }, Emit<E>>;
}

// 小写标签走 JSX 的原生元素解析路径，复用对应控件的属性和事件签名。
declare module 'yuri-ui/vue/jsx-runtime' {
  import type { GlobalComponents } from 'yuri-ui/vue';
  export namespace JSX {
    interface Element {}
    type IntrinsicElements = {
      [K in keyof GlobalComponents as K extends Lowercase<K> ? K : never]: GlobalComponents[K]['$props'];
    };
  }
}
