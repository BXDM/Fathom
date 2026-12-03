// Fathom Linux 入口：只提供本地服务，不打开浏览器（通常由 MKit 等反向代理转发）。
//   fathom [--port N] [--token T] [--idle-exit 秒]
//   令牌也可用环境变量 FATHOM_TOKEN 传入（不出现在进程列表里）；默认不自动退出。
#include <signal.h>

#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include "../app/elevate.h"
#include "../app/log.h"
#include "../server/http.h"

using namespace ds;

int main(int argc, char** argv) {
  ServerOptions opt;
  opt.idleExitSec = 0;
  if (const char* t = std::getenv("FATHOM_TOKEN")) opt.token = t;
  for (int i = 1; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--port" && i + 1 < argc) opt.port = std::atoi(argv[++i]);
    else if (a == "--token" && i + 1 < argc) opt.token = argv[++i];
    else if (a == "--idle-exit" && i + 1 < argc) opt.idleExitSec = std::atoi(argv[++i]);
    else if (a == "--no-browser") {}
    else {
      std::fprintf(stderr, "usage: %s [--port N] [--token T] [--idle-exit SEC]\n", argv[0]);
      return 2;
    }
  }

  // SIGINT/SIGTERM 交给专门的线程处理，再正常停止服务
  sigset_t sigs;
  sigemptyset(&sigs);
  sigaddset(&sigs, SIGINT);
  sigaddset(&sigs, SIGTERM);
  pthread_sigmask(SIG_BLOCK, &sigs, nullptr);
  signal(SIGPIPE, SIG_IGN);

  logInit();
  logLine(std::string("Fathom start, elevated=") + (isElevated() ? "1" : "0"));
  AppServer server;
  if (!server.bind(opt)) {
    std::fprintf(stderr, "fathom: 无法监听 127.0.0.1:%d\n", opt.port);
    return 1;
  }
  std::printf("Fathom listening on http://127.0.0.1:%d/?t=%s\n", server.port(),
              opt.token.empty() ? server.token().c_str() : "<token>");
  std::fflush(stdout);
  logLine("listening on 127.0.0.1:" + std::to_string(server.port()));
  std::thread([&server, sigs] {
    int sig = 0;
    sigwait(&sigs, &sig);
    logLine("signal " + std::to_string(sig));
    server.stop();
  }).detach();
  server.run();
  logLine("exit");
  return 0;
}
