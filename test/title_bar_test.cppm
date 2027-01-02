export module yuri.test.title_bar;

import std;
import win32;
import yuri.application;
import yuri.graphics;
import yuri.platform;
import yuri.ui;

using namespace yuri;
using namespace yuri::graphics;

/**
 * 输出出错位置，便于从 CTest 日志直接定位失败的像素检查。
 * @param condition 检查结果
 * @param message 失败原因
 * @param location 检查位置
 */
void check(
  const bool condition,
  const std::string_view message,
  const std::source_location location = std::source_location::current()
) {
  if (condition) {
    return;
  }
  std::cerr << std::format("{}:{} {}\n", location.file_name(), location.line(), message);
  std::exit(1);
}

/**
 * 在隐藏窗口上验证各按钮悬停时的透明像素和圆角范围。
 * @param app 已连接平台的应用
 */
void test_title_bar([[maybe_unused]] const Application &app) {
  ui::Window window(360, 200);
  const auto height = ui::components::install_title_bar(window);
  ui::components::install_title_bar(window);
  check(height > 0 && window.overlays().size() == 1, "重复安装应复用同一标题栏");
  window.arrange_overlays();
  auto *const bar = window.overlays().front();
  const auto width = window.content_width();
  check(bar->width() == width && bar->height() == height, "标题栏应贴合窗口宽度");

  auto *const plugin = new ui::Widget();
  plugin->set_fixed_size(80.0f, 32.0f);
  check(ui::components::set_title_bar_left_widget(window, plugin), "标题栏应支持左侧插件");
  window.arrange_overlays();
  check(
    bar->children().size() == 1 && plugin->width() == 80.0f && plugin->height() == 32.0f,
    "左侧插件应按期望尺寸布局"
  );
  check(plugin->y() * 2 + plugin->height() == height, "左侧插件应在标题栏内垂直居中");
  plugin->set_fixed_height(28.0f);
  window.arrange_overlays();
  check(plugin->y() == 6.0f && plugin->height() == 28.0f, "头像应与按钮悬停底板上下对齐");

  const auto hwnd = static_cast<win32::HWND>(window.native_window().native_handle().window);
  const auto scale = window.scale();
  win32::POINT origin {};
  win32::ClientToScreen(hwnd, &origin);
  const auto plugin_point =
    win32::makelparam(origin.x + std::lround(30 * scale), origin.y + std::lround(20 * scale));
  check(
    win32::SendMessageW(hwnd, win32::kWmNcHitTest, 0, plugin_point) == win32::kHtClient,
    "左侧插件区域应交给客户区"
  );
  const auto caption_point = win32::makelparam(
    origin.x + std::lround(width * 0.5f * scale), origin.y + std::lround(20 * scale)
  );
  check(
    win32::SendMessageW(hwnd, win32::kWmNcHitTest, 0, caption_point) == win32::kHtCaption,
    "标题栏空白区域仍应可拖动窗口"
  );
  auto target =
    rhi::default_device().create_offscreen_target(width, static_cast<unsigned>(height), 1);
  std::vector<Color> pixels(width * static_cast<unsigned>(height));
  const auto sample = [&](const int x, const int y) {
    return color_alpha(pixels[y * width + x]);
  };
  const auto draw = [&] {
    auto *canvas = target->begin_frame();
    canvas->clear(colors::transparent);
    bar->render(canvas);
    target->submit(false);
    return target->readback_bgra(pixels.data(), width * sizeof(Color));
  };
  check(draw() && sample(5, 16) == 0, "标题栏空白处必须完全透明");
  win32::HIGHCONTRASTW contrast { sizeof(contrast) };
  win32::SystemParametersInfoW(win32::kSpiGetHighContrast, sizeof(contrast), &contrast, 0);
  const bool high_contrast = (contrast.dwFlags & win32::kHcfHighContrastOn) != 0;
  int x = static_cast<int>(width) - 89;
  for (const int button : { win32::kHtMinButton, win32::kHtMaxButton, win32::kHtClose }) {
    const auto point =
      win32::makelparam(origin.x + std::lround(x * scale), origin.y + std::lround(20 * scale));
    check(win32::SendMessageW(hwnd, win32::kWmNcHitTest, 0, point) == button, "按钮中心命中错误");
    win32::SendMessageW(hwnd, win32::kWmNcMouseMove, button, point);
    check(draw(), "无法读回悬停画面");
    // 四条边的中点必须有底色，边外和圆角最外侧应保持透明。
    for (const int offset : { -14, 13 }) {
      check(sample(x + offset, 20) && sample(x, 20 + offset), "悬停底色应覆盖四条边的中点");
      check(!sample(x + offset, 20 + offset), "圆角外应透明");
    }
    for (const int offset : { -15, 14 }) {
      check(!sample(x + offset, 20) && !sample(x, 20 + offset), "底色应限制在 28 × 28 内");
    }
    win32::SendMessageW(hwnd, win32::kWmNcMouseLeave, 0, 0);
    check(draw() && (high_contrast || !sample(x, 9)), "移出后应清除悬停底色");
    x += 34;
  }
}

/** 在平台连接生效期间运行标题栏测试。 */
extern "C++" int main() {
  Application::create(test_title_bar);
  return 0;
}
