//
// Vue 视图运行时辅助函数：表达式组合、字符串插值、动态样式与按钮外观覆盖。
//

export module yuri.ui.views;

import std;
import yuri.core;
import yuri.graphics.types;
import yuri.ui.core;
import yuri.ui.theme;
import yuri.ui.components;
import yuri.ui.layout;
import yuri.ui.dsl;
import yuri.ui.style;

export namespace yuri::ui::views {

/** 跟随应用实际主题。更改同一明暗模式中的某个令牌时无需重算配色分支。 */
inline Expression<bool> dark_scheme() {
  return { [] {
            return theme::theme().dark;
          },
           { { &theme::theme(), [](std::function<void()> update) {
                return theme::theme_changed().connect(
                  [last = theme::theme().dark,
                   update = std::move(update)](const theme::Theme &current) mutable {
                    if (std::exchange(last, current.dark) != current.dark) {
                      update();
                    }
                  }
                );
              } } } };
}

/** 保存固定值，生成没有依赖的表达式。 */
template <typename T>
Expression<T> constant(T value) {
  auto stored = std::make_shared<T>(std::move(value));
  return Expression<T>(
    [stored]() -> T {
      return *stored;
    },
    {}
  );
}

/** 固定列表项只在挂载时保存一份。子组件各字段读取时不再复制整个结构体。 */
template <typename T>
Expression<const T &> record_expression(T value) {
  auto record = std::make_shared<const T>(std::move(value));
  return { [record]() -> const T & {
            return *record;
          },
           {} };
}

/** 原生 Property 和上级组件的只读 props 可直接透传。 */
template <typename T>
Expression<const T &> record_expression(Expression<const T &> source) {
  return source;
}

/** 对按值返回的动态表达式，每次原始数据改变只求值一次。 */
template <typename T>
Expression<const T &> record_expression(Expression<T> source) {
  struct Projection {
    std::optional<T> item;
    Signal<> changed;
    Scope scope;
  };

  auto state = std::make_shared<Projection>();
  state->scope = source.bind([weak = std::weak_ptr(state)](T next) {
    if (auto current = weak.lock()) {
      current->item.emplace(std::move(next));
      current->changed.emit();
    }
  });
  return { [state]() -> const T & {
            return *state->item;
          },
           { { state.get(), [state](std::function<void()> update) {
                return state->changed.connect(std::move(update));
              } } } };
}

/** 将表达式的结果统一为值类型，保留原有依赖和求值逻辑。 */
template <typename T>
Expression<std::remove_cvref_t<T>> value_expression(Expression<T> source) {
  using Value = std::remove_cvref_t<T>;
  if constexpr (std::same_as<T, Value>) {
    return source;
  } else {
    auto dependencies = source.dependencies();
    auto read = std::move(source).reader();
    return Expression<Value>(
      [read = std::move(read)]() -> Value {
        return read();
      },
      std::move(dependencies)
    );
  }
}

namespace detail {

/** 合并依赖并按状态地址去重。 */
inline void
merge_dependencies(std::vector<Dependency> &target, const std::vector<Dependency> &source) {
  for (const auto &dependency : source) {
    bool exists = false;
    for (const auto &existing : target) {
      if (existing.id == dependency.id) {
        exists = true;
        break;
      }
    }
    if (!exists) {
      target.push_back(dependency);
    }
  }
}

/** 将模板插值中的值转换为字符串。 */
template <typename T>
std::string stringify(const T &value) {
  using Value = std::remove_cvref_t<T>;
  if constexpr (std::same_as<Value, std::string>) {
    return value;
  } else if constexpr (std::same_as<Value, std::string_view>) {
    return std::string(value);
  } else if constexpr (std::same_as<Value, const char *> || std::same_as<Value, char *>) {
    return value == nullptr ? std::string {} : std::string(value);
  } else if constexpr (std::same_as<Value, bool>) {
    return value ? "true" : "false";
  } else if constexpr (std::is_arithmetic_v<Value>) {
    return std::format("{}", value);
  } else if constexpr (std::is_enum_v<Value>) {
    return std::format("{}", static_cast<std::underlying_type_t<Value>>(value));
  } else {
    std::ostringstream out;
    out << value;
    return out.str();
  }
}

/** 将表达式、属性或普通值统一为值类型表达式。 */
template <typename T>
auto to_expression(T &&value) {
  if constexpr (requires { value.expression(); }) {
    return value_expression(value.expression());
  } else {
    using Value = std::decay_t<T>;
    return constant<Value>(std::forward<T>(value));
  }
}

} // namespace detail

/**
 * 拼接多个字符串与表达式片段。
 * @param args 字符串片段、属性或表达式
 */
template <typename... Args>
Expression<std::string> concat_expression(Args &&...args) {
  auto parts = std::make_shared<std::vector<std::function<std::string()>>>();
  parts->reserve(sizeof...(Args));
  std::vector<Dependency> dependencies;

  const auto append = [&](auto &&arg) {
    if constexpr (requires { arg.expression(); }) {
      auto expr = value_expression(arg.expression());
      detail::merge_dependencies(dependencies, expr.dependencies());
      parts->push_back([expr = std::move(expr)]() {
        return detail::stringify(expr.get());
      });
    } else {
      using Value = std::decay_t<decltype(arg)>;
      parts->push_back([value = Value(std::forward<decltype(arg)>(arg))]() {
        return detail::stringify(value);
      });
    }
  };

  (append(std::forward<Args>(args)), ...);
  return Expression<std::string>(
    [parts]() {
      std::string result;
      for (const auto &part : *parts) {
        result += part();
      }
      return result;
    },
    std::move(dependencies)
  );
}

/**
 * 根据条件表达式选择两个分支值。
 * @param condition 条件输入
 * @param truthy 条件为真时的值或表达式
 * @param falsy 条件为假时的值或表达式
 */
template <typename Cond, typename Then, typename Else>
auto select(Cond &&conditionValue, Then &&truthy, Else &&falsy) {
  auto condition = detail::to_expression(std::forward<Cond>(conditionValue));
  auto onTrue = detail::to_expression(std::forward<Then>(truthy));
  auto onFalse = detail::to_expression(std::forward<Else>(falsy));
  using Result =
    std::common_type_t<typename decltype(onTrue)::ValueType, typename decltype(onFalse)::ValueType>;

  std::vector<Dependency> dependencies;
  detail::merge_dependencies(dependencies, condition.dependencies());
  detail::merge_dependencies(dependencies, onTrue.dependencies());
  detail::merge_dependencies(dependencies, onFalse.dependencies());

  return Expression<Result>(
    [condition = std::move(condition),
     onTrue = std::move(onTrue),
     onFalse = std::move(onFalse)]() -> Result {
      if (condition.get()) {
        return onTrue.get();
      }
      return onFalse.get();
    },
    std::move(dependencies)
  );
}

/** 动态样式的条件和对应值。 */
template <typename T>
struct DynamicCase {
  Expression<bool> when; // 生效条件
  T value;               // 条件成立时的值
};

/**
 * 依据一组条件依次求值动态样式，后面的命中规则覆盖前面的结果。
 * @param base 默认值
 * @param cases 按优先级排列的条件与值
 */
template <typename T>
Expression<T> dynamic_value(T base, std::initializer_list<DynamicCase<T>> cases) {
  auto rules = std::make_shared<std::vector<DynamicCase<T>>>();
  rules->reserve(cases.size());
  std::vector<Dependency> dependencies;
  for (const auto &entry : cases) {
    rules->push_back(entry);
    detail::merge_dependencies(dependencies, entry.when.dependencies());
  }

  return Expression<T>(
    [base = std::move(base), rules]() -> T {
      T result = base;
      for (const auto &rule : *rules) {
        if (rule.when.get()) {
          result = rule.value;
        }
      }
      return result;
    },
    std::move(dependencies)
  );
}

/**
 * 按非空分隔串拆分文本，保留相邻分隔符和末尾产生的空行。
 * @param text 原始文本
 * @param separator 分隔串
 * @return 按原顺序排列的子串
 */
inline std::vector<std::string>
split_text(std::string_view text, const std::string_view separator) {
  std::vector<std::string> parts;
  if (!separator.empty()) {
    for (auto pos = text.find(separator); pos != text.npos; pos = text.find(separator)) {
      parts.emplace_back(text.substr(0, pos));
      text.remove_prefix(pos + separator.size());
    }
  }
  parts.emplace_back(text);
  return parts;
}

/** 将脚本中的数组 map 转换为 C++ 向量映射。 */
template <typename T, typename F>
auto map_vector(const std::vector<T> &values, F fn) {
  using Result = std::decay_t<std::invoke_result_t<F &, const T &>>;
  std::vector<Result> result;
  result.reserve(values.size());
  for (const auto &value : values) {
    result.push_back(std::invoke(fn, value));
  }
  return result;
}

/** 调用组件事件回调，未设置回调时忽略。 */
template <typename Fn, typename... Args>
  requires std::invocable<const Fn &, Args...>
void invoke_event(const Fn &fn, Args &&...args) {
  if constexpr (requires { static_cast<bool>(fn); }) {
    if (!fn) {
      return;
    }
  }
  std::invoke(fn, std::forward<Args>(args)...);
}

/** 更新盒布局子控件间距。 */
inline void set_spacing(Widget &widget, const float value) {
  if (auto *current_layout = widget.layout<layout::Layout<Widget>>()) {
    current_layout->set_spacing(std::max(0.0f, value));
  }
}

/** 更新盒布局内容内边距。 */
inline void set_box_padding(Widget &widget, const float value) {
  if (auto *current_layout = widget.layout<layout::Layout<Widget>>()) {
    current_layout->set_padding(layout::Insets(std::max(0.0f, value)));
  }
}

/** CSS 对按钮外观的局部覆盖，未设置的字段沿用按钮当前样式。 */
struct ButtonAppearance {
  std::optional<graphics::Color> background; // 背景色
  std::optional<graphics::Color> foreground; // 前景色
  std::optional<float> radius;               // 圆角
  std::optional<float> font_size;            // 字号
  std::optional<layout::Insets> padding;     // 内容内边距

  bool operator==(const ButtonAppearance &) const = default;

  /** 将当前覆盖值应用到四种按钮状态。 */
  void apply_to(components::ButtonStyles &styles) const {
    for (auto *style : { &styles.normal, &styles.hovered, &styles.pressed, &styles.disabled }) {
      if (background) {
        style->background = *background;
      }
      if (foreground) {
        style->foreground = *foreground;
      }
      if (radius) {
        style->radius = *radius;
      }
      if (font_size) {
        style->font_size = *font_size;
      }
      if (padding) {
        style->padding = *padding;
      }
    }
  }
};

/** 将外观覆盖应用到按钮的四态样式。 */
inline void
apply_button_appearance(components::Button &button, const ButtonAppearance &appearance) {
  button.set_style_override([appearance](components::ButtonStyles &styles, const auto &) {
    appearance.apply_to(styles);
  });
}

/**
 * 同一按钮的动态样式共用一次订阅。条件共享输入时只刷新一次，外观未变时保留布局缓存。
 * @param button 接收样式的按钮
 * @param conditions 按生成顺序去重后的条件
 * @param resolve 按各字段的规则优先级计算最终覆盖值
 */
template <std::size_t N, typename Resolve>
[[nodiscard]] Scope bind_button_appearance(
  components::Button &button,
  std::array<Expression<bool>, N> conditions,
  Resolve resolve
) {
  std::vector<Dependency> dependencies;
  std::array<std::function<bool()>, N> readers;
  for (std::size_t i = 0; i < N; ++i) {
    detail::merge_dependencies(dependencies, conditions[i].dependencies());
    readers[i] = std::move(conditions[i]).reader();
  }
  Expression<ButtonAppearance> appearance(
    [readers = std::move(readers), resolve = std::move(resolve)] {
      std::array<bool, N> active;
      for (std::size_t i = 0; i < N; ++i) {
        active[i] = readers[i]();
      }
      return resolve(active);
    },
    std::move(dependencies)
  );
  return appearance.bind(
    [&button,
     previous = std::optional<ButtonAppearance> {}](const ButtonAppearance &value) mutable {
      if (previous == value) {
        return;
      }
      previous = value;
      // 从当前主题重新生成四态样式，取消某个类时不会残留旧的覆盖值。
      button.set_style_override([value](components::ButtonStyles &styles, const auto &) {
        value.apply_to(styles);
      });
    }
  );
}

/**
 * 用统一原生样式包裹子节点，返回可直接交给 dsl::custom 的创建函数。
 * @param spec 样式描述
 * @param child 子节点或创建函数
 * @param click 容器点击处理函数，空回调时保留鼠标穿透行为
 * @return 创建并挂载 StyleBox 和子节点的函数
 */
template <dsl::Buildable T>
dsl::Create style_wrap(style::Style spec, T &&child, std::function<void()> click = {}) {
  dsl::Create child_create;
  if constexpr (std::convertible_to<T, dsl::Create>) {
    child_create = dsl::Create(std::forward<T>(child));
  } else {
    child_create = std::move(child).take();
  }
  auto shared = std::make_shared<const style::Style>(std::move(spec));
  return [shared,
          click = std::move(click),
          child = std::move(child_create)](Widget &parent) mutable -> Widget * {
    auto *const box = new style::StyleBox(&parent);
    box->set_style(*shared);
    if (click) {
      box->set_on_click(click);
    }
    if (child) {
      child(*box);
    }
    return box;
  };
}

} // namespace yuri::ui::views
