//
// yuri.graphics 2D UI 渲染性能基准测试（与 bk/ Skia 基准完全一致的 5 组 1280x720 场景）
//
module;
#include <png.h>
#include <time.h>
export module yuri.bench.render;

import std;
import yuri.graphics;
import yuri.ui;
import yuri.core;
import yuri.configuration;
import yuri.platform;
import yuri.application;

using namespace yuri;

using namespace yuri::graphics;
using namespace yuri::ui;
using namespace yuri::ui::components;
using namespace yuri::ui::layout;

constexpr int kWidth = 1280;                         // 基准渲染画布宽度
constexpr int kHeight = 720;                         // 基准渲染画布高度
constexpr std::uint32_t kInFlight = 3;               // 飞行中帧缓冲数量（三缓冲）
constexpr int kWarmupFrames = 200;                   // 每轮计时前的预热帧数
constexpr std::uint64_t kMaxMeasureFrames = 1 << 20; // 采样帧数硬上限，防止失控
constexpr double kTargetSeconds = 3.0;               // 每轮计时的目标时长（秒）
constexpr int kDefaultRepetitions = 3;               // 每个场景默认的计时轮数
int repetition_count = kDefaultRepetitions;          // 每个场景的计时轮数，可由 --reps 覆盖
constexpr int kSnapshotFrame = 40;                   // 导出快照时渲染的帧序号

/** 读取进程 CPU 时间（纳秒）。 */
std::uint64_t process_cpu_time_ns() noexcept {
  timespec ts {};
  if (clock_gettime(CLOCK_PROCESS_CPUTIME_ID, &ts) != 0) {
    return 0;
  }
  return static_cast<std::uint64_t>(ts.tv_sec) * 1'000'000'000ull
         + static_cast<std::uint64_t>(ts.tv_nsec);
}

/** 读取 AMD GPU 硬件占用率（0~100），不可用时返回 -1。 */
int read_gpu_busy_percent() {
  for (const auto *path : { "/sys/class/drm/card1/device/gpu_busy_percent",
                            "/sys/class/drm/card0/device/gpu_busy_percent" }) {
    std::ifstream file(path);
    int value = -1;
    if (file >> value) {
      return value;
    }
  }
  return -1;
}

/** 读取当前进程常驻内存（MB）。 */
double read_rss_mb() {
  std::ifstream file("/proc/self/status");
  std::string line;
  while (std::getline(file, line)) {
    if (line.starts_with("VmRSS:")) {
      std::istringstream iss(line.substr(6));
      double kb = 0.0;
      if (iss >> kb) {
        return kb / 1024.0;
      }
    }
  }
  return 0.0;
}

/** 将预乘 BGRA8 像素写出为 PNG，仅用于人工核对渲染结果。 */
void write_png(
  const std::filesystem::path &path,
  const std::uint32_t width,
  const std::uint32_t height,
  const std::uint8_t *bgra
) {
  FILE *const file = std::fopen(path.c_str(), "wb");
  if (file == nullptr) {
    return;
  }
  png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, nullptr, nullptr, nullptr);
  png_infop info = png == nullptr ? nullptr : png_create_info_struct(png);
  std::vector<png_byte> row(static_cast<std::size_t>(width) * 4u);
  if (info == nullptr || setjmp(png_jmpbuf(png)) != 0) {
    if (png != nullptr) {
      png_destroy_write_struct(&png, info != nullptr ? &info : nullptr);
    }
    std::fclose(file);
    return;
  }
  png_init_io(png, file);
  png_set_IHDR(
    png,
    info,
    width,
    height,
    8,
    PNG_COLOR_TYPE_RGBA,
    PNG_INTERLACE_NONE,
    PNG_COMPRESSION_TYPE_DEFAULT,
    PNG_FILTER_TYPE_DEFAULT
  );
  png_write_info(png, info);
  for (std::uint32_t y = 0; y < height; ++y) {
    const std::uint8_t *src = bgra + static_cast<std::size_t>(y) * width * 4u;
    for (std::uint32_t x = 0; x < width; ++x) {
      row[x * 4u] = src[x * 4u + 2u];      // R
      row[x * 4u + 1u] = src[x * 4u + 1u]; // G
      row[x * 4u + 2u] = src[x * 4u];      // B
      row[x * 4u + 3u] = src[x * 4u + 3u]; // A
    }
    png_write_row(png, row.data());
  }
  png_write_end(png, info);
  png_destroy_write_struct(&png, &info);
  std::fclose(file);
}

/** 读取 GPU 当前核心频率（MHz），不可用时返回 -1。 */
int read_gpu_clock_mhz() {
  // 在 hwmon 下查找标签为 sclk 的频率传感器，只在首次调用时解析路径。
  static const std::string clock_file = [] {
    std::error_code error;
    const std::filesystem::path hwmon { "/sys/class/drm/card1/device/hwmon" };
    for (const auto &entry : std::filesystem::directory_iterator { hwmon, error }) {
      std::ifstream label(entry.path() / "freq1_label");
      std::string text;
      if (label >> text && text == "sclk") {
        return (entry.path() / "freq1_input").string();
      }
    }
    return std::string {};
  }();
  if (clock_file.empty()) {
    return -1;
  }
  std::ifstream file(clock_file);
  long long hz = -1;
  if (!(file >> hz) || hz < 0) {
    return -1;
  }
  return static_cast<int>(hz / 1'000'000);
}

/** 单轮场景采样结果。 */
struct RunStats {
  std::uint64_t frames = 0;     // 采样帧数
  double fps = 0.0;             // 平均帧率
  double avg_ms = 0.0;          // 平均帧耗时
  double p50_ms = 0.0;          // 中位帧耗时
  double p95_ms = 0.0;          // P95 帧耗时
  double p99_ms = 0.0;          // P99 帧耗时
  double record_ms = 0.0;       // 平均 CPU 录制耗时
  double submit_ms = 0.0;       // 平均提交与等待耗时
  double cpu_percent = 0.0;     // 进程 CPU 占用
  double gpu_ms = -1.0;         // 平均 GPU 耗时，负值表示不可用
  double gpu_percent = -1.0;    // GPU 耗时占帧间隔的比例，负值表示不可用
  double hw_gpu_percent = -1.0; // 硬件 GPU 占用均值，负值表示不可用
  int hw_gpu_peak = -1;         // 硬件 GPU 占用峰值
  double rss_mb = 0.0;          // 常驻内存
  int sclk_min_mhz = -1;        // 采样期间 GPU 最低核心频率
  int sclk_avg_mhz = -1;        // 采样期间 GPU 平均核心频率
  int sclk_max_mhz = -1;        // 采样期间 GPU 最高核心频率
};

/** 取一组数值的中位数。 */
template <typename T>
[[nodiscard]] double median_of(std::vector<T> values) {
  if (values.empty()) {
    return 0.0;
  }
  std::ranges::sort(values);
  const auto mid = values.size() / 2;
  return values.size() % 2 == 1 ? static_cast<double>(values[mid]) :
                                  (static_cast<double>(values[mid - 1]) + values[mid]) * 0.5;
}

/** 取各轮结果中同一数值字段的列表。 */
template <typename T>
[[nodiscard]] std::vector<T> pick(const std::vector<RunStats> &runs, const T RunStats::*member) {
  std::vector<T> values;
  values.reserve(runs.size());
  for (const auto &run : runs) {
    values.push_back(run.*member);
  }
  return values;
}

/** 取各轮结果的中位数统计，峰值取最大值。 */
[[nodiscard]] RunStats median_stats(const std::vector<RunStats> &runs) {
  RunStats med;
  med.frames = static_cast<std::uint64_t>(median_of(pick(runs, &RunStats::frames)));
  med.fps = median_of(pick(runs, &RunStats::fps));
  med.avg_ms = median_of(pick(runs, &RunStats::avg_ms));
  med.p50_ms = median_of(pick(runs, &RunStats::p50_ms));
  med.p95_ms = median_of(pick(runs, &RunStats::p95_ms));
  med.p99_ms = median_of(pick(runs, &RunStats::p99_ms));
  med.record_ms = median_of(pick(runs, &RunStats::record_ms));
  med.submit_ms = median_of(pick(runs, &RunStats::submit_ms));
  med.cpu_percent = median_of(pick(runs, &RunStats::cpu_percent));
  med.gpu_ms = median_of(pick(runs, &RunStats::gpu_ms));
  med.gpu_percent = median_of(pick(runs, &RunStats::gpu_percent));
  med.hw_gpu_percent = median_of(pick(runs, &RunStats::hw_gpu_percent));
  med.hw_gpu_peak = std::ranges::max(pick(runs, &RunStats::hw_gpu_peak));
  med.rss_mb = median_of(pick(runs, &RunStats::rss_mb));
  med.sclk_min_mhz = std::ranges::min(pick(runs, &RunStats::sclk_min_mhz));
  med.sclk_avg_mhz = static_cast<int>(median_of(pick(runs, &RunStats::sclk_avg_mhz)));
  med.sclk_max_mhz = std::ranges::max(pick(runs, &RunStats::sclk_max_mhz));
  return med;
}

/** 打印一行场景统计，两套实现使用同一格式以便逐项对比。 */
void print_stats(const std::string_view tag, const std::string_view name, const RunStats &s) {
  std::println(
    "{:<11} {:<15} | frames={:<6} | FPS={:>8.1f} | avg={:>6.3f}ms p50={:>6.3f} p95={:>6.3f} "
    "p99={:>6.3f} | rec={:>6.3f}ms sub+wait={:>6.3f}ms | CPU={:>5.1f}% | GPU={:>6.3f}ms "
    "({:>5.1f}%) | HW_GPU={:>5.1f}% (pk {:>3d}%) | RSS={:>6.1f}MB | SCLK={:>4}/{:>4}/{:>4}MHz",
    tag,
    name,
    s.frames,
    s.fps,
    s.avg_ms,
    s.p50_ms,
    s.p95_ms,
    s.p99_ms,
    s.record_ms,
    s.submit_ms,
    s.cpu_percent,
    s.gpu_ms,
    s.gpu_percent,
    s.hw_gpu_percent,
    s.hw_gpu_peak,
    s.rss_mb,
    s.sclk_min_mhz,
    s.sclk_avg_mhz,
    s.sclk_max_mhz
  );
}

/** 离屏 GPU 基准运行器：通过 yuri.graphics RHI 三缓冲 OffscreenTarget 测量无锁极限性能。 */
class OffscreenBenchRunner final {
public:
  OffscreenBenchRunner() :
    target_(rhi::default_device().create_offscreen_target(kWidth, kHeight, kInFlight)) {
  }

  /** 设置快照输出目录，非空时每个场景在计时前导出一帧 PNG 供人工核对画面。 */
  void set_snapshot_dir(const std::filesystem::path &dir) {
    snapshot_dir_ = dir;
  }

  /** 执行单个场景：多轮计时取中位数，输出与 Skia 基线对齐的统计指标。 */
  template <typename DrawFn>
  void run_scenario(const std::string_view name, DrawFn &&draw_fn) {
    if (!snapshot_dir_.empty()) {
      snapshot(name, draw_fn);
    }

    std::vector<RunStats> runs;
    for (int rep = 1; rep <= repetition_count; ++rep) {
      for (int i = 0; i < kWarmupFrames; ++i) {
        auto *const canvas = target_->begin_frame();
        draw_fn(canvas, i);
        target_->submit(false);
      }
      target_->wait_idle();
      static_cast<void>(target_->take_gpu_frame_ms());

      const auto stats = measure(draw_fn);
      print_stats(std::format("[Yuri r{}]", rep), name, stats);
      runs.push_back(stats);
    }
    print_stats("[Yuri med]", name, median_stats(runs));
  }

private:
  /** 采样一轮：持续渲染到目标时长，统计帧耗时分布、CPU、GPU 与内存。 */
  template <typename DrawFn>
  [[nodiscard]] RunStats measure(DrawFn &&draw_fn) {
    using ms = std::chrono::duration<double, std::milli>;
    std::vector<double> frame_ms(kMaxMeasureFrames);
    double record_ms_sum = 0.0;
    double submit_ms_sum = 0.0;
    double gpu_ms_sum = 0.0;
    std::size_t gpu_samples = 0;
    double hw_gpu_sum = 0.0;
    std::size_t hw_gpu_samples = 0;
    int hw_gpu_peak = -1;
    int sclk_min_mhz = std::numeric_limits<int>::max(); // 采样期间最低核心频率
    int sclk_max_mhz = -1;                              // 采样期间最高核心频率
    long long sclk_sum_mhz = 0;                         // 核心频率累计值
    std::size_t sclk_samples = 0;                       // 核心频率采样数

    std::atomic<bool> sampling { true };
    std::jthread gpu_sampler([&]() {
      while (sampling.load(std::memory_order_relaxed)) {
        if (const int busy = read_gpu_busy_percent(); busy >= 0) {
          hw_gpu_sum += static_cast<double>(busy);
          hw_gpu_peak = std::max(hw_gpu_peak, busy);
          ++hw_gpu_samples;
        }
        if (const int mhz = read_gpu_clock_mhz(); mhz > 0) {
          sclk_min_mhz = std::min(sclk_min_mhz, mhz);
          sclk_max_mhz = std::max(sclk_max_mhz, mhz);
          sclk_sum_mhz += mhz;
          ++sclk_samples;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
      }
    });

    std::uint64_t frames = 0;
    const auto wall_start = std::chrono::steady_clock::now();
    const auto cpu_start_ns = process_cpu_time_ns();
    while (frames < kMaxMeasureFrames) {
      const auto t0 = std::chrono::steady_clock::now();
      auto *const canvas = target_->begin_frame();
      const float gpu_ms = target_->take_gpu_frame_ms();
      const auto t1 = std::chrono::steady_clock::now();
      draw_fn(canvas, static_cast<int>(frames));
      const auto t2 = std::chrono::steady_clock::now();
      target_->submit(true);
      const auto t3 = std::chrono::steady_clock::now();

      frame_ms[static_cast<std::size_t>(frames)] = ms(t3 - t0).count();
      record_ms_sum += ms(t2 - t1).count();
      submit_ms_sum += ms(t1 - t0).count() + ms(t3 - t2).count();
      if (gpu_ms >= 0.0f) {
        gpu_ms_sum += gpu_ms;
        ++gpu_samples;
      }
      ++frames;
      if (std::chrono::duration<double>(t3 - wall_start).count() >= kTargetSeconds) {
        break;
      }
    }

    // 等待全部飞行中帧完成，纳入尾部 GPU 工作时间
    target_->wait_idle();
    if (const float tail_gpu = target_->take_gpu_frame_ms(); tail_gpu >= 0.0f) {
      gpu_ms_sum += tail_gpu;
      ++gpu_samples;
    }
    const auto wall_end = std::chrono::steady_clock::now();
    const auto cpu_end_ns = process_cpu_time_ns();
    sampling.store(false, std::memory_order_relaxed);
    gpu_sampler.join();

    frame_ms.resize(static_cast<std::size_t>(frames));
    std::ranges::sort(frame_ms);
    const auto percentile = [&](const double p) {
      const auto idx = static_cast<std::size_t>(p * static_cast<double>(frames - 1));
      return frame_ms[idx];
    };

    RunStats stats;
    stats.frames = frames;
    const double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();
    stats.fps = static_cast<double>(frames) / wall_sec;
    stats.avg_ms = wall_sec * 1000.0 / static_cast<double>(frames);
    const double cpu_sec = static_cast<double>(cpu_end_ns - cpu_start_ns) / 1e9;
    stats.cpu_percent = cpu_sec / wall_sec * 100.0;
    stats.record_ms = record_ms_sum / static_cast<double>(frames);
    stats.submit_ms = submit_ms_sum / static_cast<double>(frames);
    if (gpu_samples > 0) {
      stats.gpu_ms = gpu_ms_sum / static_cast<double>(gpu_samples);
      stats.gpu_percent = stats.gpu_ms / stats.avg_ms * 100.0;
    }
    if (hw_gpu_samples > 0) {
      stats.hw_gpu_percent = hw_gpu_sum / static_cast<double>(hw_gpu_samples);
    }
    stats.hw_gpu_peak = hw_gpu_peak;
    if (sclk_samples > 0) {
      stats.sclk_min_mhz = sclk_min_mhz;
      stats.sclk_avg_mhz = static_cast<int>(sclk_sum_mhz / static_cast<long long>(sclk_samples));
      stats.sclk_max_mhz = sclk_max_mhz;
    }
    stats.rss_mb = read_rss_mb();
    stats.p50_ms = percentile(0.50);
    stats.p95_ms = percentile(0.95);
    stats.p99_ms = percentile(0.99);
    return stats;
  }

  /** 渲染固定的一帧并导出 PNG，用于与 Skia 基线逐像素核对画面。 */
  template <typename DrawFn>
  void snapshot(const std::string_view name, DrawFn &&draw_fn) {
    auto *const canvas = target_->begin_frame();
    draw_fn(canvas, kSnapshotFrame);
    target_->submit(false);
    target_->wait_idle();
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight * 4u);
    const auto stride = static_cast<std::size_t>(kWidth) * 4u;
    if (target_->readback_bgra(pixels.data(), stride)) {
      write_png(
        snapshot_dir_ / std::format("yuri_{}.png", name),
        static_cast<std::uint32_t>(kWidth),
        static_cast<std::uint32_t>(kHeight),
        pixels.data()
      );
    }
  }

  std::unique_ptr<rhi::OffscreenTarget> target_; // 离屏 GPU 渲染目标
  std::filesystem::path snapshot_dir_;           // 快照输出目录，为空时不导出
};

/** 基准用的无平台宿主：和真实窗口走同一条事件路由，把悬停注入控件树。 */
class BenchHost final : public WindowBase {
public:
  /**
   * 以 root 为事件入口创建宿主。
   * @param root 基准控件树的根控件
   */
  explicit BenchHost(Widget &root) : WindowBase(root) {
  }

  /**
   * 把指针移动到入口坐标 (x, y)。
   * @param x 横坐标
   * @param y 纵坐标
   */
  void hover_at(const float x, const float y) {
    handle_event(platform::PointerMotion { x, y });
  }
};

/** 场景 1：与 demo 等价的控件树逐帧渲染测试。 */
void bench_demo_ui(OffscreenBenchRunner &runner) {
  Widget root;
  BenchHost host(root);
  root.set_layout(new HBoxLayout());
  root.resize(static_cast<float>(kWidth), static_cast<float>(kHeight));

  auto *const splitter = new Splitter(&root);
  splitter->set_min_left_width(300);

  auto *const border = new Border(splitter);
  auto *const left_widget = new Widget(border);
  auto *const left_layout = new VBoxLayout();
  border->set_padding(10);
  left_widget->set_layout(left_layout);
  left_layout->set_spacing(10);

  auto *const btn1 = new Button("首页", left_widget);
  auto *const btn2 = new Button("-------- 首页 --------", left_widget);
  btn2->set_vertical_alignment(VerticalAlignment::Center);
  btn2->set_horizontal_alignment(HorizontalAlignment::Center);
  auto *const btn3 = new Button("首页", left_widget);

  auto *const right_widget = new Widget(splitter);
  right_widget->set_layout(new VBoxLayout());

  root.update_layout();

  const std::array<Button *, 3> buttons { btn1, btn2, btn3 };
  runner.run_scenario("demo_ui", [&](Canvas *canvas, const int frame) {
    const auto active = static_cast<std::size_t>(frame) % buttons.size();
    // 每帧把悬停切换到下一个按钮，与旧基准的场景保持一致
    const auto &b = buttons[active]->hit_test_bounds();
    host.hover_at(b.center_x(), b.center_y());
    root.update_layout();
    canvas->clear(colors::white);
    root.render(canvas);
  });
}

/** 场景 2：1000 个带圆角、边框与半透明混合的矩形。 */
void bench_rects_1000(OffscreenBenchRunner &runner) {
  Paint fill_paint;
  fill_paint.set_anti_alias(true);
  fill_paint.set_style(PaintStyle::Fill);

  Paint stroke_paint;
  stroke_paint.set_anti_alias(true);
  stroke_paint.set_style(PaintStyle::Stroke);
  stroke_paint.set_stroke_width(1.0f);

  runner.run_scenario("rects_1000", [&](Canvas *canvas, const int frame) {
    canvas->clear(0xFF181A20);
    constexpr int kCols = 40;
    constexpr int kRows = 25;
    const float cell_w = static_cast<float>(kWidth) / kCols;
    const float cell_h = static_cast<float>(kHeight) / kRows;
    const float phase = static_cast<float>(frame % 60) * 0.05f;

    for (int r = 0; r < kRows; ++r) {
      for (int c = 0; c < kCols; ++c) {
        const float x = static_cast<float>(c) * cell_w + 2.0f;
        const float y = static_cast<float>(r) * cell_h + 2.0f;
        const float w = cell_w - 4.0f;
        const float h = cell_h - 4.0f;
        const float radius = static_cast<float>((r + c) % 7) * 1.5f;
        const auto cr = static_cast<Channel>((c * 6 + frame) & 0xFF);
        const auto cg = static_cast<Channel>((r * 10 + 64) & 0xFF);
        const auto cb = static_cast<Channel>((180 + static_cast<int>(phase * 20.0f)) & 0xFF);
        fill_paint.set_color(from_argb(210, cr, cg, cb));
        stroke_paint.set_color(from_argb(255, 220, 225, 235));
        const auto rect = Rect::make_xywh(x, y, w, h);
        canvas->draw_round_rect(rect, radius, radius, fill_paint);
        canvas->draw_round_rect(rect.make_inset(0.5f, 0.5f), radius, radius, stroke_paint);
      }
    }
  });
}

/** 场景 3：120 张典型 UI 卡片（背景 + 边框 + 进度条 + 中英文 TextBlob）。 */
void bench_ui_cards_text(OffscreenBenchRunner &runner) {
  Font title_font = font::default_font();
  title_font.set_size(13.0f);

  Font sub_font = font::default_font();
  sub_font.set_size(11.0f);

  constexpr int kCols = 10;
  constexpr int kRows = 12;
  constexpr int kCards = kCols * kRows;
  std::vector<TextBlobPtr> titles;
  std::vector<TextBlobPtr> subs;
  titles.reserve(kCards);
  subs.reserve(kCards);
  for (int i = 0; i < kCards; ++i) {
    const auto title_str = std::format("卡片 Card {:03d}", i + 1);
    const auto sub_str = std::format("状态: 正常 {}%", 50 + (i % 50));
    titles.push_back(TextBlob::make(title_str, title_font));
    subs.push_back(TextBlob::make(sub_str, sub_font));
  }

  Paint card_bg;
  card_bg.set_anti_alias(true);
  card_bg.set_color(0xFFFFFFFF);
  Paint card_border;
  card_border.set_anti_alias(true);
  card_border.set_style(PaintStyle::Stroke);
  card_border.set_stroke_width(1.0f);
  card_border.set_color(0xFFD0D5DD);
  Paint bar_bg;
  bar_bg.set_anti_alias(true);
  bar_bg.set_color(0xFFE4E7EC);
  Paint bar_fg;
  bar_fg.set_anti_alias(true);
  bar_fg.set_color(0xFF2E90FA);
  Paint text_paint;
  text_paint.set_anti_alias(true);
  text_paint.set_color(0xFF1D2939);
  Paint sub_paint;
  sub_paint.set_anti_alias(true);
  sub_paint.set_color(0xFF667085);

  runner.run_scenario("ui_cards_text", [&](Canvas *canvas, const int frame) {
    canvas->clear(0xFFF2F4F7);
    const float cw = static_cast<float>(kWidth) / kCols;
    const float ch = static_cast<float>(kHeight) / kRows;
    const float anim = static_cast<float>(frame % 100) / 100.0f;

    for (int r = 0; r < kRows; ++r) {
      for (int c = 0; c < kCols; ++c) {
        const int idx = r * kCols + c;
        const float x = static_cast<float>(c) * cw + 4.0f;
        const float y = static_cast<float>(r) * ch + 4.0f;
        const float w = cw - 8.0f;
        const float h = ch - 8.0f;
        const auto rect = Rect::make_xywh(x, y, w, h);

        canvas->draw_round_rect(rect, 6.0f, 6.0f, card_bg);
        canvas->draw_round_rect(rect.make_inset(0.5f, 0.5f), 6.0f, 6.0f, card_border);
        canvas->draw_text_blob(titles[idx], x + 8.0f, y + 18.0f, text_paint);
        canvas->draw_text_blob(subs[idx], x + 8.0f, y + 34.0f, sub_paint);

        const auto track = Rect::make_xywh(x + 8.0f, y + h - 10.0f, w - 16.0f, 5.0f);
        canvas->draw_round_rect(track, 2.5f, 2.5f, bar_bg);
        const float ratio = 0.15f + 0.85f * std::fmod(anim + static_cast<float>(idx) * 0.03f, 1.0f);
        const auto fill = Rect::make_xywh(x + 8.0f, y + h - 10.0f, (w - 16.0f) * ratio, 5.0f);
        canvas->draw_round_rect(fill, 2.5f, 2.5f, bar_fg);
      }
    }
  });
}

/** 场景 4：200 行高密度中英文混排文本（约 4000+ 字形/帧）。 */
void bench_text_heavy(OffscreenBenchRunner &runner) {
  Font text_font = font::default_font();
  text_font.set_size(13.0f);

  constexpr int kCols = 5;
  constexpr int kRows = 40;
  std::vector<TextBlobPtr> blobs;
  blobs.reserve(kCols * kRows);
  for (int i = 0; i < kCols * kRows; ++i) {
    const auto line = std::format("日志[{:03d}] 渲染帧率 FPS={:.1f} OK", i, 60.0 + (i % 120));
    blobs.push_back(TextBlob::make(line, text_font));
  }

  Paint paint;
  paint.set_anti_alias(true);
  paint.set_color(0xFFE6EDF3);

  runner.run_scenario("text_heavy", [&](Canvas *canvas, const int frame) {
    canvas->clear(0xFF0D1117);
    const float scroll_y = static_cast<float>(frame % 16);
    for (int r = 0; r < kRows; ++r) {
      for (int c = 0; c < kCols; ++c) {
        const float x = 10.0f + static_cast<float>(c) * 252.0f;
        const float y = 16.0f + static_cast<float>(r) * 17.5f + scroll_y * 0.25f;
        canvas->draw_text_blob(blobs[r * kCols + c], x, y, paint);
      }
    }
  });
}

/** 场景 5：5000 个动态混合图元压力测试（圆角矩形 + 边框 + 圆 + 裁剪区）。 */
void bench_stress_5000(OffscreenBenchRunner &runner) {
  Paint fill;
  fill.set_anti_alias(true);
  fill.set_style(PaintStyle::Fill);
  Paint stroke;
  stroke.set_anti_alias(true);
  stroke.set_style(PaintStyle::Stroke);
  stroke.set_stroke_width(1.5f);

  runner.run_scenario("stress_5000", [&](Canvas *canvas, const int frame) {
    canvas->clear(0xFF101218);
    const float t = static_cast<float>(frame) * 0.03f;

    canvas->save();
    canvas->clip_rect(Rect::make_xywh(20.0f, 20.0f, kWidth - 40.0f, kHeight - 40.0f));

    for (int i = 0; i < 3000; ++i) {
      const float x = static_cast<float>((i * 37 + frame * 3) % (kWidth - 32));
      const float y = static_cast<float>((i * 53 + frame * 2) % (kHeight - 24));
      fill.set_color(from_argb(
        180,
        static_cast<Channel>((i * 5 + frame) & 0xFF),
        static_cast<Channel>((i * 11) & 0xFF),
        static_cast<Channel>((i * 17 + 80) & 0xFF)
      ));
      canvas->draw_round_rect(Rect::make_xywh(x, y, 28.0f, 18.0f), 4.0f, 4.0f, fill);
    }

    for (int i = 0; i < 1000; ++i) {
      const float x = static_cast<float>((i * 41 + frame) % (kWidth - 40));
      const float y = static_cast<float>((i * 61 + frame * 2) % (kHeight - 28));
      stroke.set_color(from_argb(
        220, static_cast<Channel>((200 + i) & 0xFF), static_cast<Channel>((120 + i * 3) & 0xFF), 255
      ));
      canvas->draw_round_rect(Rect::make_xywh(x, y, 36.0f, 22.0f), 6.0f, 6.0f, stroke);
    }

    for (int i = 0; i < 1000; ++i) {
      const float cx = 40.0f + static_cast<float>((i * 73 + frame * 4) % (kWidth - 80));
      const float cy = 40.0f + static_cast<float>((i * 29 + frame * 3) % (kHeight - 80));
      const float r = 4.0f + static_cast<float>(i % 7) + std::sin(t + static_cast<float>(i)) * 1.5f;
      fill.set_color(from_argb(200, 90, 210, static_cast<Channel>((150 + i) & 0xFF)));
      canvas->draw_circle(cx, cy, r, fill);
    }

    canvas->restore();
  });
}

/**
 * 渲染一张覆盖全部新绘制能力的样张并导出 PNG，用于人工核对效果。
 * @param dir 输出目录
 */
void snapshot_features(const std::filesystem::path &dir) {
  constexpr std::uint32_t kWidth = 640;  // 样张宽度
  constexpr std::uint32_t kHeight = 400; // 样张高度
  constexpr const char *kIconDirectory = // yuri-music 的图标目录
    "/home/yuri/love-yuri/yuri-music/resources/svg";

  std::vector<svg::SvgDocumentPtr> icons; // 样张底部的真实图标
  for (const auto *const name :
       { "home", "search", "settings", "play", "heart_filled", "library", "favorites", "radio" }) {
    const auto path = std::filesystem::path(kIconDirectory) / std::format("{}.svg", name);
    icons.push_back(svg::SvgDocument::load_from_file(path));
  }

  auto target = rhi::default_device().create_offscreen_target(kWidth, kHeight, 1);
  auto *const canvas = target->begin_frame();
  canvas->clear(0xFF1E2228);

  // (a) 抗锯齿的三角形填充
  PathBuilder triangle;
  triangle.move_to(20, 160).line_to(160, 160).line_to(20, 20).close();
  Paint cyan;
  cyan.set_color(from_argb(255, 86, 204, 242));
  canvas->draw_path(triangle.detach(), cyan);

  // (b) 二次贝塞尔波浪线的半透明描边，拐角处不应叠加变深
  PathBuilder wave;
  wave.move_to(190, 90);
  for (int i = 0; i < 13; ++i) {
    wave.quad_to(
      190 + static_cast<float>(i) * 32.0f + 16.0f,
      i % 2 == 0 ? 20.0f : 160.0f,
      190 + static_cast<float>(i + 1) * 32.0f,
      90.0f
    );
  }
  Paint stroke;
  stroke.set_color(from_argb(160, 255, 120, 140));
  stroke.set_style(PaintStyle::Stroke);
  stroke.set_stroke_width(5.0f);
  stroke.set_stroke_cap(StrokeCap::Round);
  stroke.set_stroke_join(StrokeJoin::Round);
  canvas->draw_path(wave.detach(), stroke);

  // (c) 旋转的圆角矩形与椭圆
  canvas->save();
  canvas->translate(90, 240);
  canvas->rotate(30.0f);
  Paint white;
  white.set_color(colors::white);
  canvas->draw_round_rect(Rect::make_xywh(-60, -12, 120, 24), 8.0f, 8.0f, white);
  canvas->restore();
  Paint yellow;
  yellow.set_color(colors::yellow);
  canvas->draw_oval(Rect::make_xywh(200, 210, 100, 60), yellow);

  // (d) 无 hinting 的亚像素文本，先描边后填充
  Font font = font::default_font();
  font.set_size(34.0f);
  font.set_hinting(false);
  font.set_subpixel(true);
  const auto blob = TextBlob::make("歌词 Lyrics 泡泡", font);
  Paint outline;
  outline.set_color(0xFF101820);
  outline.set_style(PaintStyle::Stroke);
  outline.set_stroke_width(6.0f);
  canvas->draw_text_blob(blob, 330, 290, outline);
  Paint text_fill;
  text_fill.set_color(colors::white);
  canvas->draw_text_blob(blob, 330, 290, text_fill);

  // (e) 模糊图层：卡片下方的阴影与背后的彩色辉光
  const Rect card = Rect::make_xywh(330, 40, 280, 170);
  Paint glow_layer;
  glow_layer.set_blur_sigma(16.0f);
  const Rect glow_bounds = Rect::make_xywh(300, 10, 320, 230); // 辉光图层范围
  canvas->save_layer(&glow_bounds, &glow_layer);
  Paint glow;
  glow.set_color(from_argb(255, 255, 76, 119));
  canvas->draw_oval(Rect::make_xywh(340, 20, 140, 90), glow);
  glow.set_color(from_argb(255, 76, 196, 255));
  canvas->draw_oval(Rect::make_xywh(460, 100, 140, 90), glow);
  canvas->restore();
  Paint shadow_layer;
  shadow_layer.set_blur_sigma(6.0f);
  const Rect shadow_bounds = Rect::make_xywh(300, 30, 320, 220); // 阴影图层范围
  canvas->save_layer(&shadow_bounds, &shadow_layer);
  Paint shadow;
  shadow.set_color(0xFF000000);
  canvas->draw_round_rect(card.make_offset(0.0f, 6.0f), 14.0f, 14.0f, shadow);
  canvas->restore();
  Paint card_paint;
  card_paint.set_color(0xFFFFFFFF);
  canvas->draw_round_rect(card, 14.0f, 14.0f, card_paint);

  // (f) 真实图标，按 1/4 相位做亚像素定位
  float icon_x = 10.0f;
  for (const auto &icon : icons) {
    if (icon) {
      canvas->draw_svg(*icon, Rect::make_xywh(icon_x, 320.5f, 44.0f, 44.0f), colors::white);
    }
    icon_x += 52.25f;
  }

  target->submit(false);
  target->wait_idle();
  std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight * 4u);
  if (target->readback_bgra(pixels.data(), static_cast<std::size_t>(kWidth) * 4u)) {
    write_png(dir / "features.png", kWidth, kHeight, pixels.data());
    std::println("新功能样张：{} 个图标，输出 {}", icons.size(), (dir / "features.png").string());
  }
}

/** 按需渲染检查用的控件：动画推进时绘制一根从左向右移动的色条。 */
class MovingBar final : public MouseWidget {
public:
  /**
   * 创建色条。
   * @param parent 父控件
   */
  explicit MovingBar(Widget *parent) : MouseWidget(parent) {
    set_fixed_height(24.f);
  }

  /** 开始一秒钟的移动动画；动画每帧向宿主请求重绘。 */
  void start() {
    start_animation<&MovingBar::set_progress>(0.f, 1.f, 1000.f);
  }

  /**
   * 绘制色条。
   * @param canvas 目标画布
   */
  void paint(Canvas *canvas) override {
    Paint paint;
    paint.set_color(0xff7355c8);
    canvas->draw_rect(
      Rect::make_xywh(progress_ * std::max(0.f, width() - 40.f), 0.f, 40.f, height()), paint
    );
  }

private:
  /**
   * 动画推进时更新位置并请求重绘。
   * @param progress 动画进度，范围 [0, 1]
   */
  void set_progress(const float progress) {
    progress_ = progress;
    request_repaint();
  }

  float progress_ = 0.f; // 动画进度
};

/**
 * 检查按需渲染：窗口静止时不产生帧，动画期间帧率跟随显示器的刷新率。
 * 三个阶段依次是空闲、动画、空闲，各一秒，用延迟任务切换，同时验证调度器的定时唤醒。
 */
void run_on_demand_check() {
  Application::init();
  Window window(640, 320, "yuri.graphics on-demand check");
  auto &content = window.content();
  const auto layout = new VBoxLayout();
  content.set_layout(layout);
  layout->set_spacing(10.f);
  static_cast<void>(new Label("空闲时不绘制；下一秒色条开始移动", &content));
  auto *const bar = new MovingBar(&content);
  window.show();

  std::array<std::uint64_t, 3> frames {}; // 各阶段结束时的累计帧数
  const auto count = [&] {
    const auto snapshot = yuri::profiling::render_stats->snapshot();
    return snapshot.windows.empty() ? 0 : snapshot.windows.front().frame_count;
  };
  ui::dispatcher.post_delayed(std::chrono::seconds(1), [&] {
    frames[0] = count();
    bar->start();
  });
  ui::dispatcher.post_delayed(std::chrono::seconds(2), [&] {
    frames[1] = count();
  });
  ui::dispatcher.post_delayed(std::chrono::seconds(3), [&] {
    frames[2] = count();
    window.close();
  });
  const auto started = std::chrono::steady_clock::now();
  Application::exec();
  const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(
    std::chrono::steady_clock::now() - started
  );

  std::println("按需渲染检查完成，耗时 {} ms", elapsed.count());
  std::println("  首帧到空闲 1 秒结束：{} 帧", frames[0]);
  std::println("  动画的 1 秒：{} 帧", frames[1] - frames[0]);
  std::println("  动画结束后的 1 秒：{} 帧", frames[2] - frames[1]);
}

/** 在真实窗口的交换链路径上按合成器的节奏连续渲染，并穿插两次尺寸变化，配合校验层做冒烟检查。 */
void run_window_smoke() {
  constexpr int kFrames = 240;       // 冒烟检查渲染的帧数
  constexpr int kFirstResize = 80;   // 第一次调整窗口尺寸的帧序号
  constexpr int kSecondResize = 160; // 第二次调整窗口尺寸的帧序号

  Application::init();
  auto &display = *Application::instance()->display();
  Window window(900, 600, "yuri.graphics swapchain smoke");
  auto &content = window.content();
  content.set_layout(new HBoxLayout());
  auto *const splitter = new Splitter(&content);
  splitter->set_min_left_width(300);
  auto *const border = new Border(splitter);
  auto *const left = new Widget(border);
  const auto layout = new VBoxLayout();
  border->set_padding(10);
  left->set_layout(layout);
  layout->set_spacing(10);
  for (const auto text : { "首页", "-------- 首页 --------", "设置 Settings" }) {
    static_cast<void>(new Button(text, left));
  }
  (new Widget(splitter))->set_layout(new VBoxLayout());
  window.show();

  const auto started = std::chrono::steady_clock::now();
  for (int frame = 0; frame < kFrames; ++frame) {
    // 平铺型合成器由自己决定窗口尺寸，可能不接受这两次调整
    if (frame == kFirstResize) {
      window.set_content_size(640, 400);
    } else if (frame == kSecondResize) {
      window.set_content_size(1100, 760);
    }
    window.request_redraw();
    // 等合成器显示上一帧再画下一帧，帧率跟随显示器的刷新率
    while (!window.ready_to_render()) {
      display.poll();
      display.wait(window.wakeup_delay());
    }
    window.render_frame();
  }
  const auto elapsed =
    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - started);
  std::println(
    "窗口交换链冒烟检查完成：{} 帧，{:.2f} ms，平均 {:.1f} fps，含两次尺寸变化",
    kFrames,
    elapsed.count(),
    static_cast<double>(kFrames) * 1000.0 / elapsed.count()
  );
}

extern "C++" int main(const int argc, const char **argv) {
  std::filesystem::path snapshot_dir; // 指定 --snapshot 时的快照输出目录
  bool window_smoke = false;          // 是否只运行窗口交换链冒烟检查
  bool on_demand = false;             // 是否只运行按需渲染检查
  for (int i = 1; i < argc; ++i) {
    const std::string_view option = argv[i];
    if (option == "--window") {
      window_smoke = true;
    } else if (option == "--on-demand") {
      on_demand = true;
    } else if (i + 1 < argc && option == "--snapshot") {
      snapshot_dir = argv[++i];
      std::filesystem::create_directories(snapshot_dir);
    } else if (i + 1 < argc && option == "--features") {
      std::filesystem::path features_dir = argv[++i]; // 新功能样张的输出目录
      std::filesystem::create_directories(features_dir);
      OffscreenBenchRunner runner;
      snapshot_features(features_dir);
      return 0;
    } else if (i + 1 < argc && option == "--reps") {
      repetition_count = std::max(1, std::atoi(argv[++i]));
    }
  }
  if (window_smoke) {
    run_window_smoke();
    return 0;
  }
  if (on_demand) {
    run_on_demand_check();
    return 0;
  }
  std::println(
    "=== yuri.graphics 2D UI 渲染性能测试 ({}x{}, debug_mode={}) ===",
    kWidth,
    kHeight,
    is_debug_mode
  );
  OffscreenBenchRunner runner;
  runner.set_snapshot_dir(snapshot_dir);
  bench_demo_ui(runner);
  bench_rects_1000(runner);
  bench_ui_cards_text(runner);
  bench_text_heavy(runner);
  bench_stress_5000(runner);
  return 0;
}
