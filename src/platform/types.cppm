//
// 平台事件类型：各平台后端把原生事件翻译成这些类型后交给窗口宿主，上层只依赖这一份词汇表。
//
export module yuri.platform:types;

import std;

export namespace yuri::platform {

/** 标准指针形状，由各平台映射为系统光标。 */
enum class CursorShape : std::uint8_t {
  Arrow,      // 默认箭头
  IBeam,      // 文本输入
  Crosshair,  // 十字准星
  Hand,       // 可点击
  HResize,    // 水平调整
  VResize,    // 垂直调整
  ResizeNWSE, // 西北-东南对角线调整
  ResizeNESW, // 东北-西南对角线调整
  Move,       // 四向移动
  NotAllowed, // 禁止
};

/** 鼠标按键。 */
enum class MouseButton : std::uint8_t {
  Left,   // 左键
  Middle, // 中键
  Right,  // 右键
  Extra1, // 侧键 1
  Extra2, // 侧键 2
};

/** 鼠标按键数量，供按按键索引的状态数组使用。 */
constexpr std::size_t kMouseButtonCount = 5;

/** 键盘修饰键。 */
enum class Modifiers : std::uint8_t {
  None = 0,
  Shift = 1,
  Control = 2,
  Alt = 4,
  Super = 8,
  CapsLock = 16,
  NumLock = 32,
};

/**
 * 合并两组修饰键。
 * @param left 第一组修饰键
 * @param right 第二组修饰键
 * @return 包含两组全部按键的修饰键
 */
constexpr Modifiers operator|(const Modifiers left, const Modifiers right) noexcept {
  return static_cast<Modifiers>(static_cast<std::uint8_t>(left) | static_cast<std::uint8_t>(right));
}

/**
 * 取两组修饰键的公共部分。
 * @param left 第一组修饰键
 * @param right 第二组修饰键
 * @return 两组都包含的修饰键
 */
constexpr Modifiers operator&(const Modifiers left, const Modifiers right) noexcept {
  return static_cast<Modifiers>(static_cast<std::uint8_t>(left) & static_cast<std::uint8_t>(right));
}

/**
 * 向一组修饰键追加另一组。
 * @param left 被追加的修饰键
 * @param right 追加的修饰键
 * @return 追加后的修饰键
 */
constexpr Modifiers &operator|=(Modifiers &left, const Modifiers right) noexcept {
  return left = left | right;
}

/** 标准按键。取值与 X11 keysym 一致，各平台后端把原生键码映射到这组值。 */
enum class Key : std::uint32_t {
  None = 0,                // 无对应按键
  Space = 0x20,            // 空格
  Apostrophe = 0x27,       // 撇号
  Comma = 0x2c,            // 逗号
  Minus = 0x2d,            // 减号
  Period = 0x2e,           // 句点
  Slash = 0x2f,            // 斜杠
  Num0 = 0x30,             // 数字 0
  Num1 = 0x31,             // 数字 1
  Num2 = 0x32,             // 数字 2
  Num3 = 0x33,             // 数字 3
  Num4 = 0x34,             // 数字 4
  Num5 = 0x35,             // 数字 5
  Num6 = 0x36,             // 数字 6
  Num7 = 0x37,             // 数字 7
  Num8 = 0x38,             // 数字 8
  Num9 = 0x39,             // 数字 9
  Semicolon = 0x3b,        // 分号
  Equal = 0x3d,            // 等号
  A = 0x61,                // 字母 A
  B = 0x62,                // 字母 B
  C = 0x63,                // 字母 C
  D = 0x64,                // 字母 D
  E = 0x65,                // 字母 E
  F = 0x66,                // 字母 F
  G = 0x67,                // 字母 G
  H = 0x68,                // 字母 H
  I = 0x69,                // 字母 I
  J = 0x6a,                // 字母 J
  K = 0x6b,                // 字母 K
  L = 0x6c,                // 字母 L
  M = 0x6d,                // 字母 M
  N = 0x6e,                // 字母 N
  O = 0x6f,                // 字母 O
  P = 0x70,                // 字母 P
  Q = 0x71,                // 字母 Q
  R = 0x72,                // 字母 R
  S = 0x73,                // 字母 S
  T = 0x74,                // 字母 T
  U = 0x75,                // 字母 U
  V = 0x76,                // 字母 V
  W = 0x77,                // 字母 W
  X = 0x78,                // 字母 X
  Y = 0x79,                // 字母 Y
  Z = 0x7a,                // 字母 Z
  BracketLeft = 0x5b,      // 左方括号
  Backslash = 0x5c,        // 反斜杠
  BracketRight = 0x5d,     // 右方括号
  Grave = 0x60,            // 反引号
  Escape = 0xff1b,         // Esc
  Enter = 0xff0d,          // 回车
  Tab = 0xff09,            // 制表
  Backspace = 0xff08,      // 退格
  Insert = 0xff63,         // 插入
  Delete = 0xffff,         // 删除
  Home = 0xff50,           // 行首
  End = 0xff57,            // 行尾
  PageUp = 0xff55,         // 向上翻页
  PageDown = 0xff56,       // 向下翻页
  Left = 0xff51,           // 向左
  Up = 0xff52,             // 向上
  Right = 0xff53,          // 向右
  Down = 0xff54,           // 向下
  CapsLock = 0xffe5,       // 大写锁定
  ShiftLeft = 0xffe1,      // 左 Shift
  ShiftRight = 0xffe2,     // 右 Shift
  ControlLeft = 0xffe3,    // 左 Ctrl
  ControlRight = 0xffe4,   // 右 Ctrl
  AltLeft = 0xffe9,        // 左 Alt
  AltRight = 0xffea,       // 右 Alt
  SuperLeft = 0xffeb,      // 左系统键
  SuperRight = 0xffec,     // 右系统键
  Menu = 0xff67,           // 菜单键
  Print = 0xff61,          // 截屏
  ScrollLock = 0xff14,     // 滚动锁定
  Pause = 0xff13,          // 暂停
  NumLock = 0xff7f,        // 数字锁定
  Keypad0 = 0xffb0,        // 小键盘 0
  Keypad1 = 0xffb1,        // 小键盘 1
  Keypad2 = 0xffb2,        // 小键盘 2
  Keypad3 = 0xffb3,        // 小键盘 3
  Keypad4 = 0xffb4,        // 小键盘 4
  Keypad5 = 0xffb5,        // 小键盘 5
  Keypad6 = 0xffb6,        // 小键盘 6
  Keypad7 = 0xffb7,        // 小键盘 7
  Keypad8 = 0xffb8,        // 小键盘 8
  Keypad9 = 0xffb9,        // 小键盘 9
  KeypadMultiply = 0xffaa, // 小键盘乘号
  KeypadAdd = 0xffab,      // 小键盘加号
  KeypadSubtract = 0xffad, // 小键盘减号
  KeypadDecimal = 0xffae,  // 小键盘小数点
  KeypadDivide = 0xffaf,   // 小键盘除号
  KeypadEnter = 0xff8d,    // 小键盘回车
  F1 = 0xffbe,             // 功能键 F1
  F2 = 0xffbf,             // 功能键 F2
  F3 = 0xffc0,             // 功能键 F3
  F4 = 0xffc1,             // 功能键 F4
  F5 = 0xffc2,             // 功能键 F5
  F6 = 0xffc3,             // 功能键 F6
  F7 = 0xffc4,             // 功能键 F7
  F8 = 0xffc5,             // 功能键 F8
  F9 = 0xffc6,             // 功能键 F9
  F10 = 0xffc7,            // 功能键 F10
  F11 = 0xffc8,            // 功能键 F11
  F12 = 0xffc9,            // 功能键 F12
  F13 = 0xffca,            // 功能键 F13
  F14 = 0xffcb,            // 功能键 F14
  F15 = 0xffcc,            // 功能键 F15
  F16 = 0xffcd,            // 功能键 F16
  F17 = 0xffce,            // 功能键 F17
  F18 = 0xffcf,            // 功能键 F18
  F19 = 0xffd0,            // 功能键 F19
  F20 = 0xffd1,            // 功能键 F20
  F21 = 0xffd2,            // 功能键 F21
  F22 = 0xffd3,            // 功能键 F22
  F23 = 0xffd4,            // 功能键 F23
  F24 = 0xffd5,            // 功能键 F24
};

/** 指针移动；坐标为内容区逻辑像素。 */
struct PointerMotion {
  float x = 0.f; // 横坐标
  float y = 0.f; // 纵坐标
};

/** 指针按下或松开；按住期间指针移出内容区后平台仍会继续投递。 */
struct PointerButton {
  float x = 0.f;                          // 横坐标
  float y = 0.f;                          // 纵坐标
  MouseButton button = MouseButton::Left; // 按键
  bool pressed = false;                   // 是否按下
  std::uint32_t serial = 0;               // 平台事件序号，开始拖动或缩放窗口时回传
};

/** 滚轮；滚动量以档为单位，120 为一档，正值向右、向上。 */
struct PointerAxis {
  float x = 0.f;       // 横坐标
  float y = 0.f;       // 纵坐标
  float delta_x = 0.f; // 水平滚动量
  float delta_y = 0.f; // 垂直滚动量
};

/** 内容区内的矩形，逻辑像素；用于圈定窗口响应指针的区域。 */
struct InputRect {
  float x = 0.f;      // 左边界横坐标
  float y = 0.f;      // 上边界纵坐标
  float width = 0.f;  // 宽度
  float height = 0.f; // 高度

  /** 判断两个区域是否相同。 */
  [[nodiscard]] bool operator==(const InputRect &) const = default;
};

/** 指针进入内容区。 */
struct PointerEnter {
  float x = 0.f; // 横坐标
  float y = 0.f; // 纵坐标
};

/** 指针离开内容区；已建立的按键捕获继续有效。 */
struct PointerLeave {};

/** 系统取消指针捕获，不产生松开或点击。 */
struct PointerCancel {};

/** 按键按下。 */
struct KeyPress {
  Key key = Key::None;                   // 按键
  Modifiers modifiers = Modifiers::None; // 按下时的修饰键
  bool repeat = false;                   // 是否为自动重复
};

/** 按键松开。 */
struct KeyRelease {
  Key key = Key::None;                   // 按键
  Modifiers modifiers = Modifiers::None; // 松开时的修饰键
};

/** 文本输入，UTF-8 编码。 */
struct TextInput {
  std::string text; // 输入的文本
};

/** 内容区逻辑尺寸变化。 */
struct Resize {
  std::uint32_t width = 0;  // 内容宽度
  std::uint32_t height = 0; // 内容高度
};

/** 内容缩放变化；scale 是每个逻辑像素占用的帧缓冲像素数。 */
struct ScaleChanged {
  float scale = 1.f; // 新的缩放比例
};

/** 输入焦点变化。 */
struct FocusChanged {
  bool focused = false; // 是否拥有输入焦点
};

/** 用户或系统请求关闭窗口。 */
struct CloseRequested {};

/** 上一帧已显示或已被合成器丢弃，可以绘制下一帧。 */
struct FramePresented {};

/** 原生窗口事件。 */
using WindowEvent = std::variant<
  PointerMotion,
  PointerButton,
  PointerAxis,
  PointerEnter,
  PointerLeave,
  PointerCancel,
  KeyPress,
  KeyRelease,
  TextInput,
  Resize,
  ScaleChanged,
  FocusChanged,
  CloseRequested,
  FramePresented>;

/**
 * 把窗口事件分发给对应的处理函数。
 * @tparam Visitor 可接受全部事件类型的可调用对象
 * @param event 待分发的事件
 * @param visitor 事件处理函数
 * @return 处理函数的返回值
 */
template <typename Visitor>
decltype(auto) visit_event(const WindowEvent &event, Visitor &&visitor) {
  return std::visit(std::forward<Visitor>(visitor), event);
}

} // namespace yuri::platform
