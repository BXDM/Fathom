// Fathom 入口。
//   Fathom.exe                      启动本地服务并打开浏览器（单实例）
//   Fathom.exe --scan-worker C: P   提权扫描子进程（内部使用）
//   --port N --token T --no-browser    开发用：固定端口/令牌，不打开浏览器
//   --idle-exit N                      浏览器全部断开 N 秒后退出（默认 60，0 不退出）
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <string>

#include "app/elevate.h"
#include "app/log.h"
#include "server/http.h"
#include "win/shell.h"
#include "win/util.h"

using namespace ds;

namespace {

std::wstring instanceFile() { return appDataDir() + L"\\instance"; }

bool readInstance(std::string& url) {
  FILE* f = _wfopen(instanceFile().c_str(), L"rb");
  if (!f) return false;
  char buf[512] = {};
  size_t n = std::fread(buf, 1, sizeof buf - 1, f);
  std::fclose(f);
  url.assign(buf, n);
  return url.rfind("http://127.0.0.1:", 0) == 0;
}

void writeInstance(const std::string& url) {
  FILE* f = _wfopen(instanceFile().c_str(), L"wb");
  if (!f) return;
  std::fwrite(url.data(), 1, url.size(), f);
  std::fclose(f);
}

}  // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
  if (argc >= 4 && std::wstring(argv[1]) == L"--scan-worker") return scanWorkerMain(argv[2], argv[3]);

  ServerOptions opt;
  bool openBrowser = true;
  for (int i = 1; i < argc; i++) {
    std::wstring a = argv[i];
    if (a == L"--port" && i + 1 < argc) opt.port = _wtoi(argv[++i]);
    else if (a == L"--token" && i + 1 < argc) opt.token = toUtf8(argv[++i]);
    else if (a == L"--no-browser") openBrowser = false;
    else if (a == L"--idle-exit" && i + 1 < argc) opt.idleExitSec = _wtoi(argv[++i]);
  }
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);

  // 单实例：已运行则直接打开它的页面
  HANDLE mutex = CreateMutexW(nullptr, TRUE, L"Local\\Fathom.Instance");
  if (GetLastError() == ERROR_ALREADY_EXISTS) {
    std::string url;
    for (int i = 0; i < 40 && !readInstance(url); i++) Sleep(50);
    if (!url.empty()) openUrl(toWide(url));
    return 0;
  }

  logInit();
  logLine(std::string("Fathom start, elevated=") + (isElevated() ? "1" : "0"));
  WSADATA wsa;
  WSAStartup(MAKEWORD(2, 2), &wsa);

  AppServer server;
  if (!server.bind(opt)) {
    logLine("bind failed");
    MessageBoxW(nullptr, L"无法启动本地服务（端口被占用？）", L"Fathom", MB_ICONERROR);
    return 1;
  }
  std::string url = "http://127.0.0.1:" + std::to_string(server.port()) + "/?t=" + server.token();
  logLine("listening on 127.0.0.1:" + std::to_string(server.port()));
  writeInstance(url);
  if (openBrowser) openUrl(toWide(url));
  server.run();
  DeleteFileW(instanceFile().c_str());
  logLine("exit");
  ReleaseMutex(mutex);
  CloseHandle(mutex);
  WSACleanup();
  return 0;
}
