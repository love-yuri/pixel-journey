//
// Created by love-yuri on 2026/3/25.
//

export module yuri.profiling:frame_clock;

import std;

using namespace std::chrono;
using namespace std::chrono_literals;

namespace yuri::profiling {

struct FrameClock {
  /**
   * 当前帧时间 - 单位 微秒
   * 每帧开始以及输入事件到达时由窗口循环更新，其余代码永远不要手动更新或者赋值
   * 提升访问性能，直接暴露接口
   */
  std::uint64_t now = 0;

  void update() {
    now = duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count();
  }
};

// 导出frame_clock
export FrameClock frame_clock;

} // namespace yuri::profiling
