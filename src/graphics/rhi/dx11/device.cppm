//
// Direct3D 11 2D 渲染设备核心：着色器、管线状态、动态缓冲、字形图集、图片纹理、离屏图层与模糊
//

export module yuri.graphics.rhi.dx11:device;

import :shaders;
import :scene_pass;
import win32;
import yuri.graphics.types;
import yuri.graphics.text;
import yuri.graphics.canvas;
import yuri.configuration;
import yuri.log;
import yuri.utils;
import std;
import yuri.profiling;

export namespace yuri::graphics::rhi::dx11 {

/** 着色器视口变换常量（16 字节对齐，与 HLSL ViewportCB 逐位一致）。 */
struct alignas(16) ViewportConstants {
  float scale_x = 2.0f;   // 2 / (视口宽度 * 降采样)
  float scale_y = -2.0f;  // -2 / (视口高度 * 降采样)，DX11 NDC 纵轴向上
  float offset_x = -1.0f; // -1 - 视口原点横坐标 * scale_x
  float offset_y = 1.0f;  // +1 - 视口原点纵坐标 * scale_y
};

/** 模糊着色器常量（32 字节对齐，与 HLSL BlurCB 逐位一致）。 */
struct alignas(16) BlurConstants {
  float texel_width = 0.0f;  // 1 / 纹理宽度
  float texel_height = 0.0f; // 1 / 纹理高度
  float direction_x = 1.0f;  // 模糊方向的横向分量
  float direction_y = 0.0f;  // 模糊方向的纵向分量
  float radius = 1.0f;       // 单侧采样数
  float sigma = 1.0f;        // 高斯标准差（纹素）
  float reserved_0 = 0.0f;   // 对齐保留
  float reserved_1 = 0.0f;   // 对齐保留
};

/** 可自动扩容的动态 GPU 顶点/实例缓冲（通过 WRITE_DISCARD 零停顿流式上传）。 */
struct DynamicBuffer {
  win32::ComPtr<win32::ID3D11Buffer> buffer; // D3D11 动态缓冲对象
  std::size_t capacity = 0;                  // 当前字节容量
};

/** GPU 端驻留的 2D 纹理资源及其着色器资源视图。 */
struct GpuTexture {
  win32::ComPtr<win32::ID3D11Texture2D> texture;      // 纹理对象
  win32::ComPtr<win32::ID3D11ShaderResourceView> srv; // 采样视图
  std::uint32_t width = 0;                            // 纹理宽度
  std::uint32_t height = 0;                           // 纹理高度
  std::uint32_t mip_levels = 1;                       // mipmap 层数
  std::weak_ptr<Image> owner;                         // 所属图像，过期后纹理可回收
};

/** 可同时作为渲染目标与采样源的离屏图层纹理。 */
struct LayerTarget {
  win32::ComPtr<win32::ID3D11Texture2D> texture;      // 纹理对象
  win32::ComPtr<win32::ID3D11RenderTargetView> rtv;   // 渲染目标视图
  win32::ComPtr<win32::ID3D11ShaderResourceView> srv; // 采样视图
};

/** 某个图层槽位的一对纹理：color 保存图层内容与最终模糊结果，temp 保存中间结果。 */
struct LayerSlot {
  LayerTarget color;            // 图层颜色
  LayerTarget temp;             // 模糊中间结果
  std::uint32_t width = 0;      // 纹理宽度（64 像素对齐）
  std::uint32_t height = 0;     // 纹理高度（64 像素对齐）
  bool active = false;          // 本帧是否正被打开的图层占用
  bool used_last_frame = false; // 上一帧是否用到，决定下次录制前是否回收
  bool used_this_frame = false; // 本帧是否用到
};

/**
 * 检查 D3D11/DXGI 调用返回的 HRESULT，失败时抛出包含十六进制错误码的异常。
 * @param hr 系统调用返回值
 * @param action 操作说明
 * @throws std::runtime_error hr 为失败状态时抛出
 */
inline void check_hr(const win32::HRESULT hr, const std::string_view action) {
  if (win32::failed(hr)) {
    throw std::runtime_error(
      std::format("{} 失败 (HRESULT=0x{:08X})", action, static_cast<std::uint32_t>(hr))
    );
  }
}

/**
 * 一道可在 CPU 线程上阻塞等待的 GPU 围栏（D3D11.4）。
 * 系统或驱动不支持时 is_valid() 为假，调用方回退到轮询事件查询。
 */
class GpuFence final {
public:
  /** 构造无效围栏，供放入容器后再赋值。 */
  GpuFence() noexcept = default;

  /**
   * 为设备创建围栏与等待事件。
   * @param device 支持 D3D11.4 的设备，为空或创建失败时围栏无效
   */
  explicit GpuFence(win32::ID3D11Device5 *const device) noexcept {
    if (device == nullptr) {
      return;
    }
    if (
      win32::failed(device->CreateFence(
        0, win32::D3D11_FENCE_FLAG_NONE, win32::iid_of<win32::ID3D11Fence>(), fence_.put_void()
      ))
    ) {
      return;
    }
    // 自动复位事件：等待成功后自行复位，下一次等待不会被上一次的信号提前放行
    event_ = win32::CreateEventW(nullptr, win32::kFalse, win32::kFalse, nullptr);
    if (event_ == nullptr) {
      fence_.reset();
    }
  }

  /** 关闭等待事件。 */
  ~GpuFence() {
    if (event_ != nullptr) {
      win32::CloseHandle(event_);
    }
  }

  GpuFence(const GpuFence &) = delete;
  GpuFence &operator=(const GpuFence &) = delete;

  /** 移动构造，转移围栏与事件的所有权。 */
  GpuFence(GpuFence &&other) noexcept :
    fence_(std::move(other.fence_)), event_(std::exchange(other.event_, nullptr)),
    value_(other.value_), waited_value_(other.waited_value_) {
  }

  /** 移动赋值，释放自身资源后接管对方的所有权。 */
  GpuFence &operator=(GpuFence &&other) noexcept {
    if (this != &other) {
      if (event_ != nullptr) {
        win32::CloseHandle(event_);
      }
      fence_ = std::move(other.fence_);
      event_ = std::exchange(other.event_, nullptr);
      value_ = other.value_;
      waited_value_ = other.waited_value_;
    }
    return *this;
  }

  /** 围栏是否可用。 */
  [[nodiscard]] bool is_valid() const noexcept {
    return fence_ != nullptr;
  }

  /**
   * 在命令流上登记一个信号点，GPU 执行到此处时放行 wait()。
   * @param context 支持 D3D11.4 的设备上下文
   */
  void signal(win32::ID3D11DeviceContext4 *const context) const {
    ++value_;
    context->Signal(fence_.get(), value_);
  }

  /**
   * 阻塞到最近一次 signal() 登记的信号点被 GPU 执行，不占用处理器。
   * @return 是否通过围栏完成等待；登记事件失败时返回假，调用方改用轮询
   */
  [[nodiscard]] bool wait() const {
    if (value_ == waited_value_) {
      return true; // 自上次等待以来没有新的信号点
    }
    if (win32::failed(fence_->SetEventOnCompletion(value_, event_))) {
      return false;
    }
    if (win32::WaitForSingleObject(event_, 2000) != 0 || fence_->GetCompletedValue() < value_) {
      return false;
    }
    waited_value_ = value_;
    return true;
  }

private:
  win32::ComPtr<win32::ID3D11Fence> fence_; // GPU 围栏
  win32::HANDLE event_ = nullptr;           // 围栏到达信号值时触发的等待事件
  mutable std::uint64_t value_ = 0;         // 最近一次登记的信号值
  mutable std::uint64_t waited_value_ = 0;  // 已经等待过的信号值
};

/**
 * Direct3D 11 渲染设备内部核心：统一管理设备、上下文、着色器、管线状态、纹理与 DrawList 录制。
 */
class Dx11DeviceCore final {
public:
  /** 初始化 DXGI 工厂、硬件适配器、D3D11 设备、着色器、状态对象与 R8 字形图集。 */
  Dx11DeviceCore();

  /** 释放全部 D3D11 资源。 */
  ~Dx11DeviceCore();

  Dx11DeviceCore(const Dx11DeviceCore &) = delete;
  Dx11DeviceCore &operator=(const Dx11DeviceCore &) = delete;

  /** 获取底层 D3D11 设备。 */
  [[nodiscard]] win32::ID3D11Device *device() const noexcept {
    return device_.get();
  }

  /** 获取底层 D3D11 即时上下文。 */
  [[nodiscard]] win32::ID3D11DeviceContext *context() const noexcept {
    return context_.get();
  }

  /** 获取支持围栏信号的用户上下文；系统不支持 D3D11.4 时为空。 */
  [[nodiscard]] win32::ID3D11DeviceContext4 *context4() const noexcept {
    return context4_.get();
  }

  /** 获取支持创建围栏的设备接口；系统不支持 D3D11.4 时为空。 */
  [[nodiscard]] win32::ID3D11Device5 *device5() const noexcept {
    return device5_.get();
  }

  /** 获取 DXGI 工厂（支持 CreateSwapChainForHwnd 与撕裂能力检测）。 */
  [[nodiscard]] win32::IDXGIFactory2 *factory() const noexcept {
    return factory2_.get();
  }

  /** 是否支持 DXGI_PRESENT_ALLOW_TEARING。 */
  [[nodiscard]] bool tearing_supported() const noexcept {
    return tearing_supported_;
  }

  /** 返回当前选中的 GPU 适配器名称（UTF-8）。 */
  [[nodiscard]] bool removed() const noexcept {
    return win32::failed(device_->GetDeviceRemovedReason());
  }

  [[nodiscard]] std::string_view adapter_name() const noexcept {
    return adapter_name_;
  }

  /** 返回上次录制的后端命令和上传统计。 */
  [[nodiscard]] const profiling::FrameCounters &counters() const noexcept {
    return counters_;
  }

  /**
   * 把一个 DrawList 完整录制到目标 RTV，遇到图层批次时切换离屏纹理并在结束时合成。
   * @param main_rtv 主渲染目标视图
   * @param width 主目标宽度（像素）
   * @param height 主目标高度（像素）
   * @param draw_list 本帧 2D 绘制列表
   */
  void record_draw_list(
    win32::ID3D11RenderTargetView *main_rtv,
    std::uint32_t width,
    std::uint32_t height,
    const DrawList &draw_list
  );

  /** 把离屏颜色纹理交给图片缓存，同一即时上下文可直接采样，无需读回。 */
  [[nodiscard]] ImagePtr retain_snapshot(
    win32::ComPtr<win32::ID3D11Texture2D> &texture,
    std::uint32_t width,
    std::uint32_t height
  );

  /** 刷新即时上下文并等待已提交 GPU 工作完成。 */
  void wait_idle();

private:
  /** 录制期间当前绑定的管线类型。 */
  enum class PipelineKind : std::uint8_t {
    None, // 未绑定
    Quad, // 实例化 SDF / 字形 / 图片管线
    Mesh, // 抗锯齿填充三角形管线
    Blur, // 全屏可分离高斯模糊管线
  };

  /** 录制期间当前渲染目标。 */
  struct Target {
    win32::ID3D11RenderTargetView *rtv = nullptr; // 渲染目标视图
    std::uint32_t width = 0;                      // 视口宽度（像素）
    std::uint32_t height = 0;                     // 视口高度（像素）
    float origin_x = 0.0f;                        // 视口左上角在设备像素坐标中的横坐标
    float origin_y = 0.0f;                        // 视口左上角在设备像素坐标中的纵坐标
    float downscale = 1.0f;                       // 一个视口像素覆盖的设备像素数
  };

  /** 录制期间已打开的离屏图层。 */
  struct ActiveLayer {
    std::size_t slot_index = 0;   // 图层纹理在池中的下标
    Rect bounds {};               // 图层在设备像素空间中的范围
    Rect clip {};                 // 合成时的裁剪矩形
    float sigma = 0.0f;           // 模糊半径（设备像素）
    float alpha = 1.0f;           // 整体不透明度
    float clip_radius = 0.0f;     // 合成时的最大圆角裁剪半径
    std::uint32_t clip_flags = 0; // 合成时的四角相对圆角半径
    float uv_width = 1.0f;        // 实际使用区域占纹理宽度的比例
    float uv_height = 1.0f;       // 实际使用区域占纹理高度的比例
    std::uint32_t width = 0;      // 实际使用区域的宽度
    std::uint32_t height = 0;     // 实际使用区域的高度
  };

  /** 创建预编译着色器与输入布局。 */
  void create_shaders_and_layouts();

  /** 创建混合、光栅化、深度模板与采样器状态对象。 */
  void create_states();

  /** 创建 R8 2048x2048 字形图集纹理。 */
  void create_glyph_atlas();

  /** 确保动态顶点/实例缓冲容量至少为 min_bytes，不足时按 2 倍扩容。 */
  void ensure_dynamic_buffer(DynamicBuffer &buf, std::size_t min_bytes, std::size_t initial_bytes);

  /** 向动态缓冲写入整帧数据（使用 WRITE_DISCARD 触发驱动内部缓冲重命名）。 */
  void upload_discard(
    DynamicBuffer &buf,
    const void *data,
    std::size_t bytes,
    std::size_t initial_bytes
  );

  /** 更新视口常量缓冲（参数与上次相同时跳过映射）。 */
  void update_viewport_constants(const Target &target);

  /** 如有新栅格化字形，增量上传脏行带到 GPU R8 字形图集纹理。 */
  void sync_glyph_atlas();

  /** 确保指定 Image 已上传为带完整 mipmap 链的不可变纹理并返回其 SRV。 */
  [[nodiscard]] win32::ID3D11ShaderResourceView *ensure_image_texture(const ImagePtr &image);

  /** 回收所属图像已过期的图片纹理。 */
  void prune_image_textures() noexcept;

  profiling::FrameCounters counters_ {}; // 当前绘制列表的命令和上传量

  /** 创建单个图层纹理（同时具备 RTV 与 SRV）。 */
  [[nodiscard]] LayerTarget create_layer_target(std::uint32_t width, std::uint32_t height) const;

  /** 回收上一帧未使用的图层纹理槽位。 */
  void retire_unused_layers() noexcept;

  /** 获取或新建尺寸匹配且空闲的图层槽位。 */
  [[nodiscard]] LayerSlot &acquire_layer_slot(std::uint32_t width, std::uint32_t height);

  /** 记录本帧图层使用情况，供下一帧录制前回收。 */
  void finish_layers() noexcept;

  /** 对图层颜色纹理做水平、垂直两遍可分离高斯模糊，结果写回颜色纹理。 */
  void record_blur(LayerSlot &slot, float sigma);

  win32::ComPtr<win32::IDXGIFactory1> factory1_;      // DXGI 1.1 工厂
  win32::ComPtr<win32::IDXGIFactory2> factory2_;      // DXGI 1.2+ 工厂（用于创建交换链）
  win32::ComPtr<win32::ID3D11Device> device_;         // D3D11 逻辑设备
  win32::ComPtr<win32::ID3D11DeviceContext> context_; // D3D11 即时上下文
  win32::ComPtr<win32::ID3D11Query> idle_query_;      // wait_idle 同步事件查询（不支持围栏时使用）
  win32::ComPtr<win32::ID3D11Device5> device5_;       // D3D11.4 设备接口，可创建围栏
  win32::ComPtr<win32::ID3D11DeviceContext4> context4_; // D3D11.4 上下文接口，可登记围栏信号
  GpuFence idle_fence_;                                 // wait_idle 使用的围栏
  std::string adapter_name_;                            // 当前选中的 GPU 适配器名称
  bool tearing_supported_ = false;                      // 是否支持 ALLOW_TEARING

  win32::ComPtr<win32::ID3D11VertexShader> quad_vs_;    // Quad 顶点着色器
  win32::ComPtr<win32::ID3D11PixelShader> quad_ps_;     // Quad 片元着色器
  win32::ComPtr<win32::ID3D11InputLayout> quad_layout_; // Quad 逐实例输入布局
  win32::ComPtr<win32::ID3D11VertexShader> mesh_vs_;    // Mesh 顶点着色器
  win32::ComPtr<win32::ID3D11PixelShader> mesh_ps_;     // Mesh 片元着色器
  win32::ComPtr<win32::ID3D11InputLayout> mesh_layout_; // Mesh 逐顶点输入布局
  win32::ComPtr<win32::ID3D11VertexShader> blur_vs_;    // Blur 顶点着色器
  win32::ComPtr<win32::ID3D11PixelShader> blur_ps_;     // Blur 片元着色器

  win32::ComPtr<win32::ID3D11BlendState> premul_blend_;    // 预乘 Alpha 混合状态
  win32::ComPtr<win32::ID3D11BlendState> opaque_blend_;    // 关闭混合（覆盖写入）状态
  win32::ComPtr<win32::ID3D11RasterizerState> rasterizer_; // 无剔除实心光栅化状态
  ScenePass scenes_;
  win32::ComPtr<win32::ID3D11DepthStencilState> depth_off_; // 关闭深度与模板测试状态
  win32::ComPtr<win32::ID3D11SamplerState> linear_sampler_; // 双线性无 mipmap 采样器
  win32::ComPtr<win32::ID3D11SamplerState> mipmap_sampler_; // 三线性带 mipmap 采样器

  win32::ComPtr<win32::ID3D11Buffer> viewport_cb_; // 视口变换常量缓冲
  win32::ComPtr<win32::ID3D11Buffer> blur_cb_;     // 模糊参数常量缓冲
  ViewportConstants last_viewport_ {};             // 上次写入的视口常量缓存
  bool viewport_valid_ = false;                    // 视口常量缓存是否有效

  DynamicBuffer quad_buffer_ {};      // QuadInstance 流式实例缓冲
  DynamicBuffer mesh_buffer_ {};      // PathVertex 流式顶点缓冲
  DynamicBuffer composite_buffer_ {}; // 图层合成实例缓冲

  win32::ComPtr<win32::ID3D11Texture2D> atlas_texture_;      // 2048x2048 R8 字形图集纹理
  win32::ComPtr<win32::ID3D11ShaderResourceView> atlas_srv_; // 字形图集采样视图

  std::unordered_map<std::uint64_t, GpuTexture> images_; // Image::id -> GPU 纹理缓存
  std::vector<LayerSlot> layers_;                        // 离屏图层纹理池
};

} // namespace yuri::graphics::rhi::dx11

namespace yuri::graphics::rhi::dx11 {

constexpr std::uint32_t kLayerAlignment = 64;    // 图层纹理尺寸对齐，减少动画中的重复分配
constexpr std::size_t kMaxLayerDepth = 4;        // 离屏图层的最大嵌套深度
constexpr float kMaxBlurSigma = 6.0f;            // 图层纹理上允许的最大模糊标准差
constexpr float kMaxBlurRadius = 32.0f;          // 单侧最大采样数
constexpr std::size_t kMinVertexBytes = 65536;   // 实例与网格动态缓冲初始容量
constexpr std::size_t kMinCompositeBytes = 4096; // 图层合成动态缓冲初始容量

/** 把 UTF-16 适配器名转换为 UTF-8，用于日志输出与筛选。 */
std::string narrow_wide(const std::wstring_view text) {
  if (text.empty()) {
    return {};
  }
  const int len = win32::WideCharToMultiByte(
    win32::kCpUtf8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr
  );
  if (len <= 0) {
    return {};
  }
  std::string out(static_cast<std::size_t>(len), '\0');
  win32::WideCharToMultiByte(
    win32::kCpUtf8, 0, text.data(), static_cast<int>(text.size()), out.data(), len, nullptr, nullptr
  );
  return out;
}

/** 大小写不敏感子串判断，用于按环境变量 YURI_GPU 匹配适配器名称。 */
bool contains_icase(const std::string_view haystack, const std::string_view needle) noexcept {
  if (needle.empty()) {
    return true;
  }
  if (needle.size() > haystack.size()) {
    return false;
  }
  const auto to_lower = [](const char ch) noexcept {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  };
  for (std::size_t i = 0; i + needle.size() <= haystack.size(); ++i) {
    bool match = true;
    for (std::size_t j = 0; j < needle.size(); ++j) {
      if (to_lower(haystack[i + j]) != to_lower(needle[j])) {
        match = false;
        break;
      }
    }
    if (match) {
      return true;
    }
  }
  return false;
}

/** 把 0xAARRGGBB 转换为预乘 Alpha RGBA 浮点清屏色。 */
std::array<float, 4> to_premul_clear_color(const Color color) noexcept {
  const float a = static_cast<float>(color_alpha(color)) / 255.0f;
  const float r = static_cast<float>(color_red(color)) / 255.0f * a;
  const float g = static_cast<float>(color_green(color)) / 255.0f * a;
  const float b = static_cast<float>(color_blue(color)) / 255.0f * a;
  return { r, g, b, a };
}

/**
 * 判断以 start 处 BeginLayer 开始的图层到对应的 EndLayer 之间是否有实际绘制。
 * @param batches 全部批次
 * @param start BeginLayer 批次下标
 */
bool is_empty_layer(const std::span<const DrawBatch> batches, const std::size_t start) noexcept {
  std::size_t depth = 0;
  for (std::size_t i = start + 1; i < batches.size(); ++i) {
    switch (batches[i].kind) {
      case BatchKind::BeginLayer: ++depth; break;
      case BatchKind::EndLayer:
        if (depth == 0) {
          return true;
        }
        --depth;
        break;
      default: return false;
    }
  }
  return false;
}

Dx11DeviceCore::Dx11DeviceCore() {
  // 创建 DXGI 工厂（Debug 模式下优先尝试调试工厂，未安装图形工具时自动回退）
  win32::HRESULT hr = win32::kSFalse;
  if constexpr (is_debug_mode) {
    hr = win32::CreateDXGIFactory2(
      win32::kDxgiCreateFactoryDebug, win32::iid_of<win32::IDXGIFactory2>(), factory2_.put_void()
    );
  }
  if (!factory2_) {
    hr = win32::CreateDXGIFactory1(win32::iid_of<win32::IDXGIFactory2>(), factory2_.put_void());
  }
  check_hr(hr, "创建 DXGI 工厂");
  check_hr(factory2_.as(factory1_), "获取 IDXGIFactory1");

  // 检测撕裂呈现支持（用于 PresentMode::Immediate）
  win32::ComPtr<win32::IDXGIFactory5> factory5;
  if (win32::succeeded(factory2_.as(factory5))) {
    win32::BOOL allow_tearing = win32::kFalse;
    if (
      win32::succeeded(factory5->CheckFeatureSupport(
        win32::DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow_tearing, sizeof(allow_tearing)
      ))
    ) {
      tearing_supported_ = (allow_tearing != win32::kFalse);
    }
  }

  // 收集硬件适配器：设置了环境变量 YURI_GPU
  // 时，名称包含该子串的适配器排在最前，其余按枚举顺序跟在后面。
  // 远程桌面、虚拟显示器这类适配器可能排在物理显卡前面，所以逐个尝试而不是只取第一个
  const auto gpu_filter = yuri::env::get("YURI_GPU");
  std::vector<win32::ComPtr<win32::IDXGIAdapter1>> adapters;
  std::vector<std::string> adapter_names;
  for (win32::UINT idx = 0;; ++idx) {
    win32::ComPtr<win32::IDXGIAdapter1> adapter;
    if (win32::failed(factory1_->EnumAdapters1(idx, adapter.put()))) {
      break;
    }
    win32::DXGI_ADAPTER_DESC1 desc {};
    const bool unusable = win32::failed(adapter->GetDesc1(&desc))
                          || (desc.Flags & win32::DXGI_ADAPTER_FLAG_SOFTWARE) != 0;
    if (unusable) {
      continue;
    }
    std::string name = narrow_wide(desc.Description);
    const bool preferred = gpu_filter && !gpu_filter->empty() && contains_icase(name, *gpu_filter);
    const auto position = preferred ? adapters.begin() : adapters.end();
    adapters.insert(position, adapter);
    // 插入之后 position 可能失效，优先的适配器同样排在名称列表的最前
    adapter_names.insert(preferred ? adapter_names.begin() : adapter_names.end(), std::move(name));
  }

  // 创建 D3D11 设备：指定适配器时 driver_type 必须为 UNKNOWN
  constexpr std::array<win32::D3D_FEATURE_LEVEL, 2> kLevels {
    win32::D3D_FEATURE_LEVEL_11_1,
    win32::D3D_FEATURE_LEVEL_11_0,
  };
  constexpr win32::UINT kBaseFlags = win32::D3D11_CREATE_DEVICE_BGRA_SUPPORT;
  win32::D3D_FEATURE_LEVEL achieved = win32::D3D_FEATURE_LEVEL_11_0;
  const auto create_with_flags = [&](win32::IDXGIAdapter1 *const adapter, const win32::UINT flags) {
    if (adapter != nullptr) {
      return win32::D3D11CreateDevice(
        adapter,
        win32::D3D_DRIVER_TYPE_UNKNOWN,
        nullptr,
        flags,
        kLevels.data(),
        static_cast<win32::UINT>(kLevels.size()),
        win32::kD3d11SdkVersion,
        device_.put(),
        &achieved,
        context_.put()
      );
    }
    return win32::D3D11CreateDevice(
      nullptr,
      win32::D3D_DRIVER_TYPE_WARP,
      nullptr,
      flags,
      kLevels.data(),
      static_cast<win32::UINT>(kLevels.size()),
      win32::kD3d11SdkVersion,
      device_.put(),
      &achieved,
      context_.put()
    );
  };
  // Debug 构建优先带调试层创建；系统没有安装图形工具时调试层不可用，退回不带调试层的设备
  const auto create_device = [&](win32::IDXGIAdapter1 *const adapter) {
    if constexpr (!is_debug_mode) {
      return create_with_flags(adapter, kBaseFlags);
    }
    hr = create_with_flags(adapter, kBaseFlags | win32::D3D11_CREATE_DEVICE_DEBUG);
    if (win32::succeeded(hr)) {
      return hr;
    }
    yuri::warn(
      "D3D11 调试层不可用 (HRESULT=0x{:08X})，改用常规设备", static_cast<std::uint32_t>(hr)
    );
    return create_with_flags(adapter, kBaseFlags);
  };

  // hr 此前是创建工厂的结果，这里从失败初值开始，表示还没有任何候选设备创建成功
  hr = win32::kEFail;
  for (std::size_t index = 0; index < adapters.size() && win32::failed(hr); ++index) {
    hr = create_device(adapters[index].get());
    if (win32::succeeded(hr)) {
      adapter_name_ = adapter_names[index];
    }
  }
  if (win32::failed(hr)) {
    // 没有可用的硬件适配器时退回软件光栅化，程序仍可运行
    hr = create_device(nullptr);
    adapter_name_ = "Microsoft Basic Render Driver (WARP)";
  }
  check_hr(hr, "创建 Direct3D 11 设备");

  if constexpr (is_debug_mode) {
    yuri::info(
      "Direct3D 11 设备已就绪: {} (feature_level=0x{:X}, tearing={})",
      adapter_name_,
      static_cast<std::uint32_t>(achieved),
      tearing_supported_
    );
  }

  if (
    win32::succeeded(
      device_->QueryInterface(win32::iid_of<win32::ID3D11Device5>(), device5_.put_void())
    )
    && win32::succeeded(
      context_->QueryInterface(win32::iid_of<win32::ID3D11DeviceContext4>(), context4_.put_void())
    )
  ) {
    idle_fence_ = GpuFence(device5_.get());
  } else {
    device5_.reset();
    context4_.reset();
  }
  // 创建用于 wait_idle 的事件查询
  const win32::D3D11_QUERY_DESC event_desc { win32::D3D11_QUERY_EVENT, 0 };
  check_hr(device_->CreateQuery(&event_desc, idle_query_.put()), "创建 D3D11 同步查询");

  create_shaders_and_layouts();
  create_states();
  create_glyph_atlas();
}

Dx11DeviceCore::~Dx11DeviceCore() {
  if (context_) {
    context_->ClearState();
    context_->Flush();
  }
  layers_.clear();
  images_.clear();
}

void Dx11DeviceCore::create_shaders_and_layouts() {
  check_hr(
    device_->CreateVertexShader(
      shaders::kQuadVertDxbc.data(), shaders::kQuadVertDxbc.size(), nullptr, quad_vs_.put()
    ),
    "创建 Quad 顶点着色器"
  );
  check_hr(
    device_->CreatePixelShader(
      shaders::kQuadFragDxbc.data(), shaders::kQuadFragDxbc.size(), nullptr, quad_ps_.put()
    ),
    "创建 Quad 片元着色器"
  );

  // 64 字节单缓存行逐实例布局，与 Vulkan kQuadAttributes 逐位对应
  constexpr std::array<win32::D3D11_INPUT_ELEMENT_DESC, 4> kQuadElements {
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      0,
      win32::DXGI_FORMAT_R32G32B32A32_FLOAT,
      0,
      0,
      win32::D3D11_INPUT_PER_INSTANCE_DATA,
      1,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      1,
      win32::DXGI_FORMAT_R32G32B32A32_FLOAT,
      0,
      16,
      win32::D3D11_INPUT_PER_INSTANCE_DATA,
      1,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      2,
      win32::DXGI_FORMAT_R32G32B32A32_FLOAT,
      0,
      32,
      win32::D3D11_INPUT_PER_INSTANCE_DATA,
      1,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      3,
      win32::DXGI_FORMAT_R32G32B32A32_UINT,
      0,
      48,
      win32::D3D11_INPUT_PER_INSTANCE_DATA,
      1,
    },
  };
  check_hr(
    device_->CreateInputLayout(
      kQuadElements.data(),
      static_cast<win32::UINT>(kQuadElements.size()),
      shaders::kQuadVertDxbc.data(),
      shaders::kQuadVertDxbc.size(),
      quad_layout_.put()
    ),
    "创建 Quad 输入布局"
  );

  check_hr(
    device_->CreateVertexShader(
      shaders::kMeshVertDxbc.data(), shaders::kMeshVertDxbc.size(), nullptr, mesh_vs_.put()
    ),
    "创建 Mesh 顶点着色器"
  );
  check_hr(
    device_->CreatePixelShader(
      shaders::kMeshFragDxbc.data(), shaders::kMeshFragDxbc.size(), nullptr, mesh_ps_.put()
    ),
    "创建 Mesh 片元着色器"
  );

  // 48 字节抗锯齿路径网格顶点布局，与 Vulkan kMeshAttributes 逐位对应
  constexpr std::array<win32::D3D11_INPUT_ELEMENT_DESC, 5> kMeshElements {
    win32::D3D11_INPUT_ELEMENT_DESC {
      "POSITION",
      0,
      win32::DXGI_FORMAT_R32G32_FLOAT,
      0,
      0,
      win32::D3D11_INPUT_PER_VERTEX_DATA,
      0,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "COLOR",
      0,
      win32::DXGI_FORMAT_R32_UINT,
      0,
      8,
      win32::D3D11_INPUT_PER_VERTEX_DATA,
      0,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      0,
      win32::DXGI_FORMAT_R32G32B32A32_FLOAT,
      0,
      12,
      win32::D3D11_INPUT_PER_VERTEX_DATA,
      0,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      1,
      win32::DXGI_FORMAT_R32G32B32A32_FLOAT,
      0,
      28,
      win32::D3D11_INPUT_PER_VERTEX_DATA,
      0,
    },
    win32::D3D11_INPUT_ELEMENT_DESC {
      "TEXCOORD",
      2,
      win32::DXGI_FORMAT_R32_FLOAT,
      0,
      44,
      win32::D3D11_INPUT_PER_VERTEX_DATA,
      0,
    },
  };
  check_hr(
    device_->CreateInputLayout(
      kMeshElements.data(),
      static_cast<win32::UINT>(kMeshElements.size()),
      shaders::kMeshVertDxbc.data(),
      shaders::kMeshVertDxbc.size(),
      mesh_layout_.put()
    ),
    "创建 Mesh 输入布局"
  );

  check_hr(
    device_->CreateVertexShader(
      shaders::kBlurVertDxbc.data(), shaders::kBlurVertDxbc.size(), nullptr, blur_vs_.put()
    ),
    "创建 Blur 顶点着色器"
  );
  check_hr(
    device_->CreatePixelShader(
      shaders::kBlurFragDxbc.data(), shaders::kBlurFragDxbc.size(), nullptr, blur_ps_.put()
    ),
    "创建 Blur 片元着色器"
  );

  // 动态常量缓冲
  const auto create_cb = [&](const std::size_t bytes, win32::ComPtr<win32::ID3D11Buffer> &out) {
    win32::D3D11_BUFFER_DESC desc {};
    desc.ByteWidth = static_cast<win32::UINT>(bytes);
    desc.Usage = win32::D3D11_USAGE_DYNAMIC;
    desc.BindFlags = win32::D3D11_BIND_CONSTANT_BUFFER;
    desc.CPUAccessFlags = win32::D3D11_CPU_ACCESS_WRITE;
    check_hr(device_->CreateBuffer(&desc, nullptr, out.put()), "创建 D3D11 常量缓冲");
  };
  create_cb(sizeof(ViewportConstants), viewport_cb_);
  create_cb(sizeof(BlurConstants), blur_cb_);
}

void Dx11DeviceCore::create_states() {
  // 预乘 Alpha 混合：Out = Src + Dst * (1 - Src.a)
  win32::D3D11_BLEND_DESC blend {};
  blend.RenderTarget[0].BlendEnable = win32::kTrue;
  blend.RenderTarget[0].SrcBlend = win32::D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlend = win32::D3D11_BLEND_INV_SRC_ALPHA;
  blend.RenderTarget[0].BlendOp = win32::D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].SrcBlendAlpha = win32::D3D11_BLEND_ONE;
  blend.RenderTarget[0].DestBlendAlpha = win32::D3D11_BLEND_INV_SRC_ALPHA;
  blend.RenderTarget[0].BlendOpAlpha = win32::D3D11_BLEND_OP_ADD;
  blend.RenderTarget[0].RenderTargetWriteMask = win32::D3D11_COLOR_WRITE_ENABLE_ALL;
  check_hr(device_->CreateBlendState(&blend, premul_blend_.put()), "创建预乘混合状态");

  blend.RenderTarget[0].BlendEnable = win32::kFalse;
  check_hr(device_->CreateBlendState(&blend, opaque_blend_.put()), "创建覆盖写入混合状态");

  win32::D3D11_RASTERIZER_DESC raster {};
  raster.FillMode = win32::D3D11_FILL_SOLID;
  raster.CullMode = win32::D3D11_CULL_NONE;
  raster.DepthClipEnable = win32::kFalse;
  raster.ScissorEnable = win32::kFalse;
  raster.MultisampleEnable = win32::kFalse;
  check_hr(device_->CreateRasterizerState(&raster, rasterizer_.put()), "创建光栅化状态");

  win32::D3D11_DEPTH_STENCIL_DESC depth {};
  depth.DepthEnable = win32::kFalse;
  depth.StencilEnable = win32::kFalse;
  check_hr(device_->CreateDepthStencilState(&depth, depth_off_.put()), "创建深度模板状态");

  win32::D3D11_SAMPLER_DESC sampler {};
  sampler.Filter = win32::D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
  sampler.AddressU = win32::D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.AddressV = win32::D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.AddressW = win32::D3D11_TEXTURE_ADDRESS_CLAMP;
  sampler.ComparisonFunc = win32::D3D11_COMPARISON_NEVER;
  sampler.MinLOD = 0.0f;
  sampler.MaxLOD = 0.0f;
  check_hr(device_->CreateSamplerState(&sampler, linear_sampler_.put()), "创建线性采样器");

  sampler.Filter = win32::D3D11_FILTER_MIN_MAG_MIP_LINEAR;
  sampler.MaxLOD = win32::kD3d11Float32Max;
  check_hr(device_->CreateSamplerState(&sampler, mipmap_sampler_.put()), "创建 Mipmap 采样器");
}

void Dx11DeviceCore::create_glyph_atlas() {
  auto &atlas = global_glyph_atlas();
  win32::D3D11_TEXTURE2D_DESC desc {};
  desc.Width = atlas.width();
  desc.Height = atlas.height();
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = win32::DXGI_FORMAT_R8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = win32::D3D11_USAGE_DEFAULT;
  desc.BindFlags = win32::D3D11_BIND_SHADER_RESOURCE;
  check_hr(device_->CreateTexture2D(&desc, nullptr, atlas_texture_.put()), "创建 R8 字形图集纹理");

  win32::D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc {};
  srv_desc.Format = desc.Format;
  srv_desc.ViewDimension = win32::D3D11_SRV_DIMENSION_TEXTURE2D;
  srv_desc.Texture2D.MipLevels = 1;
  check_hr(
    device_->CreateShaderResourceView(atlas_texture_.get(), &srv_desc, atlas_srv_.put()),
    "创建字形图集 SRV"
  );
  atlas.mark_all_dirty();
}

void Dx11DeviceCore::ensure_dynamic_buffer(
  DynamicBuffer &buf,
  const std::size_t min_bytes,
  const std::size_t initial_bytes
) {
  if (min_bytes == 0 || buf.capacity >= min_bytes) {
    return;
  }
  ++counters_.buffer_reallocations;
  const std::size_t new_capacity = std::max(min_bytes, std::max(buf.capacity * 2, initial_bytes));
  win32::D3D11_BUFFER_DESC desc {};
  desc.ByteWidth = static_cast<win32::UINT>(new_capacity);
  desc.Usage = win32::D3D11_USAGE_DYNAMIC;
  desc.BindFlags = win32::D3D11_BIND_VERTEX_BUFFER;
  desc.CPUAccessFlags = win32::D3D11_CPU_ACCESS_WRITE;
  check_hr(device_->CreateBuffer(&desc, nullptr, buf.buffer.put()), "创建 D3D11 动态顶点缓冲");
  buf.capacity = new_capacity;
}

void Dx11DeviceCore::upload_discard(
  DynamicBuffer &buf,
  const void *const data,
  const std::size_t bytes,
  const std::size_t initial_bytes
) {
  if (bytes == 0) {
    return;
  }
  ensure_dynamic_buffer(buf, bytes, initial_bytes);
  win32::D3D11_MAPPED_SUBRESOURCE mapped {};
  check_hr(
    context_->Map(buf.buffer.get(), 0, win32::D3D11_MAP_WRITE_DISCARD, 0, &mapped), "映射动态缓冲"
  );
  std::memcpy(mapped.pData, data, bytes);
  context_->Unmap(buf.buffer.get(), 0);
}

void Dx11DeviceCore::update_viewport_constants(const Target &target) {
  ViewportConstants vp;
  vp.scale_x = 2.0f / (static_cast<float>(target.width) * target.downscale);
  vp.scale_y = -2.0f / (static_cast<float>(target.height) * target.downscale);
  vp.offset_x = -1.0f - target.origin_x * vp.scale_x;
  vp.offset_y = 1.0f - target.origin_y * vp.scale_y;

  if (
    viewport_valid_ && vp.scale_x == last_viewport_.scale_x && vp.scale_y == last_viewport_.scale_y
    && vp.offset_x == last_viewport_.offset_x && vp.offset_y == last_viewport_.offset_y
  ) {
    return;
  }

  win32::D3D11_MAPPED_SUBRESOURCE mapped {};
  check_hr(
    context_->Map(viewport_cb_.get(), 0, win32::D3D11_MAP_WRITE_DISCARD, 0, &mapped),
    "映射视口常量缓冲"
  );
  std::memcpy(mapped.pData, &vp, sizeof(vp));
  context_->Unmap(viewport_cb_.get(), 0);
  last_viewport_ = vp;
  viewport_valid_ = true;
}

void Dx11DeviceCore::sync_glyph_atlas() {
  auto &atlas = global_glyph_atlas();
  const auto dirty = atlas.take_dirty_band();
  if (!dirty.has_value()) {
    return;
  }
  const std::uint32_t width = atlas.width();
  const win32::D3D11_BOX box {
    0, dirty->y, 0, width, dirty->y + dirty->height, 1,
  };
  const std::uint8_t *const src =
    atlas.pixels().data() + static_cast<std::size_t>(dirty->y) * width;
  counters_.upload_bytes += static_cast<std::uint64_t>(width) * dirty->height;
  context_->UpdateSubresource(atlas_texture_.get(), 0, &box, src, width, 0);
}

ImagePtr Dx11DeviceCore::retain_snapshot(
  win32::ComPtr<win32::ID3D11Texture2D> &texture,
  const std::uint32_t width,
  const std::uint32_t height
) {
  GpuTexture cached;
  if (
    !texture
    || win32::failed(device_->CreateShaderResourceView(texture.get(), nullptr, cached.srv.put()))
  ) {
    return {};
  }
  // CPU 侧只为 DrawList 提供唯一标识和生命周期，设备丢失后采样透明占位。
  auto key = Image::from_premultiplied_rgba(1, 1, std::vector<std::uint8_t>(4u));
  cached.texture = std::move(texture);
  cached.owner = key;
  cached.width = width;
  cached.height = height;
  images_.emplace(key->id(), std::move(cached));
  return key;
}

void Dx11DeviceCore::prune_image_textures() noexcept {
  for (auto it = images_.begin(); it != images_.end();) {
    if (it->second.owner.expired()) {
      it = images_.erase(it);
    } else {
      ++it;
    }
  }
}

win32::ID3D11ShaderResourceView *Dx11DeviceCore::ensure_image_texture(const ImagePtr &image) {
  if (!image) {
    return atlas_srv_.get();
  }
  if (const auto it = images_.find(image->id()); it != images_.end()) {
    return it->second.srv.get();
  }

  const auto levels = std::max(1u, image->level_count());
  std::vector<win32::D3D11_SUBRESOURCE_DATA> subresources(levels);
  for (std::uint32_t level = 0; level < levels; ++level) {
    std::uint32_t w = 0;
    std::uint32_t h = 0;
    const auto pixels = image->level(level, &w, &h);
    counters_.upload_bytes += pixels.size();
    subresources[level].pSysMem = pixels.data();
    subresources[level].SysMemPitch = w * 4u;
    subresources[level].SysMemSlicePitch = 0;
  }

  win32::D3D11_TEXTURE2D_DESC desc {};
  desc.Width = static_cast<win32::UINT>(image->width());
  desc.Height = static_cast<win32::UINT>(image->height());
  desc.MipLevels = levels;
  desc.ArraySize = 1;
  desc.Format = win32::DXGI_FORMAT_R8G8B8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = win32::D3D11_USAGE_IMMUTABLE;
  desc.BindFlags = win32::D3D11_BIND_SHADER_RESOURCE;

  GpuTexture tex;
  tex.width = desc.Width;
  tex.height = desc.Height;
  tex.mip_levels = levels;
  tex.owner = image;
  check_hr(
    device_->CreateTexture2D(&desc, subresources.data(), tex.texture.put()), "创建图片 GPU 纹理"
  );

  win32::D3D11_SHADER_RESOURCE_VIEW_DESC srv_desc {};
  srv_desc.Format = desc.Format;
  srv_desc.ViewDimension = win32::D3D11_SRV_DIMENSION_TEXTURE2D;
  srv_desc.Texture2D.MipLevels = levels;
  check_hr(
    device_->CreateShaderResourceView(tex.texture.get(), &srv_desc, tex.srv.put()),
    "创建图片纹理 SRV"
  );

  auto *const srv = tex.srv.get();
  ++counters_.texture_creations;
  images_.emplace(image->id(), std::move(tex));
  return srv;
}

LayerTarget
Dx11DeviceCore::create_layer_target(const std::uint32_t width, const std::uint32_t height) const {
  LayerTarget target;
  win32::D3D11_TEXTURE2D_DESC desc {};
  desc.Width = width;
  desc.Height = height;
  desc.MipLevels = 1;
  desc.ArraySize = 1;
  desc.Format = win32::DXGI_FORMAT_B8G8R8A8_UNORM;
  desc.SampleDesc.Count = 1;
  desc.Usage = win32::D3D11_USAGE_DEFAULT;
  desc.BindFlags = win32::D3D11_BIND_RENDER_TARGET | win32::D3D11_BIND_SHADER_RESOURCE;
  check_hr(device_->CreateTexture2D(&desc, nullptr, target.texture.put()), "创建图层纹理");
  check_hr(
    device_->CreateRenderTargetView(target.texture.get(), nullptr, target.rtv.put()), "创建图层 RTV"
  );
  check_hr(
    device_->CreateShaderResourceView(target.texture.get(), nullptr, target.srv.put()),
    "创建图层 SRV"
  );
  return target;
}

void Dx11DeviceCore::retire_unused_layers() noexcept {
  std::erase_if(layers_, [](LayerSlot &slot) {
    if (slot.used_last_frame) {
      slot.used_last_frame = false;
      return false;
    }
    return true;
  });
}

LayerSlot &
Dx11DeviceCore::acquire_layer_slot(const std::uint32_t width, const std::uint32_t height) {
  const auto round_up = [](const std::uint32_t value) {
    return ((std::max(value, 1u) + kLayerAlignment - 1u) / kLayerAlignment) * kLayerAlignment;
  };
  const std::uint32_t tex_w = round_up(width);
  const std::uint32_t tex_h = round_up(height);
  for (auto &slot : layers_) {
    if (!slot.active && slot.width == tex_w && slot.height == tex_h) {
      slot.used_this_frame = true;
      return slot;
    }
  }

  layers_.emplace_back();
  LayerSlot &slot = layers_.back();
  slot.width = tex_w;
  slot.height = tex_h;
  slot.used_this_frame = true;
  ++counters_.texture_creations;
  slot.color = create_layer_target(tex_w, tex_h);
  return slot;
}

void Dx11DeviceCore::finish_layers() noexcept {
  for (auto &slot : layers_) {
    slot.used_last_frame = slot.used_this_frame;
    slot.used_this_frame = false;
    slot.active = false;
  }
}

void Dx11DeviceCore::record_blur(LayerSlot &slot, const float sigma) {
  if (sigma < 0.25f) {
    return;
  }
  // 透明度合成无需第二张等大的纹理，只在真正执行模糊时分配中间目标。
  if (!slot.temp.rtv.get()) {
    slot.temp = create_layer_target(slot.width, slot.height);
    ++counters_.texture_creations;
  }

  const float standard_deviation = std::max(sigma, 0.5f);
  const float radius = std::min(kMaxBlurRadius, std::ceil(2.5f * standard_deviation));
  const win32::D3D11_VIEWPORT vp {
    0.0f, 0.0f, static_cast<float>(slot.width), static_cast<float>(slot.height), 0.0f, 1.0f,
  };

  constexpr float kBlendFactor[4] { 0.0f, 0.0f, 0.0f, 0.0f };
  win32::ID3D11ShaderResourceView *const null_srv = nullptr;
  win32::ID3D11RenderTargetView *const null_rtv = nullptr;

  context_->OMSetRenderTargets(1, &null_rtv, nullptr);
  context_->PSSetShaderResources(0, 1, &null_srv);
  context_->OMSetBlendState(opaque_blend_.get(), kBlendFactor, 0xFFFFFFFFu);
  context_->IASetInputLayout(nullptr);
  context_->IASetPrimitiveTopology(win32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
  context_->VSSetShader(blur_vs_.get(), nullptr, 0);
  context_->PSSetShader(blur_ps_.get(), nullptr, 0);
  context_->PSSetSamplers(0, 1, linear_sampler_.address_of());
  context_->PSSetConstantBuffers(0, 1, blur_cb_.address_of());
  context_->RSSetViewports(1, &vp);

  const auto run_pass =
    [&](
      win32::ID3D11ShaderResourceView *const src_srv,
      win32::ID3D11RenderTargetView *const dst_rtv,
      const float dir_x,
      const float dir_y
    ) {
      const BlurConstants cb {
        1.0f / static_cast<float>(slot.width),
        1.0f / static_cast<float>(slot.height),
        dir_x,
        dir_y,
        radius,
        standard_deviation,
        0.0f,
        0.0f,
      };
      win32::D3D11_MAPPED_SUBRESOURCE mapped {};
      check_hr(
        context_->Map(blur_cb_.get(), 0, win32::D3D11_MAP_WRITE_DISCARD, 0, &mapped),
        "映射模糊常量缓冲"
      );
      std::memcpy(mapped.pData, &cb, sizeof(cb));
      context_->Unmap(blur_cb_.get(), 0);

      context_->OMSetRenderTargets(1, &dst_rtv, nullptr);
      context_->PSSetShaderResources(0, 1, &src_srv);
      ++counters_.draw_calls;
      ++counters_.texture_switches;
      ++counters_.blur_passes;
      context_->Draw(3, 0);
      // 解除 SRV 与 RTV 绑定，避免下一遍读写同一纹理触发 D3D11 冒险警告
      context_->PSSetShaderResources(0, 1, &null_srv);
      context_->OMSetRenderTargets(1, &null_rtv, nullptr);
    };

  run_pass(slot.color.srv.get(), slot.temp.rtv.get(), 1.0f, 0.0f);
  run_pass(slot.temp.srv.get(), slot.color.rtv.get(), 0.0f, 1.0f);

  context_->OMSetBlendState(premul_blend_.get(), kBlendFactor, 0xFFFFFFFFu);
}

void Dx11DeviceCore::record_draw_list(
  win32::ID3D11RenderTargetView *const main_rtv,
  const std::uint32_t width,
  const std::uint32_t height,
  const DrawList &draw_list
) {
  counters_ = {};
  prune_image_textures();
  retire_unused_layers();
  sync_glyph_atlas();

  scenes_.prepare(
    device_.get(),
    context_.get(),
    premul_blend_.get(),
    mipmap_sampler_.get(),
    draw_list,
    counters_,
    [this](const ImagePtr &img) {
      return ensure_image_texture(img);
    }
  );
  const auto batches = draw_list.batches();
  // 图片和渐变色标共用纹理缓存，上传和绑定必须使用同一判断。
  const auto has_image = [](const DrawBatch &batch) noexcept {
    return (batch.kind == BatchKind::QuadImage || batch.kind == BatchKind::QuadGradient)
           && batch.image != nullptr;
  };
  std::size_t layer_begin_count = 0;
  for (const auto &batch : batches) {
    if (has_image(batch)) {
      static_cast<void>(ensure_image_texture(batch.image));
    } else if (batch.kind == BatchKind::BeginLayer) {
      ++layer_begin_count;
    }
  }

  const auto quads = draw_list.quads();
  counters_.quad_count = static_cast<std::uint32_t>(quads.size());
  counters_.mesh_vertices = static_cast<std::uint32_t>(draw_list.mesh_vertices().size());
  counters_.upload_bytes += quads.size_bytes() + draw_list.mesh_vertices().size_bytes();
  if (!quads.empty()) {
    upload_discard(quad_buffer_, quads.data(), quads.size_bytes(), kMinVertexBytes);
  }
  const auto mesh_vertices = draw_list.mesh_vertices();
  if (!mesh_vertices.empty()) {
    upload_discard(mesh_buffer_, mesh_vertices.data(), mesh_vertices.size_bytes(), kMinVertexBytes);
  }
  if (layer_begin_count > 0) {
    // 预先确保合成缓冲容量，保证帧内追加图层合成实例时不发生重分配
    ensure_dynamic_buffer(
      composite_buffer_, layer_begin_count * sizeof(QuadInstance), kMinCompositeBytes
    );
  }

  constexpr float kBlendFactor[4] { 0.0f, 0.0f, 0.0f, 0.0f };
  constexpr float kTransparentClear[4] { 0.0f, 0.0f, 0.0f, 0.0f };
  constexpr win32::UINT kZeroOffset = 0;
  constexpr win32::UINT kQuadStride = sizeof(QuadInstance);
  constexpr win32::UINT kMeshStride = sizeof(PathVertex);
  win32::ID3D11ShaderResourceView *const null_srv = nullptr;

  // 设置帧级公共管线状态
  context_->PSSetShaderResources(0, 1, &null_srv);
  context_->RSSetState(rasterizer_.get());
  context_->OMSetDepthStencilState(depth_off_.get(), 0);
  context_->OMSetBlendState(premul_blend_.get(), kBlendFactor, 0xFFFFFFFFu);
  context_->VSSetConstantBuffers(0, 1, viewport_cb_.address_of());

  Target main { main_rtv, width, height, 0.0f, 0.0f, 1.0f };
  Target current = main;
  std::vector<Target> target_stack;
  std::vector<bool> layer_stack;
  std::vector<ActiveLayer> active;

  PipelineKind bound_pipeline = PipelineKind::None;
  win32::ID3D11ShaderResourceView *bound_srv = nullptr;
  win32::ID3D11SamplerState *bound_sampler = nullptr;
  bool quad_vb_bound = false;
  bool mesh_vb_bound = false;

  const auto bind_target = [&](const Target &target, const float *const clear_rgba) {
    // 切换渲染目标前清除 SRV 绑定，防止目标纹理仍挂在采样槽位
    if (bound_srv != nullptr) {
      context_->PSSetShaderResources(0, 1, &null_srv);
      bound_srv = nullptr;
    }
    context_->OMSetRenderTargets(1, &target.rtv, nullptr);
    if (clear_rgba != nullptr) {
      context_->ClearRenderTargetView(target.rtv, clear_rgba);
    }
    const win32::D3D11_VIEWPORT vp {
      0.0f, 0.0f, static_cast<float>(target.width), static_cast<float>(target.height), 0.0f, 1.0f,
    };
    context_->RSSetViewports(1, &vp);
    update_viewport_constants(target);
  };

  std::uint32_t composite_count = 0;
  const auto composite_layer = [&](const ActiveLayer &layer) {
    const LayerSlot &slot = layers_[layer.slot_index];
    QuadInstance instance {};
    instance.bounds[0] = layer.bounds.left;
    instance.bounds[1] = layer.bounds.top;
    instance.bounds[2] = layer.bounds.right;
    instance.bounds[3] = layer.bounds.bottom;
    instance.clip_rect[0] = layer.clip.left;
    instance.clip_rect[1] = layer.clip.top;
    instance.clip_rect[2] = layer.clip.right;
    instance.clip_rect[3] = layer.clip.bottom;
    instance.uv_rect[2] = layer.uv_width;
    instance.uv_rect[3] = layer.uv_height;
    instance.color = with_alpha_f(colors::white, layer.alpha);
    instance.type_clip = pack_type_clip(PrimitiveType::Image, layer.clip_radius);
    instance.flags = layer.clip_flags;

    // 本帧首个合成实例使用 WRITE_DISCARD 换新底层块，后续合成实例使用 WRITE_NO_OVERWRITE 追加
    const auto map_mode =
      composite_count == 0 ? win32::D3D11_MAP_WRITE_DISCARD : win32::D3D11_MAP_WRITE_NO_OVERWRITE;
    win32::D3D11_MAPPED_SUBRESOURCE mapped {};
    check_hr(
      context_->Map(composite_buffer_.buffer.get(), 0, map_mode, 0, &mapped), "映射图层合成缓冲"
    );
    std::memcpy(
      static_cast<std::uint8_t *>(mapped.pData)
        + static_cast<std::size_t>(composite_count) * sizeof(QuadInstance),
      &instance,
      sizeof(instance)
    );
    context_->Unmap(composite_buffer_.buffer.get(), 0);

    if (bound_pipeline != PipelineKind::Quad) {
      context_->IASetInputLayout(quad_layout_.get());
      context_->IASetPrimitiveTopology(win32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
      context_->VSSetShader(quad_vs_.get(), nullptr, 0);
      context_->PSSetShader(quad_ps_.get(), nullptr, 0);
      bound_pipeline = PipelineKind::Quad;
    }
    win32::ID3D11Buffer *const vb = composite_buffer_.buffer.get();
    context_->IASetVertexBuffers(0, 1, &vb, &kQuadStride, &kZeroOffset);
    quad_vb_bound = false;
    mesh_vb_bound = false;

    if (bound_sampler != linear_sampler_.get()) {
      context_->PSSetSamplers(0, 1, linear_sampler_.address_of());
      bound_sampler = linear_sampler_.get();
    }
    win32::ID3D11ShaderResourceView *const srv = slot.color.srv.get();
    context_->PSSetShaderResources(0, 1, &srv);
    ++counters_.draw_calls;
    ++counters_.texture_switches;
    counters_.upload_bytes += sizeof(QuadInstance);
    context_->DrawInstanced(4, 1, 0, composite_count);
    // 合成完毕后立即解绑图层 SRV，允许该槽位在后续批次重新作为 RTV 使用
    context_->PSSetShaderResources(0, 1, &null_srv);
    bound_srv = nullptr;
    ++composite_count;
  };

  const auto clear_rgba = to_premul_clear_color(draw_list.clear_color());
  bind_target(current, clear_rgba.data());

  const Rect target_rect = Rect::make_wh(static_cast<float>(width), static_cast<float>(height));

  for (std::size_t index = 0; index < batches.size(); ++index) {
    const auto &batch = batches[index];
    switch (batch.kind) {
      case BatchKind::BeginLayer: {
        const Rect bounds = batch.bounds.intersect(target_rect);
        const bool real = layer_stack.size() < kMaxLayerDepth && !bounds.is_empty()
                          && !is_empty_layer(batches, index);
        layer_stack.push_back(real);
        if (!real) {
          break;
        }
        float downscale = 1.0f;
        while (downscale < 8.0f && batch.sigma / downscale > kMaxBlurSigma) {
          downscale *= 2.0f;
        }
        const std::uint32_t layer_w =
          std::max(1u, static_cast<std::uint32_t>(std::ceil(bounds.width() / downscale)));
        const std::uint32_t layer_h =
          std::max(1u, static_cast<std::uint32_t>(std::ceil(bounds.height() / downscale)));
        LayerSlot &slot = acquire_layer_slot(layer_w, layer_h);
        ++counters_.layer_count;
        counters_.layer_pixels += static_cast<std::uint64_t>(layer_w) * layer_h;
        slot.active = true;
        target_stack.push_back(current);
        active.push_back(
          ActiveLayer {
            .slot_index = static_cast<std::size_t>(&slot - layers_.data()),
            .bounds = bounds,
            .clip = batch.clip.intersect(target_rect),
            .sigma = batch.sigma,
            .alpha = batch.alpha,
            .clip_radius = batch.clip_radius,
            .clip_flags = batch.clip_flags,
            .uv_width = static_cast<float>(layer_w) / static_cast<float>(slot.width),
            .uv_height = static_cast<float>(layer_h) / static_cast<float>(slot.height),
            .width = layer_w,
            .height = layer_h,
          }
        );
        current = Target {
          slot.color.rtv.get(), layer_w, layer_h, bounds.left, bounds.top, downscale,
        };
        bind_target(current, kTransparentClear);
        break;
      }
      case BatchKind::EndLayer: {
        if (layer_stack.empty()) {
          break;
        }
        const bool real = layer_stack.back();
        layer_stack.pop_back();
        if (real) {
          ActiveLayer layer = active.back();
          active.pop_back();
          LayerSlot &slot = layers_[layer.slot_index];
          slot.active = false;
          const float scaled_sigma =
            layer.sigma * static_cast<float>(layer.width) / std::max(layer.bounds.width(), 1.0f);
          if (scaled_sigma >= 0.25f) {
            record_blur(slot, scaled_sigma);
            bound_pipeline = PipelineKind::None;
            bound_srv = nullptr;
            bound_sampler = nullptr;
          }
          current = target_stack.empty() ? main : target_stack.back();
          if (!target_stack.empty()) {
            target_stack.pop_back();
          }
          bind_target(current, nullptr);
          composite_layer(layer);
        }
        break;
      }
      case BatchKind::Mesh: {
        if (batch.count == 0) {
          break;
        }
        if (bound_pipeline != PipelineKind::Mesh) {
          context_->IASetInputLayout(mesh_layout_.get());
          context_->IASetPrimitiveTopology(win32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
          context_->VSSetShader(mesh_vs_.get(), nullptr, 0);
          context_->PSSetShader(mesh_ps_.get(), nullptr, 0);
          bound_pipeline = PipelineKind::Mesh;
        }
        if (!mesh_vb_bound) {
          win32::ID3D11Buffer *const vb = mesh_buffer_.buffer.get();
          context_->IASetVertexBuffers(0, 1, &vb, &kMeshStride, &kZeroOffset);
          mesh_vb_bound = true;
          quad_vb_bound = false;
        }
        ++counters_.draw_calls;
        context_->Draw(batch.count, batch.first);
        break;
      }
      default: {
        if (batch.count == 0) {
          break;
        }
        if (bound_pipeline != PipelineKind::Quad) {
          context_->IASetInputLayout(quad_layout_.get());
          context_->IASetPrimitiveTopology(win32::D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
          context_->VSSetShader(quad_vs_.get(), nullptr, 0);
          context_->PSSetShader(quad_ps_.get(), nullptr, 0);
          bound_pipeline = PipelineKind::Quad;
        }
        if (!quad_vb_bound) {
          win32::ID3D11Buffer *const vb = quad_buffer_.buffer.get();
          context_->IASetVertexBuffers(0, 1, &vb, &kQuadStride, &kZeroOffset);
          quad_vb_bound = true;
          mesh_vb_bound = false;
        }
        win32::ID3D11ShaderResourceView *const target_srv =
          batch.scene_frame ? scenes_.view(batch) :
          has_image(batch)  ? images_.at(batch.image->id()).srv.get() :
                              atlas_srv_.get();
        // 只有普通图片使用 mipmap，渐变色标和场景纹理保持线性采样。
        const bool is_image = batch.kind == BatchKind::QuadImage && batch.image != nullptr;
        win32::ID3D11SamplerState *const target_sampler =
          is_image ? mipmap_sampler_.get() : linear_sampler_.get();
        if (bound_sampler != target_sampler) {
          context_->PSSetSamplers(0, 1, &target_sampler);
          bound_sampler = target_sampler;
        }
        if (bound_srv != target_srv) {
          ++counters_.texture_switches;
          context_->PSSetShaderResources(0, 1, &target_srv);
          bound_srv = target_srv;
        }
        ++counters_.draw_calls;
        context_->DrawInstanced(4, batch.count, 0, batch.first);
        break;
      }
    }
  }

  // 未闭合的图层在帧末尾统一合成
  while (!active.empty()) {
    ActiveLayer layer = active.back();
    active.pop_back();
    LayerSlot &slot = layers_[layer.slot_index];
    slot.active = false;
    current = target_stack.empty() ? main : target_stack.back();
    if (!target_stack.empty()) {
      target_stack.pop_back();
    }
    bind_target(current, nullptr);
    composite_layer(layer);
  }

  if (bound_srv != nullptr) {
    context_->PSSetShaderResources(0, 1, &null_srv);
  }
  finish_layers();
}

void Dx11DeviceCore::wait_idle() {
  if (!context_ || removed()) {
    return;
  }
  if (idle_fence_.is_valid()) {
    idle_fence_.signal(context4_.get());
    context_->Flush();
    if (idle_fence_.wait()) {
      return;
    }
  }
  if (!idle_query_) {
    return;
  }
  context_->End(idle_query_.get());
  context_->Flush();
  win32::BOOL done = win32::kFalse;
  while (context_->GetData(idle_query_.get(), &done, sizeof(done), 0) == win32::kSFalse) {
    if (removed()) {
      return;
    }
    std::this_thread::yield();
  }
}

} // namespace yuri::graphics::rhi::dx11
