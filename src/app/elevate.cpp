#include "elevate.h"

#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>

#include "../scan/wire.h"
#include "../win/util.h"
#include "log.h"

namespace ds {

namespace {
constexpr wchar_t kPipePrefix[] = L"\\\\.\\pipe\\Fathom-";

std::wstring randomHex(size_t bytes) {
  std::vector<uint8_t> b(bytes);
  BCryptGenRandom(nullptr, b.data(), static_cast<ULONG>(b.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG);
  static const wchar_t* hex = L"0123456789abcdef";
  std::wstring s;
  for (auto c : b) {
    s += hex[c >> 4];
    s += hex[c & 15];
  }
  return s;
}

struct Handle {
  HANDLE h = nullptr;
  explicit Handle(HANDLE x = nullptr) : h(x) {}
  ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
  Handle(const Handle&) = delete;
  Handle& operator=(const Handle&) = delete;
};
}  // namespace

bool isElevated() {
  HANDLE tok = nullptr;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) return false;
  TOKEN_ELEVATION el{};
  DWORD n = 0;
  bool r = GetTokenInformation(tok, TokenElevation, &el, sizeof el, &n) && el.TokenIsElevated;
  CloseHandle(tok);
  return r;
}

ScanBatch runElevatedMftScan(const std::wstring& volume, std::atomic<bool>& cancel, const ProgressFn& progress) {
  std::wstring pipeName = std::wstring(kPipePrefix) + randomHex(16);
  Handle pipe(CreateNamedPipeW(pipeName.c_str(), PIPE_ACCESS_INBOUND | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                               PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, 0,
                               1 << 20, 0, nullptr));
  if (pipe.h == INVALID_HANDLE_VALUE) throw ScanError("无法创建命名管道");

  wchar_t exe[MAX_PATH * 2];
  GetModuleFileNameW(nullptr, exe, MAX_PATH * 2);
  std::wstring params = L"--scan-worker " + volume.substr(0, 2) + L" " + pipeName;
  SHELLEXECUTEINFOW sei{sizeof sei};
  sei.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
  sei.lpVerb = L"runas";
  sei.lpFile = exe;
  sei.lpParameters = params.c_str();
  sei.nShow = SW_HIDE;
  if (!ShellExecuteExW(&sei)) {
    DWORD e = GetLastError();
    if (e == ERROR_CANCELLED) throw ElevationDenied();
    throw ScanError("无法启动提权扫描进程");
  }
  Handle proc(sei.hProcess);
  if (!proc.h) throw ScanError("无法启动提权扫描进程");

  Handle ev(CreateEventW(nullptr, TRUE, FALSE, nullptr));
  OVERLAPPED ov{};
  ov.hEvent = ev.h;
  if (!ConnectNamedPipe(pipe.h, &ov)) {
    DWORD e = GetLastError();
    if (e == ERROR_IO_PENDING) {
      HANDLE hs[2] = {ev.h, proc.h};
      for (;;) {
        DWORD w = WaitForMultipleObjects(2, hs, FALSE, 200);
        if (w == WAIT_OBJECT_0) break;
        if (w == WAIT_OBJECT_0 + 1) { CancelIo(pipe.h); throw ScanError("扫描进程意外退出"); }
        if (cancel) { CancelIo(pipe.h); throw ScanError("扫描已取消"); }
      }
      DWORD dummy;
      if (!GetOverlappedResult(pipe.h, &ov, &dummy, FALSE)) throw ScanError("管道连接失败");
    } else if (e != ERROR_PIPE_CONNECTED) {
      throw ScanError("管道连接失败");
    }
  }
  // 只接受我们启动的那个进程
  ULONG clientPid = 0;
  if (!GetNamedPipeClientProcessId(pipe.h, &clientPid) || clientPid != GetProcessId(proc.h))
    throw ScanError("管道客户端校验失败");

  Handle rev(CreateEventW(nullptr, TRUE, FALSE, nullptr));
  wire::Message m;
  for (;;) {
    if (cancel) throw ScanError("扫描已取消");
    if (!wire::receive(pipe.h, rev.h, m)) throw ScanError("扫描进程中断");
    if (m.type == 'P') {
      if (progress) progress(m.progress);
    } else if (m.type == 'E') {
      throw ScanError(m.error);
    } else if (m.type == 'R') {
      return std::move(m.batch);
    }
  }
}

int scanWorkerMain(const std::wstring& volume, const std::wstring& pipe) {
  if (pipe.rfind(kPipePrefix, 0) != 0 || volume.size() != 2 || volume[1] != L':') return 2;
  HANDLE h = INVALID_HANDLE_VALUE;
  for (int i = 0; i < 50 && h == INVALID_HANDLE_VALUE; i++) {
    h = CreateFileW(pipe.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
      if (GetLastError() == ERROR_PIPE_BUSY) WaitNamedPipeW(pipe.c_str(), 200);
      else Sleep(100);
    }
  }
  if (h == INVALID_HANDLE_VALUE) return 3;
  std::atomic<bool> cancel{false};
  try {
    ScanBatch b = scanNtfsMft(volume, cancel, [&](const ScanProgress& p) {
      if (!wire::sendProgress(h, p)) cancel = true;  // 服务端已断开
    });
    wire::sendResult(h, b);
  } catch (const std::exception& e) {
    wire::sendError(h, e.what());
  }
  FlushFileBuffers(h);
  CloseHandle(h);
  return 0;
}

}  // namespace ds
