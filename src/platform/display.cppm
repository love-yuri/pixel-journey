//
// 平台连接接口：事件循环与原生窗口的来源。各平台后端实现它，上层只依赖这一份抽象。
//
export module yuri.platform:display;

import std;
import :native_window;

export namespace yuri::platform {

/** 能被唤醒的事件循环。任务队列在投递任务后调用 wake()，让阻塞中的事件循环及时处理。 */
class WakeTarget {
public:
  virtual ~WakeTarget() = default;

  /** 从任意线程唤醒事件循环，可以在任意线程调用。 */
  virtual void wake() noexcept = 0;
};

/**
 * 平台连接：一个进程内只在一个线程上使用。
 * 除 wake() 外的全部方法都必须在创建它的线程上调用。
 */
class Display : public WakeTarget {
public:
  ~Display() override = default;

  /**
   * 处理已经到达或已经排队的事件，不阻塞。
   * @return 是否处理了事件；为真时调用方应再次轮询
   */
  virtual bool poll() = 0;

  /**
   * 等待下一个事件、唤醒或超时，并处理随之到达的事件。
   * @param timeout 最长等待时间，空值表示一直等待
   * @return 是否处理了事件
   */
  virtual bool wait(std::optional<std::chrono::milliseconds> timeout) = 0;

  /** 从任意线程唤醒正在等待的事件循环。 */
  void wake() noexcept override = 0;

  /** 连接是否仍然可用；显示服务断开后为假，事件循环应随之退出。 */
  [[nodiscard]] virtual bool is_alive() const noexcept = 0;

  /**
   * 由 UI 线程将文本交给系统剪贴板。
   * @param text UTF-8 文本
   * @return 系统接收成功时为真，未实现的后端返回假
   */
  [[nodiscard]] virtual bool clipboard_set_text(std::string_view text) noexcept {
    return false;
  }

  /** 当前平台是否支持同时创建多个顶层窗口。 */
  [[nodiscard]] virtual bool supports_multiple_windows() const noexcept {
    return true;
  }

  /**
   * 创建原生窗口。
   * @param desc 窗口描述
   * @param handler 事件接收者，必须比返回的窗口活得久
   * @return 原生窗口
   */
  [[nodiscard]] virtual std::unique_ptr<NativeWindow>
  create_window(const WindowDesc &desc, WindowHandler &handler) = 0;
};

} // namespace yuri::platform
