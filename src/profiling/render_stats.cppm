//
// 渲染性能统计：按窗口记录帧率、帧耗时分解与空闲帧
//

export module yuri.profiling:render_stats;

import std;

export namespace yuri::profiling {

/**
 * 获取单调时钟的当前时间。
 * @return 微秒时间戳
 */
std::uint64_t now_microseconds() noexcept;

/** 后端实际录制的命令和资源用量。 */
struct FrameCounters {
  std::uint32_t draw_calls = 0;           // 包含模糊和合成的绘制调用数
  std::uint32_t quad_count = 0;           // 四边形实例数
  std::uint32_t mesh_vertices = 0;        // 网格顶点数
  std::uint32_t texture_switches = 0;     // 采样纹理绑定次数
  std::uint32_t layer_count = 0;          // 实际使用的离屏图层数
  std::uint64_t layer_pixels = 0;         // 降采样后图层的有效像素总数
  std::uint32_t blur_passes = 0;          // 模糊绘制次数
  std::uint64_t upload_bytes = 0;         // 顶点、实例、图片和字形上传字节数
  std::uint32_t texture_creations = 0;    // 新建图片和图层纹理数
  std::uint32_t buffer_reallocations = 0; // 首次申请或扩容的上传缓冲数
  std::uint32_t present_us = 0;           // 呈现调用及合成器等待，包含在提交耗时内
};

/** 单帧的耗时分解，耗时单位为微秒。 */
struct FrameTiming {
  std::uint64_t start_us = 0;   // 帧开始时间（微秒时间戳）
  std::uint32_t acquire_us = 0; // 等待交换链图像耗时
  std::uint32_t layout_us = 0;  // 更新控件布局耗时
  std::uint32_t render_us = 0;  // 录制界面绘制耗时
  std::uint32_t submit_us = 0;  // 提交与呈现耗时
  FrameCounters counters {};    // 当前帧的后端统计
  float gpu_ms = -1.0f;         // GPU 执行耗时，负值表示不可用
  bool idle = false;            // 是否为空闲帧
  std::uint32_t width = 0;      // 渲染画面宽度
  std::uint32_t height = 0;     // 渲染画面高度
};

/** 单个窗口的渲染性能快照，耗时单位为毫秒。 */
struct WindowStats {
  std::uint64_t id = 0;               // 窗口标识
  std::string title;                  // 窗口标题
  bool visible = true;                // 窗口是否可见
  bool active = false;                // 最近一秒是否有新帧
  std::uint32_t width = 0;            // 渲染画面宽度
  std::uint32_t height = 0;           // 渲染画面高度
  double fps = 0.0;                   // 最近一秒的帧率
  double interval_ms = 0.0;           // 平均帧间隔
  double frame_ms = 0.0;              // 平均每帧 CPU 耗时
  double max_frame_ms = 0.0;          // 最近一秒最大帧耗时
  double layout_ms = 0.0;             // 平均布局耗时
  double render_ms = 0.0;             // 平均绘制耗时
  double submit_ms = 0.0;             // 平均提交耗时
  double acquire_ms = 0.0;            // 平均取帧耗时
  double record_ms = 0.0;             // 平均后端录制与提交耗时，不包含呈现
  double present_ms = 0.0;            // 平均呈现耗时
  FrameCounters counters {};          // 最近一帧实际录制的命令和资源用量
  double cpu_percent = 0.0;           // 渲染耗时占墙钟时间的比例
  double gpu_ms = -1.0;               // 平均 GPU 耗时，负值表示不可用
  double gpu_percent = -1.0;          // GPU 耗时占帧间隔的比例，负值表示不可用
  std::uint64_t frame_count = 0;      // 累计帧数
  std::uint64_t skipped_frames = 0;   // 累计因交换链重建跳过的帧数
  std::uint64_t sampled_frames = 0;   // 最近一秒的采样帧数
  std::uint64_t idle_frame_count = 0; // 最近一秒累计空闲帧数
  double idle_ratio = 0.0;            // 最近一秒空闲帧占比
  std::vector<float> history;         // 最近若干帧的耗时，供曲线图使用
};

/** 一次渲染性能采样的聚合快照。 */
struct RenderSnapshot {
  std::vector<WindowStats> windows; // 已注册的窗口
  double loop_fps = 0.0;            // 应用主循环帧率
  double loop_frame_ms = 0.0;       // 应用主循环平均耗时
  double total_fps = 0.0;           // 所有可见窗口帧率之和
  double total_cpu_percent = 0.0;   // 所有可见窗口渲染占用之和
  double total_gpu_percent = 0.0;   // 所有可见窗口 GPU 占用之和
  std::uint64_t total_frames = 0;   // 所有窗口累计帧数
  std::uint64_t sample_time_us = 0; // 采样时间
};

/** 渲染性能统计器，只允许在 UI 线程访问。 */
class RenderStats {
public:
  /**
   * 注册窗口，重复注册时只更新标题。
   * @param window 窗口地址，仅作为标识
   * @param title 窗口标题
   */
  void add_window(const void *window, std::string_view title);

  /**
   * 注销窗口，统计数据随之丢弃。
   * @param window 窗口地址
   */
  void remove_window(const void *window);

  /**
   * 更新窗口的可见状态。
   * @param window 窗口地址
   * @param visible 窗口是否可见
   */
  void set_window_visible(const void *window, bool visible);

  /**
   * 记录一帧的耗时分解。
   * @param window 窗口地址
   * @param timing 单帧耗时
   */
  void record_frame(const void *window, const FrameTiming &timing);

  /**
   * 记录一次因交换链重建而跳过的帧。
   * @param window 窗口地址
   */
  void record_skipped_frame(const void *window);

  /**
   * 设置当前帧是否有动画在运行，用于判断空闲帧。
   * @param animating 是否有动画在运行
   */
  void set_animating(bool animating) noexcept;

  /** 当前帧是否有动画在运行。 */
  [[nodiscard]] bool animating() const noexcept {
    return animating_;
  }

  /** 开始一次主循环迭代。 */
  void begin_loop();

  /** 结束一次主循环迭代。 */
  void end_loop();

  /**
   * 结束一次主循环迭代。
   * @param frame_drawn 本轮是否绘制了至少一个窗口，未绘制的空转会跳过统计
   */
  void end_loop(bool frame_drawn);

  /** 增加一个性能监控订阅者，用于按需启用 GPU 计时。 */
  void begin_monitoring() noexcept;

  /** 减少一个性能监控订阅者。 */
  void end_monitoring() noexcept;

  /** 当前是否存在性能监控订阅者。 */
  [[nodiscard]] bool monitoring() const noexcept {
    return monitor_count_ > 0;
  }

  /** 生成当前性能快照，统计范围固定为最近一秒。 */
  [[nodiscard]] RenderSnapshot snapshot() const;

private:
  /** 单帧采样。 */
  struct FrameSample {
    std::uint64_t start_us = 0;    // 帧开始时间
    std::uint32_t interval_us = 0; // 距上一帧的间隔
    std::uint32_t total_us = 0;    // 本帧 CPU 总耗时
    std::uint32_t layout_us = 0;   // 布局耗时
    std::uint32_t render_us = 0;   // 绘制耗时
    std::uint32_t acquire_us = 0;  // 等待交换链帧耗时
    std::uint32_t present_us = 0;  // 呈现及同步等待耗时
    std::uint32_t submit_us = 0;   // 提交耗时
    float gpu_ms = -1.0f;          // GPU 耗时
    bool idle = false;             // 是否为空闲帧
  };

  /** 单个窗口的统计记录。 */
  struct WindowRecord {
    FrameCounters counters {};             // 最新一帧的命令和资源用量
    const void *window = nullptr;          // 窗口地址
    std::string title;                     // 窗口标题
    bool visible = true;                   // 窗口是否可见
    std::uint32_t width = 0;               // 渲染画面宽度
    std::uint32_t height = 0;              // 渲染画面高度
    std::uint64_t id = 0;                  // 窗口标识
    std::uint64_t frame_count = 0;         // 累计帧数
    std::uint64_t skipped_frames = 0;      // 累计跳过帧数
    std::uint64_t last_frame_start_us = 0; // 上一帧开始时间
    std::deque<FrameSample> samples;       // 最近的帧采样
  };

  /** 主循环采样。 */
  struct LoopSample {
    std::uint64_t start_us = 0;    // 迭代开始时间
    std::uint32_t duration_us = 0; // 迭代耗时
  };

  /**
   * 查找窗口记录。
   * @param window 窗口地址
   * @return 窗口记录，未注册时为空
   */
  [[nodiscard]] WindowRecord *find(const void *window);

  /**
   * 查找窗口记录。
   * @param window 窗口地址
   * @return 窗口记录，未注册时为空
   */
  [[nodiscard]] const WindowRecord *find(const void *window) const;

  std::vector<WindowRecord> windows_;   // 已注册的窗口
  std::deque<LoopSample> loop_samples_; // 最近的主循环采样
  std::uint64_t next_window_id_ = 1;    // 下一个窗口标识
  std::uint64_t loop_start_us_ = 0;     // 当前迭代开始时间
  std::size_t monitor_count_ = 0;       // 性能监控订阅者数量
  bool animating_ = false;              // 当前帧是否有动画在运行
};

} // namespace yuri::profiling

namespace yuri::profiling {

constexpr std::size_t kSampleCapacity = 180;        // 每个窗口保留的帧采样数
constexpr std::size_t kHistoryPoints = 80;          // 曲线图使用的采样点数
constexpr std::uint64_t kStatsWindowUs = 1'000'000; // 统计时间窗口，单位为微秒

std::uint64_t now_microseconds() noexcept {
  const auto elapsed = std::chrono::steady_clock::now().time_since_epoch();
  return static_cast<std::uint64_t>(
    std::chrono::duration_cast<std::chrono::microseconds>(elapsed).count()
  );
}

void RenderStats::add_window(const void *window, const std::string_view title) {
  if (auto *const record = find(window)) {
    record->title = std::string(title);
    return;
  }

  windows_.push_back(
    WindowRecord { .window = window, .title = std::string(title), .id = next_window_id_++ }
  );
}

void RenderStats::remove_window(const void *window) {
  std::erase_if(windows_, [window](const WindowRecord &record) {
    return record.window == window;
  });
}

void RenderStats::set_window_visible(const void *window, const bool visible) {
  if (auto *const record = find(window)) {
    record->visible = visible;
  }
}

void RenderStats::record_frame(const void *window, const FrameTiming &timing) {
  auto *const record = find(window);
  if (record == nullptr) {
    return;
  }

  const auto interval_us =
    record->last_frame_start_us > 0 && timing.start_us > record->last_frame_start_us ?
      timing.start_us - record->last_frame_start_us :
      0;

  FrameSample sample {
    .start_us = timing.start_us,
    // 长时间空闲后的首帧间隔不计入帧率，避免恢复绘制时出现异常低值
    .interval_us = interval_us <= kStatsWindowUs ? static_cast<std::uint32_t>(interval_us) : 0,
    .total_us = timing.acquire_us + timing.layout_us + timing.render_us + timing.submit_us,
    .layout_us = timing.layout_us,
    .render_us = timing.render_us,
    .acquire_us = timing.acquire_us,
    .present_us = std::min(timing.counters.present_us, timing.submit_us),
    .submit_us = timing.submit_us,
    .gpu_ms = timing.gpu_ms,
    .idle = timing.idle,
  };

  record->counters = timing.counters;
  record->last_frame_start_us = timing.start_us;
  record->width = timing.width;
  record->height = timing.height;
  ++record->frame_count;
  record->samples.push_back(sample);
  if (record->samples.size() > kSampleCapacity) {
    record->samples.pop_front();
  }
}

void RenderStats::record_skipped_frame(const void *window) {
  if (auto *const record = find(window)) {
    ++record->skipped_frames;
  }
}

void RenderStats::set_animating(const bool animating) noexcept {
  animating_ = animating;
}

void RenderStats::begin_loop() {
  loop_start_us_ = now_microseconds();
}

void RenderStats::end_loop() {
  end_loop(true);
}

void RenderStats::end_loop(const bool frame_drawn) {
  if (loop_start_us_ == 0) {
    return;
  }

  const auto end_us = now_microseconds();
  if (frame_drawn) {
    loop_samples_.push_back(
      LoopSample { .start_us = loop_start_us_,
                   .duration_us = static_cast<std::uint32_t>(end_us - loop_start_us_) }
    );
    if (loop_samples_.size() > kSampleCapacity) {
      loop_samples_.pop_front();
    }
  }
  loop_start_us_ = 0;
}

void RenderStats::begin_monitoring() noexcept {
  ++monitor_count_;
}

void RenderStats::end_monitoring() noexcept {
  if (monitor_count_ > 0) {
    --monitor_count_;
  }
}

RenderSnapshot RenderStats::snapshot() const {
  RenderSnapshot snapshot;
  snapshot.sample_time_us = now_microseconds();
  const auto now = snapshot.sample_time_us;

  // 主循环统计
  {
    std::uint64_t oldest_us = now;
    double duration_sum = 0.0;
    std::size_t used = 0;
    for (auto it = loop_samples_.rbegin(); it != loop_samples_.rend(); ++it) {
      if (now < it->start_us || now - it->start_us > kStatsWindowUs) {
        break;
      }
      oldest_us = it->start_us;
      duration_sum += static_cast<double>(it->duration_us);
      ++used;
    }
    if (used > 0 && now > oldest_us) {
      snapshot.loop_fps =
        static_cast<double>(used) * 1'000'000.0 / static_cast<double>(now - oldest_us);
      snapshot.loop_frame_ms = duration_sum / static_cast<double>(used) / 1000.0;
    }
  }

  snapshot.windows.reserve(windows_.size());
  for (const auto &record : windows_) {
    WindowStats stats;
    stats.id = record.id;
    stats.title = record.title;
    stats.visible = record.visible;
    stats.width = record.width;
    stats.height = record.height;
    stats.frame_count = record.frame_count;
    stats.skipped_frames = record.skipped_frames;

    std::uint64_t oldest_us = now;
    std::uint64_t total_us = 0;
    std::uint64_t layout_us = 0;
    std::uint64_t render_us = 0;
    std::uint64_t acquire_us = 0, present_us = 0;
    std::uint64_t submit_us = 0;
    std::uint64_t interval_sum_us = 0;
    std::uint64_t max_us = 0;
    std::uint64_t idle_count = 0;
    double gpu_sum = 0.0;
    std::size_t used = 0;
    std::size_t interval_count = 0;
    std::size_t gpu_count = 0;

    // 从新到旧读取最近一秒的采样
    for (auto it = record.samples.rbegin(); it != record.samples.rend(); ++it) {
      if (now < it->start_us || now - it->start_us > kStatsWindowUs) {
        break;
      }
      oldest_us = it->start_us;
      ++used;
      total_us += it->total_us;
      layout_us += it->layout_us;
      render_us += it->render_us;
      acquire_us += it->acquire_us;
      present_us += it->present_us;
      submit_us += it->submit_us;
      max_us = std::max<std::uint64_t>(max_us, it->total_us);
      if (it->idle) {
        ++idle_count;
      }
      if (it->interval_us > 0) {
        interval_sum_us += it->interval_us;
        ++interval_count;
      }
      if (it->gpu_ms >= 0.0f) {
        gpu_sum += it->gpu_ms;
        ++gpu_count;
      }
    }

    if (used > 0) {
      const auto span_us = now - oldest_us;
      stats.active = true;
      stats.frame_ms = static_cast<double>(total_us) / static_cast<double>(used) / 1000.0;
      stats.layout_ms = static_cast<double>(layout_us) / static_cast<double>(used) / 1000.0;
      stats.render_ms = static_cast<double>(render_us) / static_cast<double>(used) / 1000.0;
      stats.submit_ms = static_cast<double>(submit_us) / static_cast<double>(used) / 1000.0;
      const double divisor = static_cast<double>(used) * 1000.0;
      stats.acquire_ms = acquire_us / divisor;
      stats.present_ms = present_us / divisor;
      stats.record_ms = (submit_us - present_us) / divisor;
      stats.counters = record.counters;
      stats.max_frame_ms = static_cast<double>(max_us) / 1000.0;
      stats.sampled_frames = used;
      stats.idle_frame_count = idle_count;
      stats.idle_ratio = static_cast<double>(idle_count) / static_cast<double>(used);
      if (span_us > 0) {
        // 只估计渲染线程主动工作时间，不把等待垂直同步算成 CPU 满载。
        stats.cpu_percent = static_cast<double>(total_us - acquire_us - present_us) * 100.0
                            / static_cast<double>(span_us);
      }
    }
    if (interval_count > 0 && interval_sum_us > 0) {
      stats.interval_ms =
        static_cast<double>(interval_sum_us) / static_cast<double>(interval_count) / 1000.0;
      stats.fps = 1000.0 / stats.interval_ms;
    }
    if (gpu_count > 0) {
      stats.gpu_ms = gpu_sum / static_cast<double>(gpu_count);
      if (stats.interval_ms > 0.0) {
        stats.gpu_percent = stats.gpu_ms / stats.interval_ms * 100.0;
      }
    }

    // 曲线图只取最近的固定数量采样，最旧的在前
    const auto history_size = std::min(kHistoryPoints, record.samples.size());
    stats.history.reserve(history_size);
    for (auto it = record.samples.rbegin(); it != record.samples.rbegin() + history_size; ++it) {
      stats.history.push_back(static_cast<float>(it->total_us) / 1000.0f);
    }
    std::ranges::reverse(stats.history);

    if (record.visible) {
      snapshot.total_fps += stats.fps;
      snapshot.total_cpu_percent += stats.cpu_percent;
      if (stats.gpu_percent >= 0.0) {
        snapshot.total_gpu_percent += stats.gpu_percent;
      }
    }
    snapshot.windows.push_back(std::move(stats));
  }

  for (const auto &window : snapshot.windows) {
    snapshot.total_frames += window.frame_count;
  }
  return snapshot;
}

RenderStats::WindowRecord *RenderStats::find(const void *window) {
  const auto it = std::ranges::find_if(windows_, [window](const WindowRecord &record) {
    return record.window == window;
  });
  return it == windows_.end() ? nullptr : &*it;
}

const RenderStats::WindowRecord *RenderStats::find(const void *window) const {
  const auto it = std::ranges::find_if(windows_, [window](const WindowRecord &record) {
    return record.window == window;
  });
  return it == windows_.end() ? nullptr : &*it;
}

} // namespace yuri::profiling

// 全局统计器实例，模块保证唯一
auto instacne() {
  static yuri::profiling::RenderStats stats;
  return &stats;
}

export namespace yuri::profiling {

/** 全局渲染性能统计器。 */
RenderStats *render_stats = instacne();

} // namespace yuri::profiling
