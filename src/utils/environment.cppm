//
// 跨平台环境变量读取：Windows 走宽字符 Win32 API，Linux/Android 读取 /proc/self/environ，
// 不使用已弃用的 CRT getenv。
//

export module yuri.utils:environment;

import std;
#ifdef _WIN32
import win32;
#endif

export namespace yuri::env {

/**
 * 读取环境变量。不存在或值为空时返回空值。
 * @param name 环境变量名（UTF-8）
 * @return 环境变量值
 */
[[nodiscard]] inline std::optional<std::string> get(const std::string_view name) noexcept {
  if (name.empty()) {
    return std::nullopt;
  }
#ifdef _WIN32
  return win32::get_environment_variable(name);
#else
  try {
    std::ifstream file("/proc/self/environ", std::ios::binary);
    if (!file) {
      return std::nullopt;
    }
    const std::string data(
      (std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>()
    );
    std::size_t pos = 0;
    while (pos < data.size()) {
      const std::size_t end = data.find('\0', pos);
      const std::size_t entry_end = end == std::string::npos ? data.size() : end;
      const std::string_view entry(data.data() + pos, entry_end - pos);
      const std::size_t equals = entry.find('=');
      if (equals != std::string_view::npos && entry.substr(0, equals) == name) {
        return std::string(entry.substr(equals + 1));
      }
      pos = entry_end + 1;
    }
  } catch (...) {
  }
  return std::nullopt;
#endif
}

} // namespace yuri::env
