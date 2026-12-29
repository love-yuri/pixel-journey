//
// 预览器本地 IPC：在 127.0.0.1 上监听换行分隔的 JSON 消息（每个客户端一条连接）。
//

module;
#ifndef _WIN32
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#endif

export module yuri.preview.ipc;

import std;
#ifdef _WIN32
import win32;
#endif

export namespace yuri::preview {

/** 本地 TCP 监听服务，一个连接里逐行接收 JSON。 */
class PreviewServer final {
public:
  PreviewServer() = default;
  PreviewServer(const PreviewServer &) = delete;
  PreviewServer &operator=(const PreviewServer &) = delete;

  /**
   * 启动监听线程。
   * @param host 监听地址
   * @param port 端口
   * @param on_line 收到一行文本时在后台线程调用
   * @return 是否开始监听
   */
  bool start(
    const std::string &host,
    const unsigned short port,
    std::function<void(std::string)> on_line
  ) {
    if (running_) {
      return false;
    }
#ifdef _WIN32
    win32::WSADATA data {};
    if (win32::WSAStartup(0x0202, &data) != 0) {
      std::cerr << "[preview] WSAStartup 失败\n";
      return false;
    }
    const auto listener = win32::socket(win32::kAfInet, win32::kSockStream, win32::kIpprotoTcp);
    if (listener == win32::kInvalidSocket) {
      std::cerr << "[preview] 创建监听 socket 失败\n";
      win32::WSACleanup();
      return false;
    }
    int reuse = 1;
    win32::setsockopt(
      listener,
      win32::kSolSocket,
      win32::kSoReuseAddr,
      reinterpret_cast<const char *>(&reuse),
      sizeof(reuse)
    );
    win32::SOCKADDR_IN address {};
    address.sin_family = static_cast<decltype(address.sin_family)>(win32::kAfInet);
    address.sin_port = win32::htons(port);
    win32::fill_ipv4_address(address, host.empty() ? "" : host.c_str());
    if (
      win32::bind(listener, reinterpret_cast<const win32::SOCKADDR *>(&address), sizeof(address))
      == win32::kSockError
    ) {
      std::cerr << std::format(
        "[preview] 绑定 {}:{} 失败（错误 {}）\n", host, port, win32::WSAGetLastError()
      );
      win32::closesocket(listener);
      win32::WSACleanup();
      return false;
    }
    if (win32::listen(listener, 4) == win32::kSockError) {
      win32::closesocket(listener);
      win32::WSACleanup();
      return false;
    }
    listener_ = static_cast<std::intptr_t>(listener);
#else
    const int listener = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0) {
      std::cerr << "[preview] 创建监听 socket 失败\n";
      return false;
    }
    int reuse = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address {};
    address.sin_family = AF_INET;
    address.sin_port = htons(port);
    if (host.empty() || host == "0.0.0.0") {
      address.sin_addr.s_addr = htonl(INADDR_ANY);
    } else if (::inet_pton(AF_INET, host.c_str(), &address.sin_addr) != 1) {
      address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    }
    if (::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) < 0) {
      std::cerr << std::format("[preview] 绑定 {}:{} 失败\n", host, port);
      ::close(listener);
      return false;
    }
    if (::listen(listener, 4) < 0) {
      ::close(listener);
      return false;
    }
    listener_ = listener;
#endif
    running_ = true;
    on_line_ = std::move(on_line);
    thread_ = std::thread([this] {
      serve();
    });
    thread_.detach();
    return true;
  }

  /** 关闭监听（在途的 accept 线程会在进程退出时结束）。 */
  void stop() {
    running_ = false;
#ifdef _WIN32
    if (listener_ != 0) {
      win32::closesocket(static_cast<win32::SOCKET>(listener_));
      listener_ = 0;
      win32::WSACleanup();
    }
#else
    if (listener_ >= 0) {
      ::close(listener_);
      listener_ = -1;
    }
#endif
  }

private:
  /** 接收一个连接并逐行派发，断线后继续等待下一个连接。 */
  void serve() {
    while (running_) {
#ifdef _WIN32
      const auto listener = static_cast<win32::SOCKET>(listener_);
      const auto client = win32::accept(listener, nullptr, nullptr);
      if (client == win32::kInvalidSocket) {
        break;
      }
      std::string buffer;
      char chunk[4096];
      while (running_) {
        const auto received = win32::recv(client, chunk, sizeof(chunk), 0);
        if (received <= 0) {
          break;
        }
        buffer.append(chunk, static_cast<std::size_t>(received));
        std::size_t newline = std::string::npos;
        while ((newline = buffer.find('\n')) != std::string::npos) {
          std::string line = buffer.substr(0, newline);
          buffer.erase(0, newline + 1);
          if (!line.empty() && line.back() == '\r') {
            line.pop_back();
          }
          if (on_line_ && !line.empty()) {
            on_line_(std::move(line));
          }
        }
      }
      win32::closesocket(client);
#else
      const int client = ::accept(listener_, nullptr, nullptr);
      if (client < 0) {
        break;
      }
      std::string buffer;
      char chunk[4096];
      while (running_) {
        const auto received = ::recv(client, chunk, sizeof(chunk), 0);
        if (received <= 0) {
          break;
        }
        buffer.append(chunk, static_cast<std::size_t>(received));
        std::size_t newline = std::string::npos;
        while ((newline = buffer.find('\n')) != std::string::npos) {
          std::string line = buffer.substr(0, newline);
          buffer.erase(0, newline + 1);
          if (!line.empty() && line.back() == '\r') {
            line.pop_back();
          }
          if (on_line_ && !line.empty()) {
            on_line_(std::move(line));
          }
        }
      }
      ::close(client);
#endif
    }
  }

  bool running_ = false;                     // 是否仍在接受连接
  std::intptr_t listener_ = 0;               // 监听 socket 句柄
  std::thread thread_;                       // 接收线程（detached）
  std::function<void(std::string)> on_line_; // 行回调
};

} // namespace yuri::preview
