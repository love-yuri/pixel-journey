//
// 预览器使用的轻量 JSON 解析器：解析 UI IR、预览数据和 IPC 消息。
//

export module yuri.preview.json;

import std;

export namespace yuri::preview {

/** 动态类型 JSON 值，对象按声明顺序保存字段。 */
class Json {
public:
  /** 值类型。 */
  enum class Kind : unsigned char {
    Null,   // 空值
    Bool,   // 布尔
    Number, // 数字
    String, // 字符串
    Array,  // 数组
    Object, // 对象
  };

  /** 构建空值。 */
  Json() = default;

  /** 构建布尔值。 */
  explicit Json(const bool value) : kind_(Kind::Bool), bool_(value) {
  }

  /** 构建数字。 */
  explicit Json(const double value) : kind_(Kind::Number), number_(value) {
  }

  /** 构建字符串。 */
  explicit Json(std::string value) : kind_(Kind::String), string_(std::move(value)) {
  }

  /** 构建数组。 */
  explicit Json(std::vector<Json> values) : kind_(Kind::Array), array_(std::move(values)) {
  }

  /** 构建对象。 */
  explicit Json(std::vector<std::pair<std::string, Json>> fields) :
    kind_(Kind::Object), object_(std::move(fields)) {
  }

  /** 获取值类型。 */
  [[nodiscard]] Kind kind() const noexcept {
    return kind_;
  }

  /** 判断为空值。 */
  [[nodiscard]] bool is_null() const noexcept {
    return kind_ == Kind::Null;
  }

  /** 判断为布尔。 */
  [[nodiscard]] bool is_bool() const noexcept {
    return kind_ == Kind::Bool;
  }

  /** 判断为数字。 */
  [[nodiscard]] bool is_number() const noexcept {
    return kind_ == Kind::Number;
  }

  /** 判断为字符串。 */
  [[nodiscard]] bool is_string() const noexcept {
    return kind_ == Kind::String;
  }

  /** 判断为数组。 */
  [[nodiscard]] bool is_array() const noexcept {
    return kind_ == Kind::Array;
  }

  /** 判断为对象。 */
  [[nodiscard]] bool is_object() const noexcept {
    return kind_ == Kind::Object;
  }

  /** 读取布尔值，类型不符时返回默认值。 */
  [[nodiscard]] bool boolean(const bool fallback = false) const noexcept {
    return kind_ == Kind::Bool ? bool_ : fallback;
  }

  /** 读取数字，类型不符时返回默认值。 */
  [[nodiscard]] double number(const double fallback = 0.0) const noexcept {
    return kind_ == Kind::Number ? number_ : fallback;
  }

  /** 读取字符串，类型不符时返回空字符串。 */
  [[nodiscard]] const std::string &string() const noexcept {
    static const std::string empty;
    return kind_ == Kind::String ? string_ : empty;
  }

  /** 读取数组，类型不符时返回空数组。 */
  [[nodiscard]] const std::vector<Json> &array() const noexcept {
    static const std::vector<Json> empty;
    return kind_ == Kind::Array ? array_ : empty;
  }

  /** 读取对象字段列表，类型不符时返回空列表。 */
  [[nodiscard]] const std::vector<std::pair<std::string, Json>> &object() const noexcept {
    static const std::vector<std::pair<std::string, Json>> empty;
    return kind_ == Kind::Object ? object_ : empty;
  }

  /**
   * 查找对象字段。
   * @param key 字段名
   * @return 字段值，不存在或不是对象时返回空指针
   */
  [[nodiscard]] const Json *find(const std::string_view key) const noexcept {
    if (kind_ != Kind::Object) {
      return nullptr;
    }
    for (const auto &[name, value] : object_) {
      if (name == key) {
        return &value;
      }
    }
    return nullptr;
  }

  /**
   * 读取对象字段，不存在时返回空值单例。
   * @param key 字段名
   * @return 字段值
   */
  [[nodiscard]] const Json &at(const std::string_view key) const noexcept {
    if (const auto *const value = find(key)) {
      return *value;
    }
    static const Json null_value;
    return null_value;
  }

  /**
   * 读取对象字段布尔值。
   * @param key 字段名
   * @param fallback 默认值
   */
  [[nodiscard]] bool
  get_bool(const std::string_view key, const bool fallback = false) const noexcept {
    return at(key).boolean(fallback);
  }

  /**
   * 读取对象字段数字。
   * @param key 字段名
   * @param fallback 默认值
   */
  [[nodiscard]] double
  get_number(const std::string_view key, const double fallback = 0.0) const noexcept {
    return at(key).number(fallback);
  }

  /**
   * 读取对象字段字符串。
   * @param key 字段名
   * @param fallback 默认值
   */
  [[nodiscard]] std::string
  get_string(const std::string_view key, const std::string_view fallback = {}) const {
    const auto &value = at(key);
    return value.is_string() ? value.string() : std::string(fallback);
  }

  /**
   * 读取数组下标元素。
   * @param index 下标
   * @return 元素，越界时返回空值单例
   */
  [[nodiscard]] const Json &at(const std::size_t index) const noexcept {
    if (kind_ != Kind::Array || index >= array_.size()) {
      static const Json null_value;
      return null_value;
    }
    return array_[index];
  }

  /** 数组长度。 */
  [[nodiscard]] std::size_t size() const noexcept {
    if (kind_ == Kind::Array) {
      return array_.size();
    }
    if (kind_ == Kind::Object) {
      return object_.size();
    }
    return 0;
  }

  /** 解析 JSON 文本。 */
  [[nodiscard]] static Json parse(const std::string_view source);

  /**
   * 序列化 JSON 文本。
   * @return 紧凑 JSON
   */
  [[nodiscard]] std::string dump() const;

  /** 布尔值比较。 */
  [[nodiscard]] bool operator==(const Json &other) const;

  /** 跳过空白字符。 */
  static void skip_ws(const std::string_view source, std::size_t &pos);

private:
  Kind kind_ = Kind::Null;                           // 值类型
  bool bool_ = false;                                // 布尔值
  double number_ = 0.0;                              // 数字
  std::string string_;                               // 字符串
  std::vector<Json> array_;                          // 数组
  std::vector<std::pair<std::string, Json>> object_; // 对象字段
};

namespace detail {

void append_utf8(std::string &out, const std::uint32_t codepoint) {
  if (codepoint <= 0x7f) {
    out.push_back(static_cast<char>(codepoint));
  } else if (codepoint <= 0x7ff) {
    out.push_back(static_cast<char>(0xc0 | (codepoint >> 6)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  } else if (codepoint <= 0xffff) {
    out.push_back(static_cast<char>(0xe0 | (codepoint >> 12)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  } else {
    out.push_back(static_cast<char>(0xf0 | (codepoint >> 18)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3f)));
    out.push_back(static_cast<char>(0x80 | (codepoint & 0x3f)));
  }
}

std::uint32_t parse_hex4(const std::string_view source, const std::size_t pos) {
  if (pos + 4 > source.size()) {
    throw std::runtime_error("JSON 字符串中的 \\u 转义不完整");
  }
  std::uint32_t value = 0;
  for (std::size_t i = 0; i < 4; i++) {
    const char ch = source[pos + i];
    value <<= 4;
    if (ch >= '0' && ch <= '9') {
      value |= static_cast<std::uint32_t>(ch - '0');
    } else if (ch >= 'a' && ch <= 'f') {
      value |= static_cast<std::uint32_t>(ch - 'a' + 10);
    } else if (ch >= 'A' && ch <= 'F') {
      value |= static_cast<std::uint32_t>(ch - 'A' + 10);
    } else {
      throw std::runtime_error("JSON 字符串中的 \\u 转义包含非法字符");
    }
  }
  return value;
}

std::string parse_string(const std::string_view source, std::size_t &pos) {
  if (pos >= source.size() || source[pos] != '"') {
    throw std::runtime_error("JSON 字符串缺少引号");
  }
  pos++;
  std::string out;
  while (pos < source.size()) {
    const char ch = source[pos++];
    if (ch == '"') {
      return out;
    }
    if (ch != '\\') {
      out.push_back(ch);
      continue;
    }
    if (pos >= source.size()) {
      throw std::runtime_error("JSON 字符串转义不完整");
    }
    const char escaped = source[pos++];
    switch (escaped) {
      case '"': out.push_back('"'); break;
      case '\\': out.push_back('\\'); break;
      case '/': out.push_back('/'); break;
      case 'b': out.push_back('\b'); break;
      case 'f': out.push_back('\f'); break;
      case 'n': out.push_back('\n'); break;
      case 'r': out.push_back('\r'); break;
      case 't': out.push_back('\t'); break;
      case 'u': {
        std::uint32_t cp = parse_hex4(source, pos);
        pos += 4;
        if (
          cp >= 0xd800 && cp <= 0xdbff && pos + 6 <= source.size() && source[pos] == '\\'
          && source[pos + 1] == 'u'
        ) {
          pos += 2;
          const std::uint32_t low = parse_hex4(source, pos);
          pos += 4;
          if (low >= 0xdc00 && low <= 0xdfff) {
            cp = 0x10000 + ((cp - 0xd800) << 10) + (low - 0xdc00);
          }
        }
        append_utf8(out, cp);
        break;
      }
      default: throw std::runtime_error("JSON 字符串包含未知转义");
    }
  }
  throw std::runtime_error("JSON 字符串未闭合");
}

Json parse_value(const std::string_view source, std::size_t &pos) {
  Json::skip_ws(source, pos);
  if (pos >= source.size()) {
    throw std::runtime_error("JSON 意外结束");
  }
  const char ch = source[pos];
  if (ch == '{') {
    pos++;
    std::vector<std::pair<std::string, Json>> fields;
    Json::skip_ws(source, pos);
    if (pos < source.size() && source[pos] == '}') {
      pos++;
      return Json(std::move(fields));
    }
    for (;;) {
      Json::skip_ws(source, pos);
      std::string key = parse_string(source, pos);
      Json::skip_ws(source, pos);
      if (pos >= source.size() || source[pos] != ':') {
        throw std::runtime_error("JSON 对象缺少冒号");
      }
      pos++;
      Json value = parse_value(source, pos);
      fields.emplace_back(std::move(key), std::move(value));
      Json::skip_ws(source, pos);
      if (pos >= source.size()) {
        throw std::runtime_error("JSON 对象未闭合");
      }
      if (source[pos] == ',') {
        pos++;
        continue;
      }
      if (source[pos] == '}') {
        pos++;
        return Json(std::move(fields));
      }
      throw std::runtime_error("JSON 对象缺少逗号或右花括号");
    }
  }
  if (ch == '[') {
    pos++;
    std::vector<Json> items;
    Json::skip_ws(source, pos);
    if (pos < source.size() && source[pos] == ']') {
      pos++;
      return Json(std::move(items));
    }
    for (;;) {
      items.push_back(parse_value(source, pos));
      Json::skip_ws(source, pos);
      if (pos >= source.size()) {
        throw std::runtime_error("JSON 数组未闭合");
      }
      if (source[pos] == ',') {
        pos++;
        continue;
      }
      if (source[pos] == ']') {
        pos++;
        return Json(std::move(items));
      }
      throw std::runtime_error("JSON 数组缺少逗号或右方括号");
    }
  }
  if (ch == '"') {
    return Json(parse_string(source, pos));
  }
  if (source.substr(pos, 4) == "true") {
    pos += 4;
    return Json(true);
  }
  if (source.substr(pos, 5) == "false") {
    pos += 5;
    return Json(false);
  }
  if (source.substr(pos, 4) == "null") {
    pos += 4;
    return Json();
  }
  // 数字
  const std::size_t start = pos;
  if (source[pos] == '-') {
    pos++;
  }
  while (
    pos < source.size()
    && ((source[pos] >= '0' && source[pos] <= '9') || source[pos] == '.' || source[pos] == 'e' || source[pos] == 'E' || source[pos] == '+' || source[pos] == '-')) {
    pos++;
  }
  if (start == pos) {
    throw std::runtime_error(std::format("JSON 位置 {} 处出现未知字符", pos));
  }
  try {
    const std::string text(source.substr(start, pos - start));
    std::size_t used = 0;
    const double value = std::stod(text, &used);
    if (used != text.size()) {
      throw std::runtime_error("bad number");
    }
    return Json(value);
  } catch (...) {
    throw std::runtime_error(std::format("JSON 位置 {} 处的数字无效", start));
  }
}

void dump_string(std::string &out, const std::string_view text) {
  out.push_back('"');
  for (const char ch : text) {
    switch (ch) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default: out.push_back(ch); break;
    }
  }
  out.push_back('"');
}

void dump_value(std::string &out, const Json &value) {
  switch (value.kind()) {
    case Json::Kind::Null: out += "null"; break;
    case Json::Kind::Bool: out += value.boolean() ? "true" : "false"; break;
    case Json::Kind::Number: out += std::format("{}", value.number()); break;
    case Json::Kind::String: dump_string(out, value.string()); break;
    case Json::Kind::Array: {
      out.push_back('[');
      bool first = true;
      for (const auto &item : value.array()) {
        if (!first) {
          out.push_back(',');
        }
        first = false;
        dump_value(out, item);
      }
      out.push_back(']');
      break;
    }
    case Json::Kind::Object: {
      out.push_back('{');
      bool first = true;
      for (const auto &[key, field] : value.object()) {
        if (!first) {
          out.push_back(',');
        }
        first = false;
        dump_string(out, key);
        out.push_back(':');
        dump_value(out, field);
      }
      out.push_back('}');
      break;
    }
  }
}

} // namespace detail

void Json::skip_ws(const std::string_view source, std::size_t &pos) {
  while (
    pos < source.size()
    && (source[pos] == ' ' || source[pos] == '\n' || source[pos] == '\r' || source[pos] == '\t')) {
    pos++;
  }
}

Json Json::parse(const std::string_view source) {
  std::size_t pos = 0;
  Json value = detail::parse_value(source, pos);
  skip_ws(source, pos);
  if (pos != source.size()) {
    throw std::runtime_error(std::format("JSON 末尾存在多余内容（位置 {}）", pos));
  }
  return value;
}

std::string Json::dump() const {
  std::string out;
  detail::dump_value(out, *this);
  return out;
}

bool Json::operator==(const Json &other) const {
  if (kind_ != other.kind_) {
    return false;
  }
  switch (kind_) {
    case Kind::Null: return true;
    case Kind::Bool: return bool_ == other.bool_;
    case Kind::Number: return number_ == other.number_;
    case Kind::String: return string_ == other.string_;
    case Kind::Array: return array_ == other.array_;
    case Kind::Object: return object_ == other.object_;
  }
  return false;
}

} // namespace yuri::preview
