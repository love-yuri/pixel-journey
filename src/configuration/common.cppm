
/**
 * 基础配置
 */

export module yuri.configuration:common;

namespace yuri {

#ifdef NDEBUG
export constexpr bool is_debug_mode = false; // Release 模式关闭调试日志与 Vulkan 校验层
#else
export constexpr bool is_debug_mode = true; // Debug 模式开启调试日志与 Vulkan 校验层
#endif

} // namespace yuri
