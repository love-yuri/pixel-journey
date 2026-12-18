  //
// RHI 渲染硬件抽象层聚合导出与后端工厂
//

export module yuri.graphics.rhi;

export import yuri.graphics.rhi.core;

import yuri.graphics.rhi.vulkan;
#ifdef __ANDROID__
import yuri.graphics.rhi.gles;
#endif
#ifdef _WIN32
import yuri.graphics.rhi.dx11;
#endif
import std;

export namespace yuri::graphics::rhi {

/** 当前平台默认使用的图形后端：Android 使用 OpenGL ES，Windows 使用 Direct3D 11，其余使用 Vulkan。 */
#ifdef _WIN32
constexpr auto kDefaultBackend = BackendType::Direct3D11;
#elif defined(__ANDROID__)
constexpr auto kDefaultBackend = BackendType::OpenGLES3;
#else
constexpr auto kDefaultBackend = BackendType::Vulkan;
#endif

/**
 * 创建指定类型的图形后端设备。
 * @param backend 目标图形后端
 * @return 渲染设备实例
 * @throws std::runtime_error 当前平台不支持所选后端时抛出
 */
[[nodiscard]] std::unique_ptr<RenderDevice> create_device(BackendType backend = kDefaultBackend);

/**
 * 在首次调用 default_device() 之前指定进程默认渲染后端。
 * @param backend 目标图形后端
 */
void set_default_backend(BackendType backend) noexcept;

/**
 * 获取进程全局默认渲染设备（按需延迟创建）。
 * @return 全局默认 RenderDevice 引用
 */
[[nodiscard]] RenderDevice &default_device();

} // namespace yuri::graphics::rhi

namespace yuri::graphics::rhi {

BackendType selected_default_backend = kDefaultBackend; // default_device() 首次创建时采用的后端

void set_default_backend(const BackendType backend) noexcept {
  selected_default_backend = backend;
}

std::unique_ptr<RenderDevice> create_device(const BackendType backend) {
  switch (backend) {
    case BackendType::Vulkan: return vulkan::create_vulkan_device();
    case BackendType::OpenGLES3:
#ifdef __ANDROID__
      return gles::create_gles_device();
#else
      throw std::runtime_error("OpenGL ES 3 后端仅支持 Android");
#endif
    case BackendType::Direct3D11:
#ifdef _WIN32
      return dx11::create_dx11_device();
#else
      throw std::runtime_error(
        "Direct3D 11 渲染后端仅支持 Windows 平台，请使用 BackendType::Vulkan"
      );
#endif
  }
  throw std::runtime_error("未知的图形后端类型");
}

RenderDevice &default_device() {
  static std::unique_ptr<RenderDevice> device = create_device(selected_default_backend);
  return *device;
}

} // namespace yuri::graphics::rhi
