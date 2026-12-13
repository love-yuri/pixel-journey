//
// RHI 渲染硬件抽象层聚合导出与后端工厂（支持按 BackendType 扩展 Direct3D11）
//

export module yuri.graphics.rhi;

export import yuri.graphics.rhi.core;

import yuri.graphics.rhi.vulkan;
import std;

export namespace yuri::graphics::rhi {

/**
 * 创建指定类型的图形后端设备。
 * @param backend 目标图形后端（当前支持 Vulkan，Direct3D11 预留扩展点）
 * @return 渲染设备实例
 * @throws std::runtime_error 请求尚未实现的后端时抛出
 */
[[nodiscard]] std::unique_ptr<RenderDevice>
create_device(BackendType backend = BackendType::Vulkan);

/**
 * 获取进程全局默认渲染设备（按需延迟创建）。
 * @return 全局默认 RenderDevice 引用
 */
[[nodiscard]] RenderDevice &default_device();

} // namespace yuri::graphics::rhi

namespace yuri::graphics::rhi {

std::unique_ptr<RenderDevice> create_device(const BackendType backend) {
  switch (backend) {
    case BackendType::Vulkan: return vulkan::create_vulkan_device();
    case BackendType::Direct3D11:
      throw std::runtime_error("Direct3D 11 渲染后端尚未实现，请使用 BackendType::Vulkan");
  }
  throw std::runtime_error("未知的图形后端类型");
}

RenderDevice &default_device() {
  static std::unique_ptr<RenderDevice> device = create_device(BackendType::Vulkan);
  return *device;
}

} // namespace yuri::graphics::rhi
