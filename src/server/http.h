#pragma once
#include <memory>
#include <string>

namespace ds {

struct ServerOptions {
  int port = 0;            // 0 = 随机端口
  std::string token;       // 空 = 随机生成
  int idleExitSec = 60;    // 浏览器全部断开后多久退出；<= 0 不自动退出
};

class AppServer {
 public:
  AppServer();
  ~AppServer();
  // 绑定 127.0.0.1；失败返回 false
  bool bind(const ServerOptions& o);
  int port() const;
  const std::string& token() const;
  // 阻塞运行直到 stop() 或空闲退出
  void run();
  void stop();

 private:
  struct Impl;
  std::unique_ptr<Impl> d;
};

}  // namespace ds
