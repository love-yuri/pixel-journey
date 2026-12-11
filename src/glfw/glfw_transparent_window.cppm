//
// Created by yuri on 2026/12/11.
//
module;
#ifdef _WIN32
#define NOMINMAX
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>
#endif

export module yuri.glfw:transparent_window;

import std;
import :window;
import yuri.glfw.api;
import yuri.vulkan;
import yuri.core;
import yuri.skia;

#ifdef _WIN32
class LayeredBitmap; // 分层窗口的像素位图，仅 Windows 使用
#endif

export namespace glfw {

/**
 * 帧缓冲带透明通道的窗口，没有绘制的地方透出桌面。
 * Windows 上作为 Window 的帧插件：画面先渲染到离屏纹理，读回后交给分层窗口逐像素合成；
 * 其他平台由桌面合成器直接混合交换链的预乘 Alpha。
 */
class TransparentWindow
#ifdef _WIN32
  : public Window,
    private FramePlugin
#else
  : public Window
#endif
{
public:
  /**
   * 创建透明窗口，背景默认完全透明。
   * @param width 初始宽度。
   * @param height 初始高度。
   * @param title 窗口标题。
   * @param hints 原生窗口样式。
   */
  TransparentWindow(int width, int height, std::string_view title, const WindowHints &hints = {});

  /** 释放离屏渲染资源。 */
  ~TransparentWindow() override;

#ifdef _WIN32
  // 下面两个函数实现 FramePlugin，由 Window 每帧调用
  /** 按窗口当前的帧缓冲尺寸准备离屏渲染目标，返回本帧的画布。 */
  [[nodiscard]] skia::SkCanvas *begin_frame() override;

  /** 把离屏渲染结果读回并提交给分层窗口。 */
  bool end_frame() override;

  skia::sk_sp<skia::SkSurface> surface_;  // 离屏渲染目标
  std::unique_ptr<LayeredBitmap> bitmap_; // 分层窗口的像素位图
#endif
};

} // namespace glfw

#ifdef _WIN32

/**
 * 分层窗口的 32 位预乘 Alpha 位图，每帧写入像素后提交给窗口。
 */
class LayeredBitmap final {
public:
  /**
   * 创建位图。
   * @param width 宽度
   * @param height 高度
   */
  LayeredBitmap(int width, int height);

  /** 释放位图和设备上下文。 */
  ~LayeredBitmap();

  LayeredBitmap(const LayeredBitmap &) = delete;
  LayeredBitmap &operator=(const LayeredBitmap &) = delete;

  /** 位图宽度。 */
  [[nodiscard]] int width() const noexcept {
    return width_;
  }

  /** 位图高度。 */
  [[nodiscard]] int height() const noexcept {
    return height_;
  }

  /** 每行字节数。 */
  [[nodiscard]] int stride() const noexcept {
    return width_ * 4;
  }

  /** 像素的可写起点，行自上而下排列，顺序为预乘 Alpha 的 BGRA。 */
  [[nodiscard]] void *bits() const noexcept {
    return bits_;
  }

  /**
   * 把当前像素提交给分层窗口。
   * @param window 窗口指针
   * @return 是否提交成功
   */
  bool update(GLFWwindow *window) const;

private:
  int width_ = 0;            // 位图宽度
  int height_ = 0;           // 位图高度
  void *bits_ = nullptr;     // 位图像素
  HDC dc_ = nullptr;         // 位图选入的设备上下文
  HBITMAP bitmap_ = nullptr; // 32 位 DIB
};

LayeredBitmap::LayeredBitmap(const int width, const int height) : width_(width), height_(height) {
  BITMAPINFO info {};
  info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
  info.bmiHeader.biWidth = width;
  // 负高度表示行自上而下排列，与 Skia 读回的顺序一致
  info.bmiHeader.biHeight = -height;
  info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  info.bmiHeader.biCompression = BI_RGB;
  dc_ = CreateCompatibleDC(nullptr);
  bitmap_ = CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits_, nullptr, 0);
  if (bitmap_ == nullptr) {
    bits_ = nullptr;
    return;
  }
  // 位图必须一直选入设备上下文，才能交给 UpdateLayeredWindow
  DeleteObject(SelectObject(dc_, bitmap_));
}

LayeredBitmap::~LayeredBitmap() {
  if (bitmap_ != nullptr) {
    DeleteObject(bitmap_);
  }
  if (dc_ != nullptr) {
    DeleteDC(dc_);
  }
}

bool LayeredBitmap::update(GLFWwindow *window) const {
  if (window == nullptr || bitmap_ == nullptr) {
    return false;
  }
  // Win32 接口要求可写指针，这里不会修改传入的尺寸、坐标和混合参数
  SIZE size { width_, height_ };
  POINT source { 0, 0 };
  BLENDFUNCTION blend { AC_SRC_OVER, 0, 255, AC_SRC_ALPHA };
  return UpdateLayeredWindow(
           glfwGetWin32Window(window), nullptr, nullptr, &size, dc_, &source, 0, &blend, ULW_ALPHA
         )
         != FALSE;
}

/**
 * 把窗口设为逐像素透明的分层窗口，画面由 LayeredBitmap 提供。
 * @param window 窗口指针
 */
void set_window_layered(GLFWwindow *window) {
  if (window == nullptr) {
    return;
  }
  const auto handle = glfwGetWin32Window(window);
  SetWindowLongPtrW(handle, GWL_EXSTYLE, GetWindowLongPtrW(handle, GWL_EXSTYLE) | WS_EX_LAYERED);
}

#endif

namespace glfw {

/** 返回帧缓冲保留透明通道的窗口样式。 */
WindowHints transparent_hints(const WindowHints &hints) {
  auto result = hints;
  result.transparent = true;
  return result;
}

TransparentWindow::TransparentWindow(
  const int width,
  const int height,
  const std::string_view title,
  const WindowHints &hints
) :
#ifdef _WIN32
  Window(width, height, title, transparent_hints(hints), this)
#else
  Window(width, height, title, transparent_hints(hints))
#endif
{
#ifdef _WIN32
  set_window_layered(native_handle());
#endif
  background_color_ = skia::skia_colors::transparent;
}

TransparentWindow::~TransparentWindow() {
#ifdef _WIN32
  // 离屏渲染目标等 GPU 空闲后再释放
  vulkan_context->skia_direct_context->flushAndSubmit(skia::GrSyncCpu::kYes);
#endif
}

#ifdef _WIN32

skia::SkCanvas *TransparentWindow::begin_frame() {
  const auto [width, height] = vk::get_buffer_size(native_handle());
  if (width == 0 || height == 0) {
    // 窗口暂时没有可绘制的面积，跳过本帧
    return nullptr;
  }

  // 窗口尺寸变化后按新的帧缓冲尺寸重建离屏渲染目标
  if (
    !surface_ || surface_->width() != static_cast<int>(width)
    || surface_->height() != static_cast<int>(height)
  ) {
    surface_ = skia::create_offscreen_surface(
      static_cast<int>(width), static_cast<int>(height), vulkan_context->skia_direct_context.get()
    );
  }
  return surface_->getCanvas();
}

bool TransparentWindow::end_frame() {
  const auto info = surface_->imageInfo();
  if (
    bitmap_ == nullptr || bitmap_->width() != info.width() || bitmap_->height() != info.height()
  ) {
    bitmap_ = std::make_unique<LayeredBitmap>(info.width(), info.height());
  }
  // 位图创建失败时没有可写的像素，等待下一次按尺寸重建
  if (bitmap_->bits() == nullptr) {
    return false;
  }

  // readPixels 会先提交本帧的绘制再同步读回，像素直接写入分层窗口的位图
  surface_->readPixels(info, bitmap_->bits(), bitmap_->stride(), 0, 0);
  if (!bitmap_->update(native_handle())) {
    // 每帧都会重试，失败只提示一次避免刷屏
    static bool reported = false;
    if (!reported) {
      reported = true;
      yuri::warn("分层窗口提交画面失败");
    }
  }
  return false;
}

#endif

} // namespace glfw
