//
// 后端无关的 RHI 渲染硬件抽象层（面向 Vulkan 与未来 Direct3D 11 统一设计）
//

export module yuri.graphics.rhi.core;
import yuri.graphics.types;
import yuri.graphics.canvas;
import yuri.platform;
import std;
import yuri.profiling;

export namespace yuri::graphics::rhi {

// 原生窗口句柄由平台抽象层定义，各渲染后端按句柄类型创建自己的渲染表面
using platform::NativeWindowHandle;

/** 图形后端类型。 */
enum class BackendType : std::uint8_t {
  Vulkan,     // Vulkan 1.3/1.4 图形后端
  Direct3D11, // Direct3D 11 图形后端
  OpenGLES3,  // Android EGL / OpenGL ES 3.1 及以上
};

/** 交换链呈现模式（映射 Vulkan PresentModeKHR 与 DXGI SyncInterval/Tearing）。 */
enum class PresentMode : std::uint8_t {
  Fifo,      // 垂直同步（VSync）
  Mailbox,   // 低延迟三缓冲（无撕裂）
  Immediate, // 立即呈现（无锁最大帧率）
};

/** 像素格式枚举（映射 VkFormat 与 DXGI_FORMAT）。 */
enum class PixelFormat : std::uint8_t {
  BGRA8Unorm, // VK_FORMAT_B8G8R8A8_UNORM / DXGI_FORMAT_B8G8R8A8_UNORM
  RGBA8Unorm, // VK_FORMAT_R8G8B8A8_UNORM / DXGI_FORMAT_R8G8B8A8_UNORM
};

/** 交换链创建描述。 */
struct SwapchainDesc {
  NativeWindowHandle window {}; // 目标原生窗口句柄
  std::uint32_t width = 0;      // 帧缓冲宽度（像素），与 height 同时为 0 时取表面的当前尺寸
  std::uint32_t height = 0;     // 帧缓冲高度（像素）
  bool transparent = false;     // 是否请求透明预乘合成
  PresentMode present_mode = PresentMode::Fifo; // 期望的呈现模式
};

/** 窗口交换链抽象接口（对应 VulkanSwapchain / 未来的 Dx11Swapchain）。 */
class Swapchain {
public:
  virtual ~Swapchain() = default;

  /** 最近一次呈现的命令和资源统计。 */
  [[nodiscard]] const profiling::FrameCounters &counters() const noexcept {
    return counters_;
  }

  /**
   * 获取下一帧可绘制画布。
   * @param pace 为真时负责本轮同步等待，其余窗口限制取帧等待时间。
   * @return 指向本帧复用画布的指针，交换链过期或窗口最小化时返回空指针
   */
  [[nodiscard]] virtual Canvas *begin_frame(bool pace = true) = 0;

  /**
   * 上一次 begin_frame() 是否因为等待可用的帧缓冲超时而返回空指针。
   * 为真时交换链仍然有效，调用方稍后重试即可，不需要重建。
   */
  [[nodiscard]] virtual bool acquire_timed_out() const noexcept {
    return false;
  }

  /**
   * 提交本帧录制结果并呈现到窗口。
   * @param enable_gpu_timing 是否采集本帧 GPU 硬件时间戳耗时
   * @return 返回 true 表示需要重建交换链
   */
  [[nodiscard]] virtual bool end_frame(bool enable_gpu_timing = false) = 0;

  /**
   * 按新的帧缓冲尺寸重建交换链（窗口尺寸或缩放变化时调用）。
   * @param width 新的帧缓冲宽度（像素），为 0 时保留当前尺寸
   * @param height 新的帧缓冲高度（像素），为 0 时保留当前尺寸
   */
  virtual void recreate(std::uint32_t width = 0, std::uint32_t height = 0) = 0;

  /** 设置期望的呈现模式，将在下次 recreate 后生效。 */
  virtual void set_present_mode(PresentMode mode) = 0;

  /** 当前交换链帧缓冲宽度（像素）。 */
  [[nodiscard]] virtual std::uint32_t width() const noexcept = 0;

  /** 当前交换链帧缓冲高度（像素）。 */
  [[nodiscard]] virtual std::uint32_t height() const noexcept = 0;

  /** 取出上一轮完成帧的 GPU 执行耗时（毫秒），不可用时返回负值。 */
  [[nodiscard]] virtual float take_gpu_frame_ms() noexcept = 0;

protected:
  profiling::FrameCounters counters_ {}; // 当前窗口的帧统计
};

/** 离屏渲染目标抽象接口（支持多帧飞行无锁基准测试与 CPU 像素读回）。 */
class OffscreenTarget {
public:
  virtual ~OffscreenTarget() = default;

  /**
   * 获取下一个可用离屏帧槽位并初始化画布。
   * @return 本帧画布指针
   */
  [[nodiscard]] virtual Canvas *begin_frame() = 0;

  /**
   * 将本帧录制内容异步提交到 GPU 执行。
   * @param enable_gpu_timing 是否采集 GPU 硬件时间戳耗时
   */
  virtual void submit(bool enable_gpu_timing = false) = 0;

  /** 等待该离屏目标上全部飞行中的 GPU 帧执行完毕。 */
  virtual void wait_idle() = 0;

  /**
   * 将最近提交帧的预乘 BGRA8 像素读回至主机内存（适用于 Win32 分层窗口与测试校验）。
   * @param dst 目标缓冲区指针
   * @param row_bytes 每行字节跨度（至少 width * 4）
   * @return 是否读回成功
   */
  [[nodiscard]] virtual bool readback_bgra(void *dst, std::size_t row_bytes) = 0;

  /**
   * 将最近提交帧的预乘 RGBA8 像素读回至主机内存。
   * @param dst 目标缓冲区指针
   * @param row_bytes 每行字节跨度（至少 width * 4）
   * @return 是否读回成功
   */
  [[nodiscard]] virtual bool readback_rgba(void *dst, std::size_t row_bytes) = 0;

  /** 离屏目标宽度（像素）。 */
  [[nodiscard]] virtual std::uint32_t width() const noexcept = 0;

  /** 离屏目标高度（像素）。 */
  [[nodiscard]] virtual std::uint32_t height() const noexcept = 0;

  /** 取出最近完成的 GPU 帧耗时（毫秒），不可用时返回负值。 */
  [[nodiscard]] virtual float take_gpu_frame_ms() noexcept = 0;

  /** 获取可读的 RGBA 单层快照。 */
  [[nodiscard]] ImagePtr read_image() {
    const std::size_t row_bytes = static_cast<std::size_t>(width()) * 4u;
    std::vector<std::uint8_t> pixels(row_bytes * height());
    wait_idle();
    if (!readback_rgba(pixels.data(), row_bytes)) {
      return {};
    }
    return Image::from_premultiplied_rgba(
      static_cast<int>(width()), static_cast<int>(height()), std::move(pixels)
    );
  }

  /**
   * 接管一次性目标，返回仅供同设备 Canvas 采样的句柄，禁止读取其像素或尺寸。
   * 消费目标的所有权，防止之后的 begin_frame 覆盖被引用的纹理。
   * 后端不能共享时退回普通像素快照。
   */
  [[nodiscard]] static ImagePtr into_texture(std::unique_ptr<OffscreenTarget> target) {
    if (!target) {
      return {};
    }
    if (auto texture = target->detach_texture()) {
      return texture;
    }
    return target->read_image();
  }

protected:
  [[nodiscard]] virtual ImagePtr detach_texture() {
    return {};
  }
};

/** 渲染设备抽象接口（负责创建交换链、离屏目标与生命周期同步）。 */
class RenderDevice {
public:
  virtual ~RenderDevice() = default;

  /** 返回当前设备所实现的底层图形后端类型。 */
  [[nodiscard]] virtual BackendType backend_type() const noexcept = 0;

  [[nodiscard]] bool supports_scene() const noexcept {
    return backend_type() == BackendType::Direct3D11 || backend_type() == BackendType::OpenGLES3;
  }

  /** 在设备线程、两帧之间请求重建后端资源。供恢复与生命周期测试使用。 */
  virtual bool request_recovery() {
    return false;
  }

  /** 返回当前设备使用的 GPU 适配器名称。 */
  [[nodiscard]] virtual std::string_view adapter_name() const noexcept {
    return {};
  }

  /**
   * 为指定窗口创建交换链。
   * @param desc 交换链描述参数
   * @return 交换链实例
   */
  [[nodiscard]] virtual std::unique_ptr<Swapchain> create_swapchain(const SwapchainDesc &desc) = 0;

  /**
   * 创建离屏 GPU 渲染目标。
   * @param width 目标宽度（像素）
   * @param height 目标高度（像素）
   * @param frames_in_flight 飞行帧槽位数（1 用于同步读回，3 用于高吞吐基准测试）
   * @return 离屏渲染目标实例
   */
  [[nodiscard]] virtual std::unique_ptr<OffscreenTarget> create_offscreen_target(
    std::uint32_t width,
    std::uint32_t height,
    std::uint32_t frames_in_flight = 1
  ) = 0;

  /** 等待设备队列上的全部渲染任务完成。 */
  virtual void wait_idle() = 0;
};

} // namespace yuri::graphics::rhi
