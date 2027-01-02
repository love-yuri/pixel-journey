//
// yuri-ui-preview：解释经过 yuc 校验的 UI IR，用原生控件和渲染器显示，
// 支持本地 IPC 热更新、状态保留、源码错误提示和离屏快照。
//

export module yuri.preview;

import std;
import yuri.core;
import yuri.graphics;
import yuri.ui;
import yuri.ui.views;
import yuri.application;
import yuri.preview.json;
import yuri.preview.ipc;

namespace yuri::preview {

using ui::Widget; // 控件基类

// ----------------------------------------------------------------------------
// 运行期值
// ----------------------------------------------------------------------------

/** 预览解释器使用的动态值。 */
struct Value {
  /** 值类型。 */
  enum class Kind : unsigned char { Null, Bool, Number, String, Array, Object };

  Kind kind = Kind::Null;                            // 值类型
  bool boolean = false;                              // 布尔值
  double number = 0.0;                               // 数字
  std::string string;                                // 字符串
  std::vector<Value> array;                          // 数组
  std::vector<std::pair<std::string, Value>> object; // 对象字段

  /** 是否为空值。 */
  [[nodiscard]] bool is_null() const noexcept {
    return kind == Kind::Null;
  }

  /** 空值。 */
  static Value null() {
    return {};
  }

  /** 布尔值。 */
  static Value from_bool(const bool value) {
    Value result;
    result.kind = Kind::Bool;
    result.boolean = value;
    return result;
  }

  /** 数字。 */
  static Value from_number(const double value) {
    Value result;
    result.kind = Kind::Number;
    result.number = value;
    return result;
  }

  /** 字符串。 */
  static Value from_string(std::string value) {
    Value result;
    result.kind = Kind::String;
    result.string = std::move(value);
    return result;
  }

  /** 数组。 */
  static Value from_array(std::vector<Value> values) {
    Value result;
    result.kind = Kind::Array;
    result.array = std::move(values);
    return result;
  }

  /** 对象。 */
  static Value from_object(std::vector<std::pair<std::string, Value>> fields) {
    Value result;
    result.kind = Kind::Object;
    result.object = std::move(fields);
    return result;
  }

  /** 按字段名查找对象成员。 */
  [[nodiscard]] const Value *find(const std::string_view key) const noexcept {
    if (kind != Kind::Object) {
      return nullptr;
    }
    for (const auto &[name, field] : object) {
      if (name == key) {
        return &field;
      }
    }
    return nullptr;
  }

  /** 写入对象字段，存在则覆盖。 */
  void set_field(const std::string &key, Value value) {
    if (kind != Kind::Object) {
      kind = Kind::Object;
      object.clear();
    }
    for (auto &[name, field] : object) {
      if (name == key) {
        field = std::move(value);
        return;
      }
    }
    object.emplace_back(key, std::move(value));
  }

  /** 比较两个值，对象按字段名比较。 */
  [[nodiscard]] bool equals(const Value &other) const {
    if (kind != other.kind) {
      return false;
    }
    switch (kind) {
      case Kind::Null: return true;
      case Kind::Bool: return boolean == other.boolean;
      case Kind::Number:
        return number == other.number || (std::isnan(number) && std::isnan(other.number));
      case Kind::String: return string == other.string;
      case Kind::Array:
        if (array.size() != other.array.size()) {
          return false;
        }
        for (std::size_t i = 0; i < array.size(); i++) {
          if (!array[i].equals(other.array[i])) {
            return false;
          }
        }
        return true;
      case Kind::Object:
        if (object.size() != other.object.size()) {
          return false;
        }
        for (const auto &[key, value] : object) {
          const auto *const found = other.find(key);
          if (!found || !found->equals(value)) {
            return false;
          }
        }
        return true;
    }
    return false;
  }
};

/** 把值转成文本，供插值和日志使用。 */
std::string stringify(const Value &value) {
  switch (value.kind) {
    case Value::Kind::Null: return "null";
    case Value::Kind::Bool: return value.boolean ? "true" : "false";
    case Value::Kind::Number: {
      if (
        std::isfinite(value.number) && value.number == std::trunc(value.number)
        && std::abs(value.number) < 1e15
      ) {
        return std::format("{}", static_cast<long long>(value.number));
      }
      return std::format("{}", value.number);
    }
    case Value::Kind::String: return value.string;
    case Value::Kind::Array: {
      std::string out = "[";
      for (std::size_t i = 0; i < value.array.size(); i++) {
        if (i) {
          out += ", ";
        }
        out += stringify(value.array[i]);
      }
      out += "]";
      return out;
    }
    case Value::Kind::Object: {
      std::string out = "{";
      for (std::size_t i = 0; i < value.object.size(); i++) {
        if (i) {
          out += ", ";
        }
        out += value.object[i].first + ": " + stringify(value.object[i].second);
      }
      out += "}";
      return out;
    }
  }
  return "";
}

/** 从 JSON 值构造运行期值。 */
Value value_from_json(const Json &json) {
  switch (json.kind()) {
    case Json::Kind::Null: return Value::null();
    case Json::Kind::Bool: return Value::from_bool(json.boolean());
    case Json::Kind::Number: return Value::from_number(json.number());
    case Json::Kind::String: return Value::from_string(json.string());
    case Json::Kind::Array: {
      std::vector<Value> items;
      items.reserve(json.size());
      for (const auto &item : json.array()) {
        items.push_back(value_from_json(item));
      }
      return Value::from_array(std::move(items));
    }
    case Json::Kind::Object: {
      std::vector<std::pair<std::string, Value>> fields;
      for (const auto &[key, item] : json.object()) {
        fields.emplace_back(key, value_from_json(item));
      }
      return Value::from_object(std::move(fields));
    }
  }
  return Value::null();
}

/** 真假判断。 */
bool truthy(const Value &value) {
  switch (value.kind) {
    case Value::Kind::Null: return false;
    case Value::Kind::Bool: return value.boolean;
    case Value::Kind::Number: return value.number != 0.0;
    case Value::Kind::String: return !value.string.empty();
    case Value::Kind::Array: return !value.array.empty();
    case Value::Kind::Object: return !value.object.empty();
  }
  return false;
}

/** 数字转换。 */
double as_number(const Value &value) {
  if (value.kind == Value::Kind::Number) {
    return value.number;
  }
  if (value.kind == Value::Kind::Bool) {
    return value.boolean ? 1.0 : 0.0;
  }
  return 0.0;
}

// ----------------------------------------------------------------------------
// 响应式单元、计算属性与副作用
// ----------------------------------------------------------------------------

struct Cell;
struct ReactiveEffect;
struct Env;
struct ComponentInstance;
struct PreviewContext;
struct EffectGroup;

thread_local std::vector<std::vector<std::shared_ptr<Cell>> *> track_stack; // 当前求值收集栈

void track_cell(const std::shared_ptr<Cell> &cell);

/** 响应式单元，可写状态或由表达式派生的计算值。 */
struct Cell : std::enable_shared_from_this<Cell> {
  Value value;                                                    // 当前值
  std::function<Value()> compute;                                 // 计算函数，空表示可写状态
  bool computed = false;                                          // 是否为计算单元
  bool refreshing = false;                                        // 防止计算重入
  std::vector<std::weak_ptr<Cell>> dependents;                    // 依赖本单元的计算单元
  std::vector<std::shared_ptr<Cell>> dependencies;                // 本计算单元依赖的单元
  std::map<std::uint64_t, std::weak_ptr<ReactiveEffect>> effects; // 订阅本单元的效果

  /** 读取值并记录依赖。 */
  Value get() {
    track_cell(shared_from_this());
    return value;
  }

  /** 写入值并通知订阅者。 */
  void set(Value next) {
    if (computed) {
      return;
    }
    if (value.equals(next)) {
      return;
    }
    value = std::move(next);
    notify();
  }

  /** 重新计算派生值。 */
  void refresh();

  /** 通知所有效果和派生单元。 */
  void notify();

  /** 添加派生依赖。 */
  void add_dependent(const std::weak_ptr<Cell> &dependent) {
    dependents.push_back(dependent);
  }

  /** 移除派生依赖。 */
  void remove_dependent(const Cell *dependent) {
    std::erase_if(dependents, [dependent](const std::weak_ptr<Cell> &item) {
      const auto locked = item.lock();
      return !locked || locked.get() == dependent;
    });
  }

  /** 添加效果订阅。 */
  void add_effect(const std::uint64_t id, const std::weak_ptr<ReactiveEffect> &effect) {
    effects[id] = effect;
  }

  /** 移除效果订阅。 */
  void remove_effect(const std::uint64_t id) {
    effects.erase(id);
  }
};

void track_cell(const std::shared_ptr<Cell> &cell) {
  if (!track_stack.empty() && track_stack.back() != nullptr) {
    track_stack.back()->push_back(cell);
  }
}

// ----------------------------------------------------------------------------
// 组件实例、函数环境、表达式求值
// ----------------------------------------------------------------------------

/** 表达式求值环境，保存 v-for 行变量和函数局部变量。 */
struct Env : std::enable_shared_from_this<Env> {
  ComponentInstance *instance = nullptr; // 所属组件实例
  std::shared_ptr<Env> parent;           // 外层作用域
  std::map<std::string, Value> locals;   // 当前作用域局部变量
  std::vector<Value> event_args;         // 当前事件回调参数

  /** 查找局部变量。 */
  [[nodiscard]] Value *find_local(const std::string_view name) {
    if (const auto it = locals.find(std::string(name)); it != locals.end()) {
      return &it->second;
    }
    return parent ? parent->find_local(name) : nullptr;
  }

  /** 查找事件参数。 */
  [[nodiscard]] const Value *find_event_arg(const std::size_t index) const {
    if (index < event_args.size()) {
      return &event_args[index];
    }
    return parent ? parent->find_event_arg(index) : nullptr;
  }
};

struct PreviewContext;
struct Builder;

// 前向声明
Value eval_expr(const Json &expr, const std::shared_ptr<Env> &env, PreviewContext &ctx);
Value call_function(
  ComponentInstance &instance,
  const std::string &name,
  const std::vector<Value> &args
);
void exec_stmts(
  const Json &stmts,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx,
  Value &returned,
  bool &has_return
);

/** 组件实例，保存状态单元、只读 props 和各种句柄。 */
struct ComponentInstance {
  PreviewContext *ctx = nullptr;                       // 所属预览上下文
  std::shared_ptr<Json> block;                         // 组件 IR 块
  std::string pathKey;                                 // 稳定实例路径，用于热更新保留状态
  std::shared_ptr<Env> baseEnv;                        // 组件作用域
  std::map<std::string, std::shared_ptr<Cell>> states; // 本地 ref 状态
  std::map<std::string, std::shared_ptr<Cell>> props;  // 只读 props
  std::map<std::string, std::function<void(const std::vector<Value> &)>> emitHandlers; // emit 回调
};

/** 订阅状态变化并重新执行回调的副作用。 */
struct ReactiveEffect : std::enable_shared_from_this<ReactiveEffect> {
  std::uint64_t id = 0;                    // 全局唯一编号
  bool disposed = false;                   // 是否已释放
  bool running = false;                    // 是否正在执行
  bool pending = false;                    // 执行期间又有触发
  std::function<void()> apply;             // 更新控件的回调
  std::vector<std::shared_ptr<Cell>> deps; // 当前订阅的单元

  /** 执行或排队执行。 */
  void trigger() {
    evaluate();
  }

  /** 执行回调并更新订阅列表。 */
  void evaluate();

  /** 断开全部订阅。 */
  void dispose() {
    disposed = true;
    detach();
    std::vector<std::shared_ptr<Cell>>().swap(deps);
  }

  /** 从旧单元断开。 */
  void detach() {
    for (const auto &cell : deps) {
      cell->remove_effect(id);
    }
    deps.clear();
  }
};

/** 一组效果，清空时统一释放。 */
struct EffectGroup {
  std::vector<std::shared_ptr<ReactiveEffect>> effects; // 持有的效果

  /** 释放组内全部效果。 */
  void clear() {
    for (const auto &effect : effects) {
      if (effect) {
        effect->dispose();
      }
    }
    effects.clear();
  }
};

void Cell::notify() {
  std::vector<std::shared_ptr<ReactiveEffect>> live_effects;
  for (auto it = effects.begin(); it != effects.end();) {
    if (auto effect = it->second.lock()) {
      live_effects.push_back(std::move(effect));
      ++it;
    } else {
      it = effects.erase(it);
    }
  }
  for (const auto &effect : live_effects) {
    if (!effect->disposed) {
      effect->trigger();
    }
  }
  std::vector<std::shared_ptr<Cell>> live_dependents;
  for (auto it = dependents.begin(); it != dependents.end();) {
    if (auto dependent = it->lock()) {
      live_dependents.push_back(std::move(dependent));
      ++it;
    } else {
      it = dependents.erase(it);
    }
  }
  for (const auto &dependent : live_dependents) {
    if (!dependent->refreshing) {
      dependent->refresh();
    }
  }
}

void Cell::refresh() {
  if (!compute || refreshing) {
    return;
  }
  refreshing = true;
  std::vector<std::shared_ptr<Cell>> collected;
  Value next;
  track_stack.push_back(&collected);
  try {
    next = compute();
  } catch (const std::exception &error) {
    track_stack.pop_back();
    refreshing = false;
    std::cerr << "[preview] 计算属性异常：" << error.what() << "\n";
    return;
  }
  track_stack.pop_back();
  refreshing = false;

  std::set<const Cell *> next_set;
  std::vector<std::shared_ptr<Cell>> next_deps;
  for (const auto &cell : collected) {
    if (cell.get() != this && next_set.insert(cell.get()).second) {
      next_deps.push_back(cell);
    }
  }
  std::set<const Cell *> old_set;
  for (const auto &cell : dependencies) {
    old_set.insert(cell.get());
  }
  for (const auto &cell : dependencies) {
    if (!next_set.contains(cell.get())) {
      cell->remove_dependent(this);
    }
  }
  for (const auto &cell : next_deps) {
    if (!old_set.contains(cell.get())) {
      cell->add_dependent(weak_from_this());
    }
  }
  dependencies = std::move(next_deps);
  if (!value.equals(next)) {
    value = std::move(next);
    notify();
  }
}

void ReactiveEffect::evaluate() {
  if (disposed) {
    return;
  }
  if (running) {
    pending = true;
    return;
  }
  running = true;
  do {
    pending = false;
    detach();
    std::vector<std::shared_ptr<Cell>> collected;
    track_stack.push_back(&collected);
    try {
      apply();
    } catch (const std::exception &error) {
      std::cerr << "[preview] 界面更新异常：" << error.what() << "\n";
    } catch (...) {
      std::cerr << "[preview] 界面更新发生未知异常\n";
    }
    track_stack.pop_back();
    std::set<const Cell *> seen;
    for (const auto &cell : collected) {
      if (seen.insert(cell.get()).second) {
        cell->add_effect(id, weak_from_this());
        deps.push_back(cell);
      }
    }
  } while (pending && !disposed);
  running = false;
}

/** 创建一个计算单元。 */
std::shared_ptr<Cell> make_computed(std::function<Value()> fn) {
  auto cell = std::make_shared<Cell>();
  cell->computed = true;
  cell->compute = std::move(fn);
  std::vector<std::shared_ptr<Cell>> collected;
  track_stack.push_back(&collected);
  try {
    cell->value = cell->compute();
  } catch (const std::exception &error) {
    track_stack.pop_back();
    std::cerr << "[preview] 初始化计算属性异常：" << error.what() << "\n";
    return cell;
  }
  track_stack.pop_back();
  std::set<const Cell *> seen;
  for (const auto &dep : collected) {
    if (dep.get() != cell.get() && seen.insert(dep.get()).second) {
      dep->add_dependent(cell);
      cell->dependencies.push_back(dep);
    }
  }
  return cell;
}

/** 常量单元。 */
std::shared_ptr<Cell> make_constant(Value value) {
  auto cell = std::make_shared<Cell>();
  cell->value = std::move(value);
  return cell;
}

/** 保存跨重建的组件状态。 */
struct SavedState {
  std::string typeSignature; // 类型签名
  Value value;               // 状态值
};

/** 全局预览上下文：IR 块、原生模拟状态、状态快照和效果组。 */
struct PreviewContext {
  std::map<std::string, std::shared_ptr<Json>> blocks;                  // 组件 id -> IR 块
  std::string rootId;                                                   // 当前根组件 id
  int build = 0;                                                        // 当前构建号
  Json metadata;                                                        // 元数据
  bool hasMetadata = false;                                             // 是否加载了元数据
  std::map<std::string, std::shared_ptr<Cell>> appCells;                // 模块状态
  std::map<std::string, std::map<std::string, SavedState>> savedStates; // 实例路径 -> 状态快照
  std::vector<std::shared_ptr<ComponentInstance>> activeInstances;      // 当前树的组件实例
  std::vector<std::shared_ptr<EffectGroup>> groups;                     // 当前树的全部效果组
  std::uint64_t next_effect_id = 0;                                     // 效果编号
  std::function<void()> requestRedraw;                                  // 请求窗口重绘
  bool verbose = false;                                                 // 是否打印事件日志到 stdout

  /** 加载元数据。 */
  void load_metadata(const std::string &path) {
    std::ifstream file(path);
    if (!file) {
      return;
    }
    std::string content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    try {
      metadata = Json::parse(content);
      hasMetadata = true;
    } catch (const std::exception &error) {
      std::cerr << "[preview] 元数据解析失败：" << error.what() << "\n";
    }
  }

  /** 新建一个效果组并登记到上下文。 */
  std::shared_ptr<EffectGroup> new_group() {
    auto group = std::make_shared<EffectGroup>();
    groups.push_back(group);
    return group;
  }

  /** 在指定组内创建并立即执行副作用。 */
  void add_effect(const std::shared_ptr<EffectGroup> &group, std::function<void()> apply) {
    auto effect = std::make_shared<ReactiveEffect>();
    effect->id = ++next_effect_id;
    effect->apply = std::move(apply);
    group->effects.push_back(effect);
    effect->evaluate();
  }

  /** 释放当前树的全部效果。 */
  void clear_effects() {
    for (const auto &group : groups) {
      if (group) {
        group->clear();
      }
    }
    groups.clear();
  }

  /** 记录当前组件实例状态到快照。 */
  void snapshot_instances() {
    for (const auto &instance : activeInstances) {
      if (!instance) {
        continue;
      }
      auto &entry = savedStates[instance->pathKey];
      const auto &states = instance->block->at("states").array();
      for (const auto &state : states) {
        const std::string name = state.get_string("name");
        const auto it = instance->states.find(name);
        if (it == instance->states.end()) {
          continue;
        }
        entry[name] = SavedState { state.at("type").dump(), it->second->value };
      }
    }
    activeInstances.clear();
  }

  /** 响应式读取全局模块状态。 */
  std::shared_ptr<Cell> app_cell(const std::string &module, const std::string &name) {
    const std::string key = module + "::" + name;
    if (const auto it = appCells.find(key); it != appCells.end()) {
      return it->second;
    }
    Value initial = Value::null();
    if (hasMetadata) {
      const auto &exportInfo = metadata.at("modules").at(module).at("exports").at(name);
      const auto &preview = exportInfo.at("preview");
      if (preview.find("initial")) {
        initial = value_from_json(preview.at("initial"));
      }
    }
    if (initial.is_null()) {
      const auto &type =
        hasMetadata ? metadata.at("modules").at(module).at("exports").at(name).get_string("type") :
                      std::string();
      if (type == "boolean") {
        initial = Value::from_bool(false);
      } else if (type == "number") {
        initial = Value::from_number(0.0);
      } else if (type == "string") {
        initial = Value::from_string("");
      }
    }
    auto cell = make_constant(std::move(initial));
    appCells[key] = cell;
    return cell;
  }

  /** 执行元数据登记的命令预览动作。 */
  Value
  run_command(const std::string &module, const std::string &name, const std::vector<Value> &args) {
    if (hasMetadata) {
      const auto &actions =
        metadata.at("modules").at(module).at("exports").at(name).at("preview").at("actions");
      if (actions.is_array()) {
        for (const auto &action : actions.array()) {
          const std::string type = action.get_string("type");
          if (type == "copyText") {
            // 预览仅模拟复制，避免预览中的脚本改写用户的剪贴板。
            const bool valid = !args.empty() && args.front().kind == Value::Kind::String;
            if (valid) {
              log_event("已模拟复制文本");
            }
            return Value::from_bool(valid);
          }
          const std::string target = action.get_string("name");
          auto cell = app_cell(module, target);
          if (type == "toggleState") {
            cell->set(Value::from_bool(!truthy(cell->get())));
          } else if (type == "setState") {
            const auto &raw = action.at("value");
            Value value = Value::null();
            if (raw.is_string()) {
              const std::string text = raw.string();
              if (text.starts_with("arg") && text.size() > 3) {
                const std::size_t index = static_cast<std::size_t>(std::stoul(text.substr(3)));
                if (index < args.size()) {
                  value = args[index];
                }
              } else {
                value = Value::from_string(text);
              }
            } else {
              value = value_from_json(raw);
            }
            if (cell->get().kind == Value::Kind::Number) {
              value = Value::from_number(as_number(value));
            }
            cell->set(std::move(value));
          }
        }
      }
    }
    return Value::null();
  }

  /** 打印事件日志。 */
  void log_event(const std::string &text) {
    const std::string line = std::format("[event] {}", text);
    std::cerr << line << "\n";
    if (verbose) {
      std::cout << line << "\n";
    }
  }

  /** 打印错误信息。 */
  void log_error(const std::string &text) {
    std::cerr << std::format("[preview] {}\n", text);
  }

  /** 按类型 JSON 生成默认值。 */
  Value default_value(const Json &type) {
    const std::string kind = type.get_string("kind");
    if (kind == "number") {
      return Value::from_number(0.0);
    }
    if (kind == "string") {
      return Value::from_string("");
    }
    if (kind == "boolean") {
      return Value::from_bool(false);
    }
    if (kind == "array") {
      return Value::from_array({});
    }
    if (kind == "object") {
      return Value::from_object({});
    }
    return Value::null();
  }
};

std::shared_ptr<Cell>
ref_target_cell(ComponentInstance &instance, const Json &target, PreviewContext &ctx);

/** 调用组件脚本函数。 */
Value call_function(
  ComponentInstance &instance,
  const std::string &name,
  const std::vector<Value> &args
) {
  const auto &functions = instance.block->at("functions").array();
  const Json *found = nullptr;
  for (const auto &fn : functions) {
    if (fn.get_string("name") == name) {
      found = &fn;
      break;
    }
  }
  if (!found) {
    instance.ctx->log_error(std::format("找不到脚本函数 {}", name));
    return Value::null();
  }
  auto env = std::make_shared<Env>();
  env->instance = &instance;
  env->parent = instance.baseEnv;
  const auto &params = found->at("params").array();
  for (std::size_t i = 0; i < params.size(); i++) {
    const std::string pname = params[i].get_string("name");
    env->locals[pname] = i < args.size() ? args[i] : Value::null();
  }
  Value returned = Value::null();
  bool has_return = false;
  exec_stmts(found->at("body"), env, *instance.ctx, returned, has_return);
  return returned;
}

Value eval_expr(const Json &expr, const std::shared_ptr<Env> &env, PreviewContext &ctx) {
  const std::string k = expr.get_string("k");
  if (k == "literal") {
    return value_from_json(expr.at("value"));
  }
  if (k == "ref") {
    const std::string name = expr.get_string("name");
    if (const auto it = env->instance->states.find(name); it != env->instance->states.end()) {
      return it->second->get();
    }
    return Value::null();
  }
  if (k == "propRef") {
    const std::string name = expr.get_string("name");
    if (const auto it = env->instance->props.find(name); it != env->instance->props.end()) {
      return it->second->get();
    }
    return Value::null();
  }
  if (k == "darkScheme") {
    return Value::from_bool(yuri::ui::theme::theme().dark);
  }
  if (k == "appState") {
    return ctx.app_cell(expr.get_string("module"), expr.get_string("name"))->get();
  }
  if (k == "local") {
    const std::string name = expr.get_string("name");
    if (Value *found = env->find_local(name)) {
      return *found;
    }
    return Value::null();
  }
  if (k == "member") {
    const Value object = eval_expr(expr.at("object"), env, ctx);
    const std::string property = expr.get_string("property");
    if (property == "length") {
      if (object.kind == Value::Kind::Array) {
        return Value::from_number(static_cast<double>(object.array.size()));
      }
      if (object.kind == Value::Kind::String) {
        return Value::from_number(static_cast<double>(object.string.size()));
      }
      return Value::from_number(0);
    }
    if (const Value *field = object.find(property)) {
      return *field;
    }
    return Value::null();
  }
  if (k == "index") {
    const Value object = eval_expr(expr.at("object"), env, ctx);
    const double index = as_number(eval_expr(expr.at("index"), env, ctx));
    if (
      object.kind == Value::Kind::Array && index >= 0
      && static_cast<std::size_t>(index) < object.array.size()
    ) {
      return object.array[static_cast<std::size_t>(index)];
    }
    return Value::null();
  }
  if (k == "unary") {
    const std::string op = expr.get_string("op");
    const Value arg = eval_expr(expr.at("arg"), env, ctx);
    if (op == "!") {
      return Value::from_bool(!truthy(arg));
    }
    if (op == "-") {
      return Value::from_number(-as_number(arg));
    }
    if (op == "+") {
      return Value::from_number(as_number(arg));
    }
    return Value::null();
  }
  if (k == "logical") {
    const std::string op = expr.get_string("op");
    const bool left = truthy(eval_expr(expr.at("left"), env, ctx));
    if (op == "&&") {
      if (!left) {
        return Value::from_bool(false);
      }
      return Value::from_bool(truthy(eval_expr(expr.at("right"), env, ctx)));
    }
    if (left) {
      return Value::from_bool(true);
    }
    return Value::from_bool(truthy(eval_expr(expr.at("right"), env, ctx)));
  }
  if (k == "binary") {
    const std::string op = expr.get_string("op");
    const Value left = eval_expr(expr.at("left"), env, ctx);
    const Value right = eval_expr(expr.at("right"), env, ctx);
    if (op == "==") {
      return Value::from_bool(left.equals(right));
    }
    if (op == "!=") {
      return Value::from_bool(!left.equals(right));
    }
    if (op == "<" || op == "<=" || op == ">" || op == ">=") {
      const double a = as_number(left);
      const double b = as_number(right);
      if (op == "<") {
        return Value::from_bool(a < b);
      }
      if (op == "<=") {
        return Value::from_bool(a <= b);
      }
      if (op == ">") {
        return Value::from_bool(a > b);
      }
      return Value::from_bool(a >= b);
    }
    if (op == "+" && (left.kind == Value::Kind::String || right.kind == Value::Kind::String)) {
      return Value::from_string(stringify(left) + stringify(right));
    }
    const double a = as_number(left);
    const double b = as_number(right);
    if (op == "+") {
      return Value::from_number(a + b);
    }
    if (op == "-") {
      return Value::from_number(a - b);
    }
    if (op == "*") {
      return Value::from_number(a * b);
    }
    if (op == "/") {
      return Value::from_number(b == 0.0 ? 0.0 : a / b);
    }
    if (op == "%") {
      return Value::from_number(std::fmod(a, b));
    }
    return Value::null();
  }
  if (k == "cond") {
    const bool test = truthy(eval_expr(expr.at("test"), env, ctx));
    return eval_expr(test ? expr.at("then") : expr.at("else"), env, ctx);
  }
  if (k == "template") {
    std::string out;
    for (const auto &part : expr.at("parts").array()) {
      if (part.is_string()) {
        out += part.string();
      } else {
        out += stringify(eval_expr(part, env, ctx));
      }
    }
    return Value::from_string(std::move(out));
  }
  if (k == "call") {
    const auto &call = expr.at("call");
    const std::string kind = call.get_string("kind");
    std::vector<Value> args;
    for (const auto &arg : expr.at("args").array()) {
      args.push_back(eval_expr(arg, env, ctx));
    }
    if (kind == "localFunction") {
      return call_function(*env->instance, call.get_string("name"), args);
    }
    if (kind == "emit") {
      const std::string emitName = call.get_string("emitName");
      if (
        const auto it = env->instance->emitHandlers.find(emitName);
        it != env->instance->emitHandlers.end() && it->second
      ) {
        it->second(args);
      } else {
        std::string text = emitName + "(";
        for (std::size_t i = 0; i < args.size(); i++) {
          if (i) {
            text += ", ";
          }
          text += stringify(args[i]);
        }
        text += ")";
        ctx.log_event(text);
      }
      return Value::null();
    }
    if (kind == "command") {
      return ctx.run_command(call.get_string("module"), call.get_string("name"), args);
    }
    if (kind == "split" && args.size() == 2) {
      std::vector<Value> parts;
      for (auto &part : ui::views::split_text(stringify(args[0]), stringify(args[1]))) {
        parts.push_back(Value::from_string(std::move(part)));
      }
      return Value::from_array(std::move(parts));
    }
    return Value::null();
  }
  if (k == "object") {
    Value object = Value::from_object({});
    if (const auto *const spread = expr.find("spread")) {
      const Value base = eval_expr(*spread, env, ctx);
      if (base.kind == Value::Kind::Object) {
        object = base;
      }
    }
    for (const auto &field : expr.at("fields").array()) {
      const std::string key = field.get_string("key");
      object.set_field(key, eval_expr(field.at("value"), env, ctx));
    }
    return object;
  }
  if (k == "array") {
    std::vector<Value> items;
    for (const auto &item : expr.at("items").array()) {
      items.push_back(eval_expr(item, env, ctx));
    }
    return Value::from_array(std::move(items));
  }
  if (k == "map") {
    const Value source = eval_expr(expr.at("source"), env, ctx);
    std::vector<Value> result;
    if (source.kind == Value::Kind::Array) {
      for (const auto &item : source.array) {
        auto child = std::make_shared<Env>();
        child->instance = env->instance;
        child->parent = env;
        child->locals[expr.get_string("param")] = item;
        result.push_back(eval_expr(expr.at("body"), child, ctx));
      }
    }
    return Value::from_array(std::move(result));
  }
  if (k == "modelUpdate") {
    auto cell = ref_target_cell(*env->instance, expr.at("target"), ctx);
    if (cell) {
      const std::size_t index = static_cast<std::size_t>(expr.get_number("argIndex", 0));
      const Value *arg = env->find_event_arg(index);
      Value next = arg ? *arg : Value::null();
      if (cell->value.kind == Value::Kind::Number) {
        next = Value::from_number(as_number(next));
      } else if (cell->value.kind == Value::Kind::Bool) {
        next = Value::from_bool(truthy(next));
      } else if (cell->value.kind == Value::Kind::String) {
        next = Value::from_string(stringify(next));
      }
      cell->set(std::move(next));
    }
    return Value::null();
  }
  ctx.log_error(std::format("无法解释的表达式类型 {}", k));
  return Value::null();
}

std::shared_ptr<Cell>
ref_target_cell(ComponentInstance &instance, const Json &target, PreviewContext &ctx) {
  const std::string kind = target.get_string("kind");
  const std::string name = target.get_string("name");
  if (kind == "ref") {
    if (const auto it = instance.states.find(name); it != instance.states.end()) {
      return it->second;
    }
  } else if (kind == "propRef") {
    if (const auto it = instance.props.find(name); it != instance.props.end()) {
      return it->second;
    }
  } else if (kind == "appState") {
    return ctx.app_cell(target.get_string("module"), name);
  }
  return nullptr;
}

void exec_stmt(
  const Json &stmt,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx,
  Value &returned,
  bool &has_return
) {
  const std::string k = stmt.get_string("k");
  if (k == "setRef") {
    auto cell = ref_target_cell(*env->instance, stmt.at("target"), ctx);
    if (cell) {
      cell->set(eval_expr(stmt.at("value"), env, ctx));
    }
    return;
  }
  if (k == "updateRef") {
    auto cell = ref_target_cell(*env->instance, stmt.at("target"), ctx);
    if (cell) {
      const double next = as_number(cell->get()) + stmt.get_number("delta");
      cell->set(Value::from_number(next));
    }
    return;
  }
  if (k == "exprStmt") {
    eval_expr(stmt.at("value"), env, ctx);
    return;
  }
  if (k == "if") {
    const bool test = truthy(eval_expr(stmt.at("test"), env, ctx));
    if (test) {
      exec_stmts(stmt.at("then"), env, ctx, returned, has_return);
    } else {
      const auto *const else_stmts = stmt.find("else");
      if (else_stmts && else_stmts->is_array()) {
        exec_stmts(*else_stmts, env, ctx, returned, has_return);
      }
    }
    return;
  }
  if (k == "return") {
    has_return = true;
    const auto *const value = stmt.find("value");
    returned = value ? eval_expr(*value, env, ctx) : Value::null();
    return;
  }
  if (k == "localConst") {
    env->locals[stmt.get_string("name")] = eval_expr(stmt.at("value"), env, ctx);
    return;
  }
  ctx.log_error(std::format("无法解释的语句类型 {}", k));
}

void exec_stmts(
  const Json &stmts,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx,
  Value &returned,
  bool &has_return
) {
  if (!stmts.is_array()) {
    return;
  }
  for (const auto &stmt : stmts.array()) {
    exec_stmt(stmt, env, ctx, returned, has_return);
    if (has_return) {
      return;
    }
  }
}

// ----------------------------------------------------------------------------
// 样式与控件构建
// ----------------------------------------------------------------------------

struct Insets {
  float left = 0.f;
  float top = 0.f;
  float right = 0.f;
  float bottom = 0.f;
  bool operator==(const Insets &) const = default;
};

struct WidgetSnapshot {
  std::optional<float> width, height, minWidth, maxWidth, minHeight, maxHeight, flex;
  std::optional<Insets> margin, padding;
  bool enabled = true;
  bool visible = true;
  std::optional<std::string> valign, halign;
  std::optional<std::uint32_t> background, foreground, color;
  std::optional<float> fontSize, gap, radius;
  std::optional<float> letterSpacing;
  std::optional<std::string> fontWeight;
  std::optional<std::string> text;
  std::optional<std::string> role;
  std::optional<std::string> resetKey;
  bool operator==(const WidgetSnapshot &) const = default;
};

std::optional<float> read_attr_number(
  const Json &node,
  const std::string_view name,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx
) {
  const auto *const attr = node.at("attrs").find(name);
  if (!attr) {
    return std::nullopt;
  }
  if (const auto *const stat = attr->find("static"); stat && !stat->is_null()) {
    if (stat->is_number()) {
      return static_cast<float>(stat->number());
    }
    if (stat->is_bool()) {
      return stat->boolean() ? 1.f : 0.f;
    }
  }
  if (const auto *const expr = attr->find("expr")) {
    const Value value = eval_expr(*expr, env, ctx);
    if (value.kind == Value::Kind::Number) {
      return static_cast<float>(value.number);
    }
    if (value.kind == Value::Kind::Bool) {
      return value.boolean ? 1.f : 0.f;
    }
  }
  return std::nullopt;
}

std::optional<bool> read_attr_bool(
  const Json &node,
  const std::string_view name,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx
) {
  const auto *const attr = node.at("attrs").find(name);
  if (!attr) {
    return std::nullopt;
  }
  if (const auto *const stat = attr->find("static"); stat && !stat->is_null()) {
    if (stat->is_bool()) {
      return stat->boolean();
    }
    if (stat->is_number()) {
      return stat->number() != 0;
    }
  }
  if (const auto *const expr = attr->find("expr")) {
    return truthy(eval_expr(*expr, env, ctx));
  }
  return std::nullopt;
}

std::optional<std::string> read_attr_string(
  const Json &node,
  const std::string_view name,
  const std::shared_ptr<Env> &env,
  PreviewContext &ctx
) {
  const auto *const attr = node.at("attrs").find(name);
  if (!attr) {
    return std::nullopt;
  }
  if (
    const auto *const stat = attr->find("static");
    stat && (stat->is_string() || stat->is_number() || stat->is_bool())
  ) {
    if (stat->is_string()) {
      return stat->string();
    }
    if (stat->is_bool()) {
      return std::string(stat->boolean() ? "true" : "false");
    }
    return std::format("{}", stat->number());
  }
  if (const auto *const expr = attr->find("expr")) {
    const Value value = eval_expr(*expr, env, ctx);
    if (value.kind != Value::Kind::Null) {
      return stringify(value);
    }
  }
  return std::nullopt;
}

std::uint32_t parse_color_text(const std::string_view raw) {
  std::string text(raw);
  std::erase_if(text, [](const char ch) {
    return std::isspace(static_cast<unsigned char>(ch)) != 0;
  });
  if (text == "transparent") {
    return 0;
  }
  if (!text.empty() && text[0] == '#') {
    const std::string hex = text.substr(1);
    const auto parse = [](const std::string &part) -> std::uint32_t {
      return static_cast<std::uint32_t>(std::stoul(part, nullptr, 16));
    };
    try {
      if (hex.size() == 3) {
        const std::string r(2, hex[0]);
        const std::string g(2, hex[1]);
        const std::string b(2, hex[2]);
        return 0xff000000u | (parse(r) << 16u) | (parse(g) << 8u) | parse(b);
      }
      if (hex.size() == 4) {
        const std::string r(2, hex[0]);
        const std::string g(2, hex[1]);
        const std::string b(2, hex[2]);
        const std::string a(2, hex[3]);
        return (parse(a) << 24u) | (parse(r) << 16u) | (parse(g) << 8u) | parse(b);
      }
      if (hex.size() == 6) {
        return 0xff000000u | parse(hex);
      }
      if (hex.size() == 8) {
        const std::string rgb = hex.substr(0, 6);
        const std::string a = hex.substr(6, 2);
        return (parse(a) << 24u) | parse(rgb);
      }
    } catch (...) {
      return 0xff000000u;
    }
  }
  if (text == "white") {
    return 0xffffffffu;
  }
  if (text == "black") {
    return 0xff000000u;
  }
  return 0xff000000u;
}

WidgetSnapshot
compute_snapshot(const Json &node, const std::shared_ptr<Env> &env, PreviewContext &ctx) {
  WidgetSnapshot snap;
  const auto &style = node.at("style");
  const auto &base = style.at("base");
  const auto &dyn = style.at("dynamic");
  const auto base_num = [&base](const std::string_view key) -> std::optional<float> {
    const auto *const value = base.find(key);
    if (value && value->is_number()) {
      return static_cast<float>(value->number());
    }
    return std::nullopt;
  };
  const auto base_color = [&base](const std::string_view key) -> std::optional<std::uint32_t> {
    const auto *const value = base.find(key);
    if (value && value->is_number()) {
      return static_cast<std::uint32_t>(value->number());
    }
    return std::nullopt;
  };
  const auto base_insets = [&base](const std::string_view key) -> std::optional<Insets> {
    const auto *const value = base.find(key);
    if (value && value->is_array() && value->size() >= 4) {
      return Insets { static_cast<float>(value->at(0).number()),
                      static_cast<float>(value->at(1).number()),
                      static_cast<float>(value->at(2).number()),
                      static_cast<float>(value->at(3).number()) };
    }
    return std::nullopt;
  };
  const auto eval_rules = [&dyn](const std::string_view key) -> std::vector<const Json *> {
    std::vector<const Json *> result;
    const auto *const rules = dyn.find(key);
    if (!rules || !rules->is_array()) {
      return result;
    }
    for (const auto &rule : rules->array()) {
      result.push_back(&rule);
    }
    return result;
  };
  const auto dyn_number =
    [&](const std::string_view key, std::optional<float> initial) -> std::optional<float> {
    auto value = initial;
    for (const Json *const rule : eval_rules(key)) {
      if (truthy(eval_expr(rule->at("when"), env, ctx)) && rule->at("value").is_number()) {
        value = static_cast<float>(rule->at("value").number());
      }
    }
    return value;
  };
  const auto dyn_color = [&](const std::string_view key, std::optional<std::uint32_t> initial)
    -> std::optional<std::uint32_t> {
    auto value = initial;
    for (const Json *const rule : eval_rules(key)) {
      if (truthy(eval_expr(rule->at("when"), env, ctx)) && rule->at("value").is_number()) {
        value = static_cast<std::uint32_t>(rule->at("value").number());
      }
    }
    return value;
  };
  const auto dyn_insets =
    [&](const std::string_view key, std::optional<Insets> initial) -> std::optional<Insets> {
    auto value = initial;
    for (const Json *const rule : eval_rules(key)) {
      const auto &raw = rule->at("value");
      if (truthy(eval_expr(rule->at("when"), env, ctx)) && raw.is_array() && raw.size() >= 4) {
        value = Insets { static_cast<float>(raw.at(0).number()),
                         static_cast<float>(raw.at(1).number()),
                         static_cast<float>(raw.at(2).number()),
                         static_cast<float>(raw.at(3).number()) };
      }
    }
    return value;
  };

  const auto attr_width = read_attr_number(node, "width", env, ctx);
  const auto attr_height = read_attr_number(node, "height", env, ctx);
  snap.width = attr_width ? attr_width : dyn_number("width", base_num("width"));
  snap.height = attr_height ? attr_height : dyn_number("height", base_num("height"));
  const auto attr_min_w = read_attr_number(node, "min-width", env, ctx);
  const auto attr_max_w = read_attr_number(node, "max-width", env, ctx);
  const auto attr_min_h = read_attr_number(node, "min-height", env, ctx);
  const auto attr_max_h = read_attr_number(node, "max-height", env, ctx);
  snap.minWidth = attr_min_w ? attr_min_w : dyn_number("minWidth", base_num("minWidth"));
  snap.maxWidth = attr_max_w ? attr_max_w : dyn_number("maxWidth", base_num("maxWidth"));
  snap.minHeight = attr_min_h ? attr_min_h : dyn_number("minHeight", base_num("minHeight"));
  snap.maxHeight = attr_max_h ? attr_max_h : dyn_number("maxHeight", base_num("maxHeight"));
  const auto attr_flex = read_attr_number(node, "flex", env, ctx);
  if (attr_flex) {
    snap.flex = attr_flex;
  } else if (!eval_rules("flex").empty()) {
    snap.flex = dyn_number("flex", base_num("flex").value_or(0.f));
  } else {
    snap.flex = base_num("flex").value_or(0.f);
  }

  snap.margin = dyn_insets("margin", base_insets("margin"));
  const auto attr_padding = read_attr_number(node, "padding", env, ctx);
  if (attr_padding) {
    snap.padding = Insets { *attr_padding, *attr_padding, *attr_padding, *attr_padding };
  } else {
    snap.padding = dyn_insets("padding", base_insets("padding"));
  }
  const auto attr_spacing = read_attr_number(node, "spacing", env, ctx);
  if (attr_spacing) {
    snap.gap = *attr_spacing;
  } else if (!eval_rules("gap").empty()) {
    snap.gap = dyn_number("gap", base_num("gap").value_or(0.f));
  } else {
    snap.gap = base_num("gap");
  }

  snap.background = dyn_color("background", base_color("background"));
  snap.foreground = dyn_color("color", base_color("color"));
  snap.color = dyn_color("color", base_color("color"));
  snap.fontSize = dyn_number("fontSize", base_num("fontSize"));
  snap.radius = dyn_number("radius", base_num("radius"));
  if (const auto *const weight = base.find("fontWeight"); weight && weight->is_string()) {
    snap.fontWeight = weight->string();
  }

  snap.letterSpacing = dyn_number("letterSpacing", base_num("letterSpacing"));

  // 显式按钮/文本属性
  if (const auto attr_color = read_attr_string(node, "color", env, ctx)) {
    snap.color = parse_color_text(*attr_color);
  }
  if (const auto attr_size = read_attr_number(node, "size", env, ctx)) {
    snap.fontSize = *attr_size;
  }
  snap.role = read_attr_string(node, "role", env, ctx);
  if (node.find("scroll")) {
    snap.resetKey = read_attr_string(node, "reset-key", env, ctx);
  }

  // 可见性与启用状态
  snap.enabled = read_attr_bool(node, "enabled", env, ctx).value_or(true);
  bool visible = true;
  if (const auto *const show = node.find("show")) {
    visible = truthy(eval_expr(*show, env, ctx));
  }
  if (const auto attr_visible = read_attr_bool(node, "visible", env, ctx)) {
    visible = visible && *attr_visible;
  }
  // display:none 视为隐藏
  if (
    const auto *const base_display = base.find("display");
    base_display && base_display->is_string() && base_display->string() == "none"
  ) {
    visible = false;
  }
  for (const Json *const rule : eval_rules("display")) {
    if (
      truthy(eval_expr(rule->at("when"), env, ctx)) && rule->at("value").is_string()
      && rule->at("value").string() == "none"
    ) {
      visible = false;
    }
  }
  snap.visible = visible;

  // 内部子控件对齐属性
  if (const auto valign = read_attr_string(node, "__valign", env, ctx)) {
    snap.valign = valign;
  }
  if (const auto halign = read_attr_string(node, "__halign", env, ctx)) {
    snap.halign = halign;
  }

  // 文本内容（静态文本在创建时已确定，表达式在此求值）
  bool text_resolved = false;
  if (const auto *const text_node = node.find("text")) {
    if (
      const auto *const stat = text_node->find("staticText");
      stat && stat->is_string() && !stat->string().empty()
    ) {
      snap.text = stat->string();
      text_resolved = true;
    } else if (const auto *const expr = text_node->find("expr")) {
      snap.text = stringify(eval_expr(*expr, env, ctx));
      text_resolved = true;
    }
  }
  if (!text_resolved) {
    if (const auto attr_text = read_attr_string(node, "text", env, ctx)) {
      snap.text = *attr_text;
    }
  }
  return snap;
}

void apply_alignment(Widget &widget, const WidgetSnapshot &snap) {
  if (snap.valign) {
    const auto &value = *snap.valign;
    if (value == "top") {
      widget.set_vertical_alignment(ui::layout::VerticalAlignment::Top);
    } else if (value == "center") {
      widget.set_vertical_alignment(ui::layout::VerticalAlignment::Center);
    } else if (value == "bottom") {
      widget.set_vertical_alignment(ui::layout::VerticalAlignment::Bottom);
    } else {
      widget.set_vertical_alignment(ui::layout::VerticalAlignment::Stretch);
    }
  }
  if (snap.halign) {
    const auto &value = *snap.halign;
    if (value == "left") {
      widget.set_horizontal_alignment(ui::layout::HorizontalAlignment::Left);
    } else if (value == "center") {
      widget.set_horizontal_alignment(ui::layout::HorizontalAlignment::Center);
    } else if (value == "right") {
      widget.set_horizontal_alignment(ui::layout::HorizontalAlignment::Right);
    } else {
      widget.set_horizontal_alignment(ui::layout::HorizontalAlignment::Stretch);
    }
  }
}

void apply_common_widget(Widget &widget, const WidgetSnapshot &snap) {
  if (snap.width) {
    widget.set_preferred_width(*snap.width);
  } else {
    widget.set_preferred_width(std::nullopt);
  }
  if (snap.height) {
    widget.set_preferred_height(*snap.height);
  } else {
    widget.set_preferred_height(std::nullopt);
  }
  if (snap.minWidth) {
    widget.set_min_width(*snap.minWidth);
  }
  if (snap.maxWidth) {
    widget.set_max_width(*snap.maxWidth);
  }
  if (snap.minHeight) {
    widget.set_min_height(*snap.minHeight);
  }
  if (snap.maxHeight) {
    widget.set_max_height(*snap.maxHeight);
  }
  widget.set_flex(snap.flex.value_or(0.f));
  if (snap.margin) {
    widget.set_margin(
      ui::layout::Insets {
        snap.margin->left, snap.margin->top, snap.margin->right, snap.margin->bottom }
    );
  }
  widget.set_enabled(snap.enabled);
  widget.set_visible(snap.visible);
  apply_alignment(widget, snap);
}

ui::components::LabelRole parse_label_role(const std::string &role) {
  if (role == "Display") {
    return ui::components::LabelRole::Display;
  }
  if (role == "Title") {
    return ui::components::LabelRole::Title;
  }
  if (role == "Caption") {
    return ui::components::LabelRole::Caption;
  }
  if (role == "Heading1") {
    return ui::components::LabelRole::Heading1;
  }
  if (role == "Heading2") {
    return ui::components::LabelRole::Heading2;
  }
  if (role == "Heading3") {
    return ui::components::LabelRole::Heading3;
  }
  if (role == "Heading4") {
    return ui::components::LabelRole::Heading4;
  }
  if (role == "Heading5") {
    return ui::components::LabelRole::Heading5;
  }
  if (role == "Heading6") {
    return ui::components::LabelRole::Heading6;
  }
  return ui::components::LabelRole::Body;
}

ui::components::ButtonVariant parse_button_variant(const std::string &variant) {
  if (variant == "Primary") {
    return ui::components::ButtonVariant::Primary;
  }
  if (variant == "Ghost") {
    return ui::components::ButtonVariant::Ghost;
  }
  return ui::components::ButtonVariant::Default;
}

std::uint32_t style_json_color(const Json &value) {
  return static_cast<std::uint32_t>(static_cast<std::uint64_t>(value.number()));
}

ui::style::Length parse_style_length(const Json &value) {
  if (value.is_object()) {
    return ui::style::Length {
      .value = static_cast<float>(value.get_number("value", 0.0)),
      .percent = value.get_bool("percent", false),
    };
  }
  return ui::style::Length { .value = static_cast<float>(value.number()), .percent = false };
}

ui::style::Transform parse_style_transform(const Json &value) {
  ui::style::Transform transform;
  transform.translate_x = static_cast<float>(value.get_number("translateX", 0.0));
  transform.translate_y = static_cast<float>(value.get_number("translateY", 0.0));
  transform.scale_x = static_cast<float>(value.get_number("scaleX", 1.0));
  transform.scale_y = static_cast<float>(value.get_number("scaleY", 1.0));
  transform.rotate = static_cast<float>(value.get_number("rotate", 0.0));
  transform.skew_x = static_cast<float>(value.get_number("skewX", 0.0));
  return transform;
}

ui::style::LinearGradient parse_style_gradient(const Json &value) {
  ui::style::LinearGradient gradient;
  gradient.angle = static_cast<float>(value.get_number("angle", 180.0));
  for (const auto &stop : value.at("stops").array()) {
    gradient.stops.push_back(
      graphics::GradientStop {
        .position = static_cast<float>(stop.get_number("position", 0.0)),
        .color = style_json_color(stop.at("color")),
      }
    );
  }
  return gradient;
}

std::vector<ui::style::BoxShadow> parse_style_shadows(const Json &value) {
  std::vector<ui::style::BoxShadow> shadows;
  for (const auto &item : value.array()) {
    shadows.push_back(
      ui::style::BoxShadow {
        .offset_x = static_cast<float>(item.get_number("x", 0.0)),
        .offset_y = static_cast<float>(item.get_number("y", 0.0)),
        .blur = static_cast<float>(item.get_number("blur", 0.0)),
        .spread = static_cast<float>(item.get_number("spread", 0.0)),
        .color = style_json_color(item.at("color")),
      }
    );
  }
  return shadows;
}

ui::style::Transition parse_style_transition(const Json &value) {
  ui::style::Transition transition;
  transition.duration_ms = static_cast<float>(value.get_number("durationMs", 0.0));
  transition.delay_ms = static_cast<float>(value.get_number("delayMs", 0.0));
  const auto &easing = value.at("easing");
  transition.easing = ui::animation::CubicBezier(
    static_cast<float>(easing.size() > 0 ? easing.at(0).number() : 0.25),
    static_cast<float>(easing.size() > 1 ? easing.at(1).number() : 0.1),
    static_cast<float>(easing.size() > 2 ? easing.at(2).number() : 0.25),
    static_cast<float>(easing.size() > 3 ? easing.at(3).number() : 1.0)
  );
  return transition;
}

void apply_style_transitions(ui::style::Transitions &target, const Json &value) {
  if (!value.is_object()) {
    return;
  }
  for (const auto &[name, item] : value.object()) {
    if (name == "transform") {
      target.transform = parse_style_transition(item);
    } else if (name == "box-shadow") {
      target.box_shadow = parse_style_transition(item);
    } else if (name == "filter") {
      target.filter = parse_style_transition(item);
    } else if (name == "background") {
      target.background = parse_style_transition(item);
    } else if (name == "border-color") {
      target.border_color = parse_style_transition(item);
    } else if (name == "opacity") {
      target.opacity = parse_style_transition(item);
    } else if (name == "radius") {
      target.radius = parse_style_transition(item);
    } else if (name == "left") {
      target.left = parse_style_transition(item);
    } else if (name == "right") {
      target.right = parse_style_transition(item);
    } else if (name == "top") {
      target.top = parse_style_transition(item);
    } else if (name == "bottom") {
      target.bottom = parse_style_transition(item);
    } else if (name == "width") {
      target.width = parse_style_transition(item);
    } else if (name == "height") {
      target.height = parse_style_transition(item);
    }
  }
}

void apply_style_state_json(ui::style::StateStyle &target, const Json &value) {
  if (!value.is_object()) {
    return;
  }
  if (const auto *const gradient = value.find("gradient"); gradient && gradient->is_object()) {
    target.gradient(parse_style_gradient(*gradient));
  } else if (
    const auto *const background = value.find("background"); background && background->is_number()
  ) {
    target.background(style_json_color(*background));
  }
  if (const auto *const radius = value.find("radius"); radius && radius->is_number()) {
    target.radius(static_cast<float>(radius->number()));
  }
  if (
    const auto *const border_width = value.find("borderWidth");
    border_width && border_width->is_number()
  ) {
    const auto *const color = value.find("borderColor");
    target.border(
      color && color->is_number() ? style_json_color(*color) : 0xff000000u,
      static_cast<float>(border_width->number())
    );
  } else if (const auto *const color = value.find("borderColor"); color && color->is_number()) {
    target.border(style_json_color(*color), 1.0f);
  }
  if (const auto *const transform = value.find("transform"); transform && transform->is_object()) {
    target.transform(parse_style_transform(*transform));
  }
  if (const auto *const shadows = value.find("boxShadows"); shadows && shadows->is_array()) {
    target.box_shadow(parse_style_shadows(*shadows));
  }
  if (
    const auto *const brightness = value.find("brightness"); brightness && brightness->is_number()
  ) {
    target.brightness(static_cast<float>(brightness->number()));
  }
  if (const auto *const opacity = value.find("opacity"); opacity && opacity->is_number()) {
    target.opacity(static_cast<float>(opacity->number()));
  }
  if (const auto *const state = value.find("animationPlayState"); state && state->is_string()) {
    target.animation_paused(state->string() == "paused");
  }
  if (
    const auto *const duration = value.find("transitionDurationMs");
    duration && duration->is_number()
  ) {
    target.transition_duration_override(static_cast<float>(duration->number()));
  }
  if (const auto *const delay = value.find("transitionDelayMs"); delay && delay->is_number()) {
    target.transition_delay_override(static_cast<float>(delay->number()));
  }
  if (const auto *const left = value.find("left"); left && left->is_object()) {
    target.position_left(parse_style_length(*left));
  }
  if (const auto *const right = value.find("right"); right && right->is_object()) {
    target.position_right(parse_style_length(*right));
  }
  if (const auto *const top = value.find("top"); top && top->is_object()) {
    target.position_top(parse_style_length(*top));
  }
  if (const auto *const bottom = value.find("bottom"); bottom && bottom->is_object()) {
    target.position_bottom(parse_style_length(*bottom));
  }
  if (const auto *const width = value.find("widthLength"); width && width->is_object()) {
    target.width(parse_style_length(*width));
  }
  if (const auto *const height = value.find("heightLength"); height && height->is_object()) {
    target.height(parse_style_length(*height));
  }
}

void apply_style_animation(ui::style::Style &style, const Json &value) {
  ui::style::Animation animation;
  animation.active = true;
  animation.duration_ms = static_cast<float>(value.get_number("durationMs", 0.0));
  animation.delay_ms = static_cast<float>(value.get_number("delayMs", 0.0));
  animation.iterations = static_cast<int>(value.get_number("iterations", 1.0));
  const auto &easing = value.at("easing");
  animation.easing = ui::animation::CubicBezier(
    static_cast<float>(easing.size() > 0 ? easing.at(0).number() : 0.0),
    static_cast<float>(easing.size() > 1 ? easing.at(1).number() : 0.0),
    static_cast<float>(easing.size() > 2 ? easing.at(2).number() : 1.0),
    static_cast<float>(easing.size() > 3 ? easing.at(3).number() : 1.0)
  );
  for (const auto &frame_json : value.at("frames").array()) {
    ui::style::Keyframe frame;
    frame.offset = static_cast<float>(frame_json.get_number("offset", 0.0));
    const auto &style_json = frame_json.at("style");
    if (
      const auto *const transform = style_json.find("transform");
      transform && transform->is_object()
    ) {
      frame.transform = parse_style_transform(*transform);
    }
    if (const auto *const opacity = style_json.find("opacity"); opacity && opacity->is_number()) {
      frame.opacity = static_cast<float>(opacity->number());
    }
    if (
      const auto *const brightness = style_json.find("brightness");
      brightness && brightness->is_number()
    ) {
      frame.brightness = static_cast<float>(brightness->number());
    }
    animation.frames.push_back(frame);
  }
  style.add_animation(std::move(animation));
}

void apply_style_decoration_json(ui::style::DecorationStyle &deco, const Json &value) {
  if (!value.is_object()) {
    return;
  }
  deco.present = value.get_bool("present", false);
  deco.inherit_radius = value.get_bool("inheritRadius", false);
  apply_style_state_json(deco.base, value.at("base"));
  for (const auto &[name, item] : value.at("states").object()) {
    if (name == "hover") {
      apply_style_state_json(deco.hover, item);
    } else if (name == "active") {
      apply_style_state_json(deco.active, item);
    } else if (name == "disabled") {
      apply_style_state_json(deco.disabled, item);
    }
  }
  apply_style_transitions(deco.transitions, value.at("transitions"));
}

std::optional<ui::style::Style> parse_rich_style(const Json &node, const std::string &kind) {
  const auto *const style_json = node.find("style");
  if (!style_json || !style_json->is_object()) {
    return std::nullopt;
  }
  const auto &base = style_json->at("base");
  auto has = [&](const std::string_view key) {
    const auto *const value = base.find(key);
    return value && !value->is_null();
  };
  const auto &dynamic = style_json->at("dynamic");
  const auto overflow = base.get_string("overflow");
  const bool clip = base.get_string("overflowX", overflow) == "hidden"
                    || base.get_string("overflowY", overflow) == "hidden";
  bool rich = has("gradient") || has("boxShadows") || has("transform") || has("brightness")
              || has("opacity") || clip || has("cursor")
              || ((kind == "label" || node.find("scroll")) &&
                  (has("background") || has("radius") || has("padding")
                   || dynamic.find("background") || dynamic.find("radius") || dynamic.find("padding")))
              || base.get_string("display") == "inline-flex"
              || style_json->at("states").size() > 0 || style_json->at("transitions").size() > 0
              || style_json->at("animations").size() > 0 || style_json->find("before") != nullptr
              || style_json->find("after") != nullptr;
  if (const auto *const border = base.find("borderWidth"); border && border->number() > 0) {
    rich = true;
  }
  if (
    const auto *const position = base.find("position");
    position && position->is_string()
    && (position->string() == "relative" || position->string() == "absolute")
  ) {
    rich = true;
  }
  if (!rich) {
    return std::nullopt;
  }

  ui::style::Style style;
  apply_style_state_json(style.normal(), base);
  if (
    const auto *const padding = base.find("padding");
    padding && padding->is_array() && padding->size() >= 4
  ) {
    style.padding(
      ui::layout::Insets {
        static_cast<float>(padding->at(0).number()),
        static_cast<float>(padding->at(1).number()),
        static_cast<float>(padding->at(2).number()),
        static_cast<float>(padding->at(3).number()),
      }
    );
  }
  if (clip) {
    style.overflow_hidden(true);
  }
  if (const auto *const cursor = base.find("cursor"); cursor && cursor->is_string()) {
    if (cursor->string() == "pointer") {
      style.cursor_pointer();
    } else if (cursor->string() == "text") {
      style.cursor_text();
    } else if (cursor->string() == "move") {
      style.cursor_move();
    } else if (cursor->string() == "not-allowed") {
      style.cursor_not_allowed();
    } else {
      style.cursor_default();
    }
  }
  if (kind != "container") {
    const std::string justify = base.get_string("justifyContent", "");
    if (justify == "center") {
      style.justify(ui::layout::HorizontalAlignment::Center);
    } else if (justify == "flex-end") {
      style.justify(ui::layout::HorizontalAlignment::Right);
    }
    const std::string align = base.get_string("alignItems", "");
    if (align == "center") {
      style.align(ui::layout::VerticalAlignment::Center);
    } else if (align == "flex-start") {
      style.align(ui::layout::VerticalAlignment::Top);
    } else if (align == "flex-end") {
      style.align(ui::layout::VerticalAlignment::Bottom);
    }
  }
  apply_style_transitions(style.transitions, style_json->at("transitions"));
  for (const auto &[name, item] : style_json->at("states").object()) {
    if (name == "hover") {
      apply_style_state_json(style.hover(), item);
    } else if (name == "active") {
      apply_style_state_json(style.active(), item);
    } else if (name == "disabled") {
      apply_style_state_json(style.disabled(), item);
    }
  }
  if (const auto *const before = style_json->find("before"); before && before->is_object()) {
    apply_style_decoration_json(style.before_decoration, *before);
  }
  if (const auto *const after = style_json->find("after"); after && after->is_object()) {
    apply_style_decoration_json(style.after_decoration, *after);
  }
  for (const auto &animation : style_json->at("animations").array()) {
    apply_style_animation(style, animation);
  }
  if (style_json->get_bool("reducedMotionDisableAnimation", false)) {
    style.disable_animation_on_reduced_motion(true);
  }
  if (style_json->get_bool("reducedMotionDisableTransition", false)) {
    style.disable_transition_on_reduced_motion(true);
  }
  return style;
}

/** 把 IR 节点构建成原生控件并绑定动态属性。 */
class Builder {
public:
  Builder(PreviewContext &context) : ctx_(context) {
  }

  /**
   * 构建节点并挂到 parent。
   * @param node IR 节点
   * @param env 表达式环境
   * @param parent 父控件
   * @param path 稳定实例路径
   * @param group 收集本节点副作用的组
   */
  Widget *build(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group
  ) {
    const std::string kind = node.get_string("kind");
    if (kind == "component") {
      return build_component(node, env, parent, path, group);
    }
    if (kind == "branch") {
      return build_branch(node, env, parent, path, group);
    }
    if (kind == "list") {
      return build_list(node, env, parent, path, group);
    }

    auto rich_style = parse_rich_style(node, kind);
    if (rich_style) {
      auto *const wrapper = new ui::style::StyleBox(parent);
      wrapper->set_style(*rich_style);
      const bool inline_flex = node.at("style").at("base").get_string("display") == "inline-flex";
      const auto &dynamic = node.at("style").at("dynamic");
      const bool bg = dynamic.find("background") != nullptr;
      const bool radius = dynamic.find("radius") != nullptr;
      const bool padding = dynamic.find("padding") != nullptr;
      bind_node_effect(
        node, env, group, [wrapper, inline_flex, bg, radius, padding](const WidgetSnapshot &snap) {
          apply_common_widget(*wrapper, snap);
          if (bg || radius || padding) {
            auto style = wrapper->style();
            if (bg) {
              style.normal().background(snap.background.value_or(0u));
            }
            if (radius) {
              style.normal().radius(snap.radius.value_or(0.f));
            }
            if (padding) {
              const auto p = snap.padding.value_or(Insets {});
              style.padding(ui::layout::Insets { p.left, p.top, p.right, p.bottom });
            }
            wrapper->set_style(style);
          }
          if (inline_flex && !snap.width) {
            wrapper->set_horizontal_alignment(ui::layout::HorizontalAlignment::Left);
            wrapper->set_vertical_alignment(ui::layout::VerticalAlignment::Top);
          }
        }
      );
      if (kind == "label") {
        (void)build_label(node, env, wrapper, path, group, true);
      } else if (kind == "button") {
        (void)build_button(node, env, wrapper, path, group, true);
      } else if (kind == "slider") {
        (void)build_slider(node, env, wrapper, path, group, true);
      } else {
        (void)build_container(node, env, wrapper, path, group, true);
        bind_context_menu(node, env, *wrapper);
      }
      return wrapper;
    }

    if (kind == "label") {
      return build_label(node, env, parent, path, group, false);
    }
    if (kind == "button") {
      return build_button(node, env, parent, path, group, false);
    }
    if (kind == "slider") {
      return build_slider(node, env, parent, path, group, false);
    }
    auto *const host = build_container(node, env, parent, path, group, false);
    bind_context_menu(node, env, *host);
    return host;
  }

  /**
   * 构建组件根节点，自动创建根组件实例和预览 props。
   * @param block 组件 IR 块
   * @param parent 父控件
   * @param group 效果组
   */
  Widget *build_root(
    const std::shared_ptr<Json> &block,
    Widget *parent,
    const std::shared_ptr<EffectGroup> &group
  ) {
    const std::string root_path = block->get_string("id");
    auto instance = make_root_instance(block, root_path);
    return build(block->at("root"), instance->baseEnv, parent, root_path, group);
  }

private:
  PreviewContext &ctx_;
  int node_counter_ = 0;

  std::string child_path(const std::string &parent, const Json &node) const {
    return std::format("{}/{}", parent, node.get_number("id", 0));
  }

  /** 与编译产物使用相同的延迟菜单，打开时读取最新的行环境。 */
  void bind_context_menu(const Json &node, const std::shared_ptr<Env> &env, Widget &anchor) {
    const auto *menu = node.find("contextMenu");
    if (!menu) {
      return;
    }
    ui::dsl::LazyMenu {
      [ctx = &ctx_, env, entries = *menu] {
        std::vector<ui::dsl::MenuItem> items;
        items.reserve(entries.size());
        for (const auto &entry : entries.array()) {
          if (entry.get_bool("separator", false)) {
            items.push_back(ui::dsl::MenuSeparator());
            continue;
          }
          const auto *expr = entry.find("expr");
          auto text =
            expr ? stringify(eval_expr(*expr, env, *ctx)) : entry.get_string("staticText");
          items.push_back(
            ui::dsl::MenuItem(std::move(text)).on_click([ctx, env, click = entry.at("click")] {
              eval_expr(click, env, *ctx);
            })
          );
        }
        return ui::dsl::Menu(std::move(items));
      }
    }.install(anchor);
  }

  /** 绑定节点属性刷新效果。 */
  void bind_node_effect(
    const Json &node,
    const std::shared_ptr<Env> &env,
    const std::shared_ptr<EffectGroup> &group,
    std::function<void(const WidgetSnapshot &)> apply
  ) {
    PreviewContext *const ctx_ptr = &ctx_;
    const Json node_copy = node;
    auto previous = std::make_shared<std::optional<WidgetSnapshot>>();
    ctx_.add_effect(group, [ctx_ptr, node_copy, env, apply, previous]() {
      WidgetSnapshot snap = compute_snapshot(node_copy, env, *ctx_ptr);
      if (*previous && **previous == snap) {
        return;
      }
      apply(snap);
      *previous = std::move(snap);
      if (ctx_ptr->requestRedraw) {
        ctx_ptr->requestRedraw();
      }
    });
  }

  Widget *build_container(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group,
    bool rich
  ) {
    const auto &style = node.at("style");
    const std::string direction =
      node.get_string("direction", style.at("base").get_string("direction", "column"));
    bool needs_border = node.get_bool("needsBorder", false);
    const auto *const dyn_bg = style.at("dynamic").find("background");
    const auto *const dyn_radius = style.at("dynamic").find("radius");
    const auto *const dyn_padding = style.at("dynamic").find("padding");
    if (
      (dyn_bg && dyn_bg->size() > 0) || (dyn_radius && dyn_radius->size() > 0)
      || (dyn_padding && dyn_padding->size() > 0)
    ) {
      needs_border = true;
    }
    if (
      const auto *const attr_padding = node.at("attrs").find("padding");
      attr_padding && attr_padding->find("expr")
    ) {
      needs_border = true;
    }
    if (rich) {
      needs_border = false;
    }

    // 计算初始布局参数
    const auto base = style.at("base");
    // 初始 padding/gap 通过临时环境求值一次
    const WidgetSnapshot initial = compute_snapshot(node, env, ctx_);
    ui::layout::Insets padding {};
    if (!rich && !needs_border && initial.padding) {
      padding = ui::layout::Insets {
        initial.padding->left, initial.padding->top, initial.padding->right, initial.padding->bottom
      };
    }
    const auto &justify = base.get_string("justifyContent", "flex-start");
    ui::components::ScrollArea *viewport = nullptr;
    const auto axis = node.get_string("scroll");
    if (!axis.empty()) {
      viewport = new ui::components::ScrollArea(parent);
      using ui::components::ScrollAxes;
      viewport->set_axes(
        axis == "x"    ? ScrollAxes::Horizontal :
        axis == "both" ? ScrollAxes::Both :
                         ScrollAxes::Vertical
      );
      parent = viewport;
    }
    Widget *const outer =
      needs_border ? static_cast<Widget *>(new ui::components::Border(parent)) : new Widget(parent);
    Widget *const box = needs_border ? new Widget(outer) : outer;
    ui::layout::Layout<Widget> *layout = nullptr;
    if (node.get_string("sourceTag") == "Layers") {
      layout = new ui::layout::LayersLayout();
      box->set_layout(layout);
      layout->set_padding(padding);
    } else if (direction == "row") {
      auto horizontal = ui::layout::HorizontalAlignment::Stretch;
      if (justify == "center") {
        horizontal = ui::layout::HorizontalAlignment::Center;
      } else if (justify == "flex-end") {
        horizontal = ui::layout::HorizontalAlignment::Right;
      }
      auto *const hbox = new ui::layout::HBoxLayout(horizontal, padding);
      box->set_layout(hbox);
      layout = hbox;
    } else {
      auto vertical = ui::layout::VerticalAlignment::Stretch;
      if (justify == "center") {
        vertical = ui::layout::VerticalAlignment::Center;
      } else if (justify == "flex-end") {
        vertical = ui::layout::VerticalAlignment::Bottom;
      }
      auto *const vbox = new ui::layout::VBoxLayout(vertical, padding);
      box->set_layout(vbox);
      layout = vbox;
    }
    if (initial.gap) {
      layout->set_spacing(*initial.gap);
    }

    for (const auto &child : node.at("children").array()) {
      build(child, env, box, child_path(path, child), group);
    }

    auto border = needs_border ? static_cast<ui::components::Border *>(outer) : nullptr;
    auto *const host = viewport ? viewport : outer;
    bind_node_effect(
      node, env, group, [host, layout, border, rich, viewport](const WidgetSnapshot &snap) {
        if (viewport && snap.resetKey) {
          viewport->set_reset_key(*snap.resetKey);
        }
        if (!rich) {
          apply_common_widget(*host, snap);
        }
        if (border) {
          border->set_background(snap.background.value_or(0x00000000u));
          border->set_radius(snap.radius.value_or(0.f));
          if (snap.padding) {
            border->set_padding(
              ui::layout::Insets {
                snap.padding->left, snap.padding->top, snap.padding->right, snap.padding->bottom }
            );
          }
        }
        layout->set_spacing(snap.gap.value_or(0.f));
      }
    );
    return host;
  }

  Widget *build_label(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group,
    bool rich = false
  ) {
    const WidgetSnapshot initial = compute_snapshot(node, env, ctx_);
    auto *const label = new ui::components::Label(initial.text.value_or(""), parent);
    PreviewContext *const ctx_ptr = &ctx_;
    const Json node_copy = node;
    auto previous = std::make_shared<std::optional<WidgetSnapshot>>();
    ctx_.add_effect(group, [ctx_ptr, node_copy, env, label, previous, rich]() {
      WidgetSnapshot snap = compute_snapshot(node_copy, env, *ctx_ptr);
      if (*previous && **previous == snap) {
        return;
      }
      if (!rich) {
        apply_common_widget(*label, snap);
      }
      const std::string role = snap.role.value_or("Body");
      const bool had_style =
        *previous && ((*previous)->color.has_value() || (*previous)->fontSize.has_value());
      const bool has_style = snap.color.has_value() || snap.fontSize.has_value();
      const bool role_changed = !*previous || (*previous)->role.value_or("Body") != role;
      if (role_changed || (had_style && !has_style)) {
        label->set_role(parse_label_role(role));
      }
      if (snap.color) {
        label->set_color(*snap.color);
      }
      if (snap.fontSize) {
        label->set_font_size(*snap.fontSize);
      }
      if (snap.fontWeight) {
        label->set_bold(*snap.fontWeight == "bold");
      }
      if (snap.letterSpacing) {
        label->set_letter_spacing(*snap.letterSpacing);
      }
      if (snap.text) {
        label->set_text(*snap.text);
      }
      *previous = std::move(snap);
      if (ctx_ptr->requestRedraw) {
        ctx_ptr->requestRedraw();
      }
    });
    return label;
  }

  Widget *build_button(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group,
    bool rich = false
  ) {
    const WidgetSnapshot initial = compute_snapshot(node, env, ctx_);
    const std::string variant_text =
      read_attr_string(node, "variant", env, ctx_).value_or("Default");
    const auto variant = parse_button_variant(variant_text);
    auto *const button = new ui::components::Button(initial.text.value_or(""), parent);
    if (variant != ui::components::ButtonVariant::Default) {
      button->set_variant(variant);
    }
    PreviewContext *const ctx_ptr = &ctx_;
    const Json node_copy = node;
    auto previous = std::make_shared<std::optional<WidgetSnapshot>>();
    ctx_.add_effect(group, [ctx_ptr, node_copy, env, button, variant, previous, rich]() {
      WidgetSnapshot snap = compute_snapshot(node_copy, env, *ctx_ptr);
      if (*previous && **previous == snap) {
        return;
      }
      if (!rich) {
        apply_common_widget(*button, snap);
      }
      const bool appearance_changed =
        !*previous || (*previous)->background != snap.background
        || (*previous)->foreground != snap.foreground || (*previous)->fontSize != snap.fontSize
        || (*previous)->radius != snap.radius || (*previous)->padding != snap.padding;
      if (appearance_changed) {
        // 先按当前主题恢复样式，再覆盖 CSS 指定字段，撤销动态类时回到主题默认值
        button->set_variant(variant);
        ui::views::ButtonAppearance appearance;
        appearance.background = rich ? std::optional<std::uint32_t>(0x00000000u) : snap.background;
        appearance.foreground = snap.foreground;
        appearance.font_size = snap.fontSize;
        appearance.radius = snap.radius;
        if (!rich && snap.padding) {
          appearance.padding = ui::layout::Insets {
            snap.padding->left, snap.padding->top, snap.padding->right, snap.padding->bottom
          };
        }
        if (
          appearance.background || appearance.foreground || appearance.font_size
          || appearance.radius || appearance.padding
        ) {
          ui::views::apply_button_appearance(*button, appearance);
        }
      }
      if (snap.text) {
        button->set_text(*snap.text);
      }
      *previous = std::move(snap);
      if (ctx_ptr->requestRedraw) {
        ctx_ptr->requestRedraw();
      }
    });
    if (const auto *const click = node.at("events").find("click")) {
      const Json event_expr = *click;
      const auto event_env = env;
      button->connect(button->clicked, [ctx_ptr, event_expr, event_env]() {
        eval_expr(event_expr, event_env, *ctx_ptr);
      });
    }
    return button;
  }

  Widget *build_slider(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string & /*path*/,
    const std::shared_ptr<EffectGroup> &group,
    bool rich = false
  ) {
    auto *const slider = new ui::components::Slider(parent);
    const float initial = read_attr_number(node, "value", env, ctx_).value_or(0.f);
    slider->set_value(initial);
    PreviewContext *const ctx_ptr = &ctx_;
    const Json node_copy = node;
    auto previous_snap = std::make_shared<std::optional<WidgetSnapshot>>();
    auto previous_value = std::make_shared<std::optional<float>>(initial);
    // 未绑定高度或移除动态高度时，保留滑块自身的命中区域。
    const auto default_height = slider->preferred_height();
    ctx_.add_effect(
      group,
      [ctx_ptr, node_copy, env, slider, previous_snap, previous_value, rich, default_height]() {
        WidgetSnapshot snap = compute_snapshot(node_copy, env, *ctx_ptr);
        if (!snap.height) {
          snap.height = default_height;
        }
        if (!*previous_snap || !(**previous_snap == snap)) {
          if (!rich) {
            apply_common_widget(*slider, snap);
          }
          *previous_snap = std::move(snap);
        }
        const auto next = read_attr_number(node_copy, "value", env, *ctx_ptr);
        if (next && (!*previous_value || **previous_value != *next)) {
          slider->set_value(*next);
          *previous_value = *next;
        }
        if (ctx_ptr->requestRedraw) {
          ctx_ptr->requestRedraw();
        }
      }
    );
    if (const auto *const changed = node.at("events").find("changed")) {
      const Json event_expr = *changed;
      const auto event_env = env;
      slider->connect(slider->changed, [ctx_ptr, event_expr, event_env](const float value) {
        auto call_env = std::make_shared<Env>();
        call_env->instance = event_env->instance;
        call_env->parent = event_env;
        call_env->event_args.push_back(Value::from_number(value));
        eval_expr(event_expr, call_env, *ctx_ptr);
      });
    }
    return slider;
  }

  std::shared_ptr<ComponentInstance> make_instance(
    const std::shared_ptr<Json> &block,
    const std::string &path,
    std::map<std::string, std::shared_ptr<Cell>> props,
    std::map<std::string, std::function<void(const std::vector<Value> &)>> handlers
  ) {
    auto instance = std::make_shared<ComponentInstance>();
    instance->ctx = &ctx_;
    instance->block = block;
    instance->pathKey = path;
    instance->props = std::move(props);
    instance->emitHandlers = std::move(handlers);
    instance->baseEnv = std::make_shared<Env>();
    instance->baseEnv->instance = instance.get();

    const auto &saved = ctx_.savedStates.find(path);
    for (const auto &state : block->at("states").array()) {
      const std::string name = state.get_string("name");
      const std::string type_sig = state.at("type").dump();
      Value initial = eval_expr(state.at("initial"), nullptr, ctx_);
      if (saved != ctx_.savedStates.end()) {
        if (
          const auto found = saved->second.find(name);
          found != saved->second.end() && found->second.typeSignature == type_sig
        ) {
          initial = found->second.value;
        }
      }
      instance->states[name] = make_constant(std::move(initial));
    }
    ctx_.activeInstances.push_back(instance);
    return instance;
  }

  std::shared_ptr<ComponentInstance>
  make_root_instance(const std::shared_ptr<Json> &block, const std::string &path) {
    std::map<std::string, std::shared_ptr<Cell>> props;
    std::map<std::string, std::function<void(const std::vector<Value> &)>> handlers;
    const auto &preview = block->at("preview");
    const auto *const preview_props = preview.find("props");
    for (const auto &prop : block->at("props").array()) {
      const std::string name = prop.get_string("name");
      Value value = ctx_.default_value(prop.at("type"));
      if (preview_props && preview_props->is_object()) {
        if (const auto *const given = preview_props->find(name)) {
          value = value_from_json(*given);
        }
      }
      props[name] = make_constant(std::move(value));
    }
    for (const auto &emit : block->at("emits").array()) {
      const std::string name = emit.get_string("name");
      handlers[name] = [this, name](const std::vector<Value> &args) {
        std::string text = name + "(";
        for (std::size_t i = 0; i < args.size(); i++) {
          if (i) {
            text += ", ";
          }
          text += stringify(args[i]);
        }
        text += ")";
        ctx_.log_event(text);
      };
    }
    return make_instance(block, path, std::move(props), std::move(handlers));
  }

  Widget *build_component(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group
  ) {
    const auto *const comp = node.find("component");
    if (!comp) {
      auto *const placeholder = new ui::components::Label("缺少组件信息", parent);
      return placeholder;
    }
    const std::string source_file = comp->get_string("sourceFile");
    const auto block_it = ctx_.blocks.find(source_file);
    if (block_it == ctx_.blocks.end()) {
      const std::string class_name = comp->get_string("className", source_file);
      auto *const box = new ui::components::Border(parent);
      box->set_background(0xfff1f5f9u);
      box->set_padding(ui::layout::Insets(12.f));
      auto *const label =
        new ui::components::Label(std::format("缺少预览工厂：{}", class_name), box);
      (void)label;
      ctx_.log_error(std::format("缺少组件 {}", source_file));
      return box;
    }
    const auto block = block_it->second;
    std::map<std::string, std::shared_ptr<Cell>> props;
    const auto *const given_props = node.find("componentProps");
    for (const auto &prop : block->at("props").array()) {
      const std::string name = prop.get_string("name");
      const Json *given =
        given_props && given_props->is_object() ? given_props->find(name) : nullptr;
      if (given && given->is_object()) {
        if (const auto *const literal = given->find("literal"); literal && !literal->is_null()) {
          props[name] = make_constant(value_from_json(*literal));
          continue;
        }
        if (const auto *const expr = given->find("expr")) {
          const Json expr_copy = *expr;
          const auto parent_env = env;
          PreviewContext *const ctx_ptr = &ctx_;
          props[name] = make_computed([expr_copy, parent_env, ctx_ptr]() {
            return eval_expr(expr_copy, parent_env, *ctx_ptr);
          });
          continue;
        }
      }
      props[name] = make_constant(ctx_.default_value(prop.at("type")));
    }
    std::map<std::string, std::function<void(const std::vector<Value> &)>> handlers;
    for (const auto &emit : block->at("emits").array()) {
      const std::string name = emit.get_string("name");
      handlers[name] = [this, name](const std::vector<Value> &args) {
        std::string text = name + "(";
        for (std::size_t i = 0; i < args.size(); i++) {
          if (i) {
            text += ", ";
          }
          text += stringify(args[i]);
        }
        text += ")";
        ctx_.log_event(text);
      };
    }
    if (const auto *const events = node.find("componentEvents"); events && events->is_object()) {
      for (const auto &[name, expr] : events->object()) {
        const Json expr_copy = expr;
        const auto parent_env = env;
        PreviewContext *const ctx_ptr = &ctx_;
        handlers[name] = [expr_copy, parent_env, ctx_ptr](const std::vector<Value> &args) {
          auto call_env = std::make_shared<Env>();
          call_env->instance = parent_env->instance;
          call_env->parent = parent_env;
          call_env->event_args = args;
          eval_expr(expr_copy, call_env, *ctx_ptr);
        };
      }
    }
    auto child = make_instance(block, path, std::move(props), std::move(handlers));
    return build(block->at("root"), child->baseEnv, parent, path, group);
  }

  Widget *build_branch(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group
  ) {
    auto *const host = new Widget(parent);
    host->set_layout(new ui::layout::LayersLayout());
    host->set_flex(0.f);
    const auto &branch = node.at("branch");
    const Json cases = branch.at("cases");
    const auto *const otherwise = branch.find("otherwise");
    const Json otherwise_copy = otherwise ? *otherwise : Json();
    const bool has_otherwise = otherwise && otherwise->is_object();
    PreviewContext *const ctx_ptr = &ctx_;
    auto content_group = ctx_.new_group();
    auto state = std::make_shared<std::pair<int, Widget *>>(-1, nullptr);
    ctx_.add_effect(
      group,
      [ctx_ptr, host, cases, otherwise_copy, has_otherwise, env, path, content_group, state]() {
        int selected = -1;
        const Json *active = nullptr;
        const auto &list = cases.array();
        for (std::size_t i = 0; i < list.size(); i++) {
          if (truthy(eval_expr(list[i].at("test"), env, *ctx_ptr))) {
            selected = static_cast<int>(i);
            active = &list[i].at("node");
            break;
          }
        }
        if (selected == -1 && has_otherwise) {
          active = &otherwise_copy;
          selected = static_cast<int>(list.size());
        }
        if (state->first == selected) {
          return;
        }
        content_group->clear();
        if (state->second) {
          host->remove_widget(state->second);
          state->second = nullptr;
        }
        state->first = selected;
        if (active) {
          {
            Builder inner(*ctx_ptr);
            state->second =
              inner.build(*active, env, host, std::format("{}/b{}", path, selected), content_group);
          }
        }
        if (ctx_ptr->requestRedraw) {
          ctx_ptr->requestRedraw();
        }
      }
    );
    return host;
  }

  Widget *build_list(
    const Json &node,
    const std::shared_ptr<Env> &env,
    Widget *parent,
    const std::string &path,
    const std::shared_ptr<EffectGroup> &group
  ) {
    const auto &list = node.at("list");
    const float item_height = static_cast<float>(list.get_number("itemHeight", 0));
    const Json source = list.at("source");
    const Json key_expr = list.at("key");
    const Json body = list.at("body");
    const std::string item_name = list.get_string("itemName", "item");
    const std::string index_name = list.get_string("indexName");
    PreviewContext *const ctx_ptr = &ctx_;

    // 同正式程序共用 LazyColumn，滚动时只为视口和预加载范围创建控件及其效果。
    struct Item {
      std::string key;
      std::shared_ptr<Env> row_env;
      bool operator==(const Item &) const = default;
    };

    struct RowHost final : Widget {
      explicit RowHost(Widget *parent) : Widget(parent) {
        set_layout(new ui::layout::LayersLayout());
      }

      ~RowHost() override {
        effects->clear();
      }

      std::shared_ptr<EffectGroup> effects = std::make_shared<EffectGroup>();
    };

    using Data = ui::Property<std::vector<Item>>;
    std::shared_ptr<Data> data;
    Widget *host;
    if (item_height > 0.f) {
      data = std::make_shared<Data>();
      const auto *handler = node.at("events").find("reach-end");
      std::function<void()> reach;
      if (handler) {
        reach = [ctx_ptr, expr = *handler, env] {
          eval_expr(expr, env, *ctx_ptr);
        };
      }
      auto create =
        ui::dsl::LazyColumn(*data)
          .item_height(item_height)
          .overscan(static_cast<std::size_t>(list.get_number("overscan", 2)))
          .prefetch(static_cast<std::size_t>(list.get_number("prefetch", 0)))
          .on_reach_end(std::move(reach))
          .key(&Item::key)
          .item([ctx_ptr, body, path](const Item &item) -> ui::dsl::Create {
            return [ctx_ptr, body, path, item](Widget &parent) -> Widget * {
              auto *wrapper = new RowHost(&parent);
              Builder inner(*ctx_ptr);
              inner.build(
                body,
                item.row_env,
                wrapper,
                std::format("{}/row:{}", path, item.key),
                wrapper->effects
              );
              return wrapper;
            };
          })
          .take();
      host = create(*parent);
      bind_node_effect(node, env, group, [host](const WidgetSnapshot &snap) {
        apply_common_widget(*host, snap);
      });
    } else {
      host = new Widget(parent);
      host->set_layout(new ui::layout::VBoxLayout());
      host->set_flex(0.f);
    }

    auto rows_group = ctx_.new_group();

    struct Row {
      Widget *widget = nullptr;
    };

    auto rows = std::make_shared<std::vector<Row>>();
    ctx_.add_effect(
      group,
      [ctx_ptr,
       host,
       source,
       key_expr,
       body,
       data,
       item_name,
       index_name,
       env,
       path,
       rows_group,
       rows]() {
        const Value values = eval_expr(source, env, *ctx_ptr);
        const auto &items = values.array;
        std::vector<Item> pending;
        if (data) {
          pending.reserve(items.size());
        }
        rows_group->clear();
        for (auto &row : *rows) {
          if (row.widget) {
            host->remove_widget(row.widget);
          }
        }
        rows->clear();
        std::set<std::string> keys;
        for (std::size_t i = 0; i < items.size(); i++) {
          auto row_env = std::make_shared<Env>();
          row_env->instance = env->instance;
          row_env->parent = env;
          row_env->locals[item_name] = items[i];
          if (!index_name.empty()) {
            row_env->locals[index_name] = Value::from_number(static_cast<double>(i));
          }
          const Value key_value = eval_expr(key_expr, row_env, *ctx_ptr);
          const std::string key_text = stringify(key_value);
          if (!keys.insert(key_text).second) {
            ctx_ptr->log_error(std::format("v-for 主键重复：{}", key_text));
            continue;
          }
          if (data) {
            pending.push_back({ key_text, std::move(row_env) });
            continue;
          }
          Builder inner(*ctx_ptr);
          Widget *const widget =
            inner.build(body, row_env, host, std::format("{}/row:{}", path, key_text), rows_group);
          rows->push_back(Row { widget });
        }
        if (data) {
          data->set(std::move(pending));
        }
        if (ctx_ptr->requestRedraw) {
          ctx_ptr->requestRedraw();
        }
      }
    );
    return host;
  }
};

// ----------------------------------------------------------------------------
// 预览文档：装载 IR、构建窗口根控件、维护状态和错误信息
// ----------------------------------------------------------------------------

/** 预览文档，管理当前 IR、根控件和跨更新保留的状态。 */
class PreviewDocument final {
public:
  /** 获取预览上下文。 */
  PreviewContext &context() {
    return ctx_;
  }

  /** 设置挂载新控件树的窗口/宿主内容根控件。 */
  void set_content(Widget *content) noexcept {
    content_ = content;
  }

  /**
   * 加载一份完整的 UI IR。
   * @param ir UI IR JSON
   * @param selected_component 可选的单独预览组件 id 或类名
   * @return 是否成功更新
   */
  bool load_full(const Json &ir, const std::string &selected_component = {}) {
    if (ir.get_number("formatVersion", 0) != 1) {
      ctx_.log_error("不支持的 UI IR 格式版本");
      return false;
    }
    const int build = static_cast<int>(ir.get_number("build", 0));
    if (has_good_ && build <= ctx_.build) {
      ctx_.log_error(std::format("丢弃迟到的旧版本更新（build {} <= {}）", build, ctx_.build));
      return false;
    }
    auto new_blocks = std::make_shared<std::map<std::string, std::shared_ptr<Json>>>();
    const auto &blocks = ir.at("blocks").object();
    for (const auto &[id, block] : blocks) {
      if (!block.is_object()) {
        ctx_.log_error(std::format("组件块 {} 不是 JSON 对象", id));
        return false;
      }
      new_blocks->emplace(id, std::make_shared<Json>(block));
    }
    std::string root = ir.get_string("root");
    if (!selected_component.empty()) {
      for (const auto &[id, block] : *new_blocks) {
        if (id == selected_component || block->get_string("className") == selected_component) {
          root = id;
          break;
        }
      }
    }
    if (!new_blocks->contains(root)) {
      ctx_.log_error(std::format("UI IR 中找不到根组件 {}", root));
      return false;
    }
    if (const auto *meta = ir.find("previewMetadata"); meta && meta->is_object()) {
      ctx_.metadata = *meta;
      ctx_.hasMetadata = true;
    }
    return install(std::move(*new_blocks), root, build);
  }

  /**
   * 应用增量更新：合并改变的组件块。
   * @param message update 消息
   * @return 是否成功更新
   */
  bool load_update(const Json &message) {
    const int build = static_cast<int>(message.get_number("build", 0));
    if (has_good_ && build <= ctx_.build) {
      ctx_.log_error(std::format("丢弃迟到的旧版本更新（build {} <= {}）", build, ctx_.build));
      return false;
    }
    auto merged = ctx_.blocks;
    const auto *const blocks = message.find("blocks");
    if (blocks && blocks->is_object()) {
      for (const auto &[id, block] : blocks->object()) {
        if (block.is_object()) {
          merged[id] = std::make_shared<Json>(block);
        }
      }
    }
    const auto *const removed = message.find("removed");
    if (removed && removed->is_array()) {
      for (const auto &id : removed->array()) {
        merged.erase(id.string());
      }
    }
    const std::string root = message.get_string("root", ctx_.rootId);
    if (!merged.contains(root)) {
      ctx_.log_error(std::format("更新后的 UI IR 中找不到根组件 {}", root));
      return false;
    }
    return install(std::move(merged), root, build);
  }

  /** 打印诊断信息并保留上一次可用界面。 */
  void show_diagnostics(const Json &message) {
    const auto *const errors = message.find("errors");
    if (!errors || !errors->is_array()) {
      return;
    }
    for (const auto &error : errors->array()) {
      ctx_.log_error(
        std::format(
          "{}:{}:{}: {}",
          error.get_string("file"),
          static_cast<int>(error.get_number("line", 0)),
          static_cast<int>(error.get_number("column", 0)),
          error.get_string("message")
        )
      );
      const std::string suggestion = error.get_string("suggestion");
      if (!suggestion.empty()) {
        ctx_.log_error(std::format("  提示：{}", suggestion));
      }
    }
  }

  /** 当前根组件 IR 块。 */
  [[nodiscard]] std::shared_ptr<Json> root_block() const {
    const auto it = ctx_.blocks.find(ctx_.rootId);
    return it == ctx_.blocks.end() ? nullptr : it->second;
  }

  /** 窗口或快照内容尺寸。 */
  [[nodiscard]] std::pair<int, int> preview_size() const {
    const auto block = root_block();
    int width = 720;
    int height = 480;
    if (block) {
      const auto &preview = block->at("preview");
      if (preview.find("width")) {
        width = static_cast<int>(preview.get_number("width"));
      }
      if (preview.find("height")) {
        height = static_cast<int>(preview.get_number("height"));
      }
    }
    if (override_width_ > 0) {
      width = override_width_;
    }
    if (override_height_ > 0) {
      height = override_height_;
    }
    return { width, height };
  }

  /** 设置覆盖的快照/窗口尺寸。 */
  void set_size_override(const int width, const int height) {
    override_width_ = width;
    override_height_ = height;
  }

  /** 当前是否已有可用界面。 */
  [[nodiscard]] bool has_ui() const noexcept {
    return has_good_;
  }

private:
  PreviewContext ctx_;                // 预览状态和 IR
  Widget *content_ = nullptr;         // 承载控件树的窗口内容根
  Widget *current_staging_ = nullptr; // 当前显示的控件树包裹层
  bool has_good_ = false;             // 是否有可显示的界面
  int override_width_ = 0;            // 命令行覆盖宽度
  int override_height_ = 0;           // 命令行覆盖高度

  bool install(
    std::map<std::string, std::shared_ptr<Json>> new_blocks,
    const std::string &new_root,
    const int new_build
  ) {
    if (!content_) {
      ctx_.log_error("预览内容根尚未设置");
      return false;
    }
    const int previous_build = ctx_.build;
    (void)previous_build;
    auto old_blocks = ctx_.blocks;
    const std::string old_root = ctx_.rootId;
    const int old_build = ctx_.build;
    auto old_groups = std::move(ctx_.groups);
    ctx_.groups.clear();
    auto old_instances = std::move(ctx_.activeInstances);
    ctx_.activeInstances.clear();
    if (has_good_) {
      // 保存旧实例状态，供新树按路径/名称/类型恢复
      for (const auto &instance : old_instances) {
        if (!instance) {
          continue;
        }
        auto &entry = ctx_.savedStates[instance->pathKey];
        for (const auto &state : instance->block->at("states").array()) {
          const std::string name = state.get_string("name");
          const auto it = instance->states.find(name);
          if (it == instance->states.end()) {
            continue;
          }
          entry[name] = SavedState { state.at("type").dump(), it->second->value };
        }
      }
    }
    ctx_.blocks = std::move(new_blocks);
    ctx_.rootId = new_root;
    ctx_.build = new_build;

    auto *const staging = new Widget(content_);
    staging->set_layout(new ui::layout::LayersLayout());
    auto new_group = ctx_.new_group();
    bool ok = true;
    try {
      Builder builder(ctx_);
      const auto block = ctx_.blocks.at(new_root);
      builder.build_root(block, staging, new_group);
    } catch (const std::exception &error) {
      ctx_.log_error(std::format("界面构建失败：{}", error.what()));
      ok = false;
    } catch (...) {
      ctx_.log_error("界面构建发生未知异常");
      ok = false;
    }
    if (!ok) {
      ctx_.clear_effects();
      ctx_.blocks = std::move(old_blocks);
      ctx_.rootId = old_root;
      ctx_.build = old_build;
      ctx_.groups = std::move(old_groups);
      ctx_.activeInstances = std::move(old_instances);
      content_->remove_widget(staging);
      return false;
    }
    // 构建成功再断开旧树订阅并移除旧树
    for (const auto &group : old_groups) {
      if (group) {
        group->clear();
      }
    }
    if (current_staging_) {
      content_->remove_widget(current_staging_);
    }
    current_staging_ = staging;
    has_good_ = true;
    if (ctx_.requestRedraw) {
      ctx_.requestRedraw();
    }
    return true;
  }
};

/** 离屏快照宿主：不接平台窗口。 */
class PreviewHost final : public ui::WindowBase {
public:
  using WindowBase::WindowBase;
};

struct Options {
  std::string host = "127.0.0.1";
  unsigned short port = 37921;
  std::string ir_file;
  std::string component;
  std::string snapshot;
  std::string metadata;
  std::vector<std::string> states;
  long long time_ms = 0;
  int width = 0;
  int height = 0;
  bool verbose = false;
  bool dump_tree = false;
  bool list_components = false;
};

void print_usage() {
  std::cout
    << "用法：\n"
    << "  yuri-ui-preview --ir <ir.json> [--component <id>] [--snapshot <out.png>]\n"
    << "      [--state normal|hover|active|disabled] [--states normal,hover,active,disabled]\n"
    << "      [--time-ms <毫秒>] [--width <n>] [--height <n>] [--dump-tree]\n"
    << "  yuri-ui-preview --ir <ir.json> --list-components\n"
    << "  yuri-ui-preview [--host 127.0.0.1] [--port 37921] [--metadata <yuri-ui.json>]\n"
    << "\n"
    << "无窗口调试：\n"
    << "  --state <状态>   强制控件树内全部 StyleBox 使用指定状态，可重复指定\n"
    << "  --states <列表>  逗号分隔多个状态，每个状态生成一张带状态后缀的快照\n"
    << "  --time-ms <毫秒> 快照前虚拟推进关键帧/过渡时间，无需等待真实时间或打开窗口\n"
    << "  --dump-tree      打印控件树类型、几何和可见性，便于无窗口核对布局\n"
    << "  --list-components 列出 IR 中的组件 id 与类名，便于配合 --component 使用\n";
}

std::optional<Options> parse_options(const int argc, char **argv) {
  Options options;
  options.metadata = "metadata/yuri-ui.json";
#ifdef YURI_METADATA_PATH
  options.metadata = YURI_METADATA_PATH;
#endif
  for (int i = 1; i < argc; i++) {
    const std::string arg = argv[i];
    const auto next = [&](std::string &target) -> bool {
      if (i + 1 >= argc) {
        std::cerr << std::format("[preview] 选项 {} 缺少参数\n", arg);
        return false;
      }
      target = argv[++i];
      return true;
    };
    if (arg == "--help" || arg == "-h") {
      print_usage();
      return std::nullopt;
    }
    if (arg == "--host") {
      if (!next(options.host)) {
        return std::nullopt;
      }
    } else if (arg == "--port") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      options.port = static_cast<unsigned short>(std::stoi(value));
    } else if (arg == "--ir") {
      if (!next(options.ir_file)) {
        return std::nullopt;
      }
    } else if (arg == "--component") {
      if (!next(options.component)) {
        return std::nullopt;
      }
    } else if (arg == "--snapshot") {
      if (!next(options.snapshot)) {
        return std::nullopt;
      }
    } else if (arg == "--metadata") {
      if (!next(options.metadata)) {
        return std::nullopt;
      }
    } else if (arg == "--width") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      options.width = std::stoi(value);
    } else if (arg == "--height") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      options.height = std::stoi(value);
    } else if (arg == "--state") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      options.states.push_back(value);
    } else if (arg == "--states") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      std::size_t start = 0;
      while (start <= value.size()) {
        const auto comma = value.find(',', start);
        const auto end = comma == std::string::npos ? value.size() : comma;
        if (end > start) {
          options.states.push_back(value.substr(start, end - start));
        }
        if (comma == std::string::npos) {
          break;
        }
        start = comma + 1;
      }
    } else if (arg == "--time-ms") {
      std::string value;
      if (!next(value)) {
        return std::nullopt;
      }
      try {
        options.time_ms = std::stoll(value);
      } catch (...) {
        std::cerr << std::format("[preview] --time-ms 需要整数毫秒：{}\n", value);
        return std::nullopt;
      }
      if (options.time_ms < 0) {
        std::cerr << "[preview] --time-ms 不能为负数\n";
        return std::nullopt;
      }
    } else if (arg == "--dump-tree") {
      options.dump_tree = true;
    } else if (arg == "--list-components") {
      options.list_components = true;
    } else if (arg == "--verbose") {
      options.verbose = true;
    } else {
      std::cerr << std::format("[preview] 未知参数 {}\n", arg);
      print_usage();
      return std::nullopt;
    }
  }
  return options;
}

int run_main(const int argc, char **argv) {
  const auto parsed = parse_options(argc, argv);
  if (!parsed) {
    return 2;
  }
  const Options &options = *parsed;

  PreviewDocument doc;
  doc.context().load_metadata(options.metadata);
  doc.context().verbose = options.verbose;
  if (options.width > 0 || options.height > 0) {
    doc.set_size_override(options.width, options.height);
  }

  if (!options.ir_file.empty()) {
    std::ifstream file(options.ir_file, std::ios::binary);
    if (!file) {
      std::cerr << std::format("[preview] 无法打开 IR 文件 {}\n", options.ir_file);
      return 2;
    }
    const std::string content(
      (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()
    );
    Json ir;
    try {
      ir = Json::parse(content);
    } catch (const std::exception &error) {
      std::cerr << std::format("[preview] IR JSON 解析失败：{}\n", error.what());
      return 2;
    }

    if (options.list_components) {
      for (const auto &[id, block] : ir.at("blocks").object()) {
        std::cout << std::format("{}  {}\n", id, block.get_string("className"));
      }
      if (options.snapshot.empty()) {
        return 0;
      }
    }

    if (!options.snapshot.empty()) {
      std::vector<std::string> states = options.states;
      if (states.empty()) {
        states.emplace_back("normal");
      }
      const bool multiple = states.size() > 1;
      const auto parse_debug_state =
        [](const std::string &name, std::optional<ui::style::DebugState> &out) -> bool {
        if (name == "normal") {
          out = std::nullopt;
        } else if (name == "hover") {
          out = ui::style::DebugState::Hover;
        } else if (name == "active") {
          out = ui::style::DebugState::Active;
        } else if (name == "disabled") {
          out = ui::style::DebugState::Disabled;
        } else {
          return false;
        }
        return true;
      };
      const auto with_state_suffix =
        [](const std::string &path, const std::string &state, const bool suffix) -> std::string {
        if (!suffix) {
          return path;
        }
        const auto dot = path.find_last_of('.');
        const auto slash = path.find_last_of("/\\");
        if (dot == std::string::npos || (slash != std::string::npos && dot < slash)) {
          return path + "." + state;
        }
        return path.substr(0, dot) + "." + state + path.substr(dot);
      };

      for (const std::string &state : states) {
        std::optional<ui::style::DebugState> debug_state;
        if (!parse_debug_state(state, debug_state)) {
          std::cerr << std::format(
            "[preview] 未知状态 {}，可选 normal、hover、active、disabled\n", state
          );
          return 2;
        }
        auto content_widget = std::make_unique<Widget>();
        content_widget->set_layout(new ui::layout::LayersLayout());
        PreviewHost host(std::move(content_widget));
        host.on_resize(720, 480);
        PreviewDocument state_doc;
        state_doc.context().load_metadata(options.metadata);
        state_doc.context().verbose = options.verbose;
        if (options.width > 0 || options.height > 0) {
          state_doc.set_size_override(options.width, options.height);
        }
        state_doc.set_content(&host.content());
        state_doc.context().requestRedraw = [&host] {
          host.request_redraw();
        };
        // 强制状态在构建前生效，避免无窗口快照还要等待过渡或模拟点击。
        ui::style::set_style_debug_state(debug_state);
        if (!state_doc.load_full(ir, options.component)) {
          ui::style::set_style_debug_state(std::nullopt);
          return 1;
        }
        const auto [width, height] = state_doc.preview_size();
        host.on_resize(static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height));
        if (options.time_ms > 0) {
          ui::seek_animations(host, static_cast<double>(options.time_ms));
        }
        if (options.dump_tree) {
          host.content().update_layout();
          std::cout << ui::dsl::dump(host.content());
        }
        const std::string out_path = with_state_suffix(options.snapshot, state, multiple);
        if (!ui::save_capture(host, out_path, 0xffffffffu, 1.f)) {
          ui::style::set_style_debug_state(std::nullopt);
          std::cerr << std::format("[preview] 写入快照失败 {}\n", out_path);
          return 2;
        }
        std::cout << std::format(
          "[preview] 快照已保存 {}（state={}，time-ms={}）\n", out_path, state, options.time_ms
        );
        ui::style::set_style_debug_state(std::nullopt);
      }
      return 0;
    }

    int code = 0;
    Application::create([&](const Application &app) {
      ui::Window window(720, 480, "Yuri UI Preview");
      window.content().set_layout(new ui::layout::LayersLayout());
      doc.set_content(&window.content());
      doc.context().requestRedraw = [&window] {
        window.request_redraw();
      };
      const bool ok = doc.load_full(ir, options.component);
      if (ok) {
        const auto [width, height] = doc.preview_size();
        window.set_content_size(
          static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)
        );
      }
      window.show();
      app.run();
      code = ok ? 0 : 1;
    });
    return code;
  }

  // IPC 模式：等待 yuc watch 连接并发送 UI IR
  int code = 0;
  Application::create([&](const Application &app) {
    ui::Window window(720, 480, "Yuri UI Preview");
    window.content().set_layout(new ui::layout::LayersLayout());
    doc.set_content(&window.content());
    doc.context().requestRedraw = [&window] {
      window.request_redraw();
    };
    window.show();

    auto *server = new PreviewServer();
    server->start(options.host, options.port, [&doc, &window](std::string line) {
      ui::dispatcher.post([&doc, &window, line = std::move(line)]() mutable {
        Json message;
        try {
          message = Json::parse(line);
        } catch (const std::exception &error) {
          doc.context().log_error(std::format("IPC 消息解析失败：{}", error.what()));
          return;
        }
        const std::string type = message.get_string("type");
        if (type == "ir") {
          const auto *const ir = message.find("ir");
          if (ir && doc.load_full(*ir)) {
            const auto [width, height] = doc.preview_size();
            window.set_content_size(
              static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)
            );
            window.request_redraw();
          }
        } else if (type == "update") {
          if (doc.load_update(message)) {
            const auto [width, height] = doc.preview_size();
            window.set_content_size(
              static_cast<std::uint32_t>(width), static_cast<std::uint32_t>(height)
            );
            window.request_redraw();
          }
        } else if (type == "diagnostics") {
          doc.show_diagnostics(message);
        }
      });
    });
    app.run();
    code = 0;
  });
  return code;
}

} // namespace yuri::preview

extern "C++" int main(const int argc, char **argv) {
  return yuri::preview::run_main(argc, argv);
}
