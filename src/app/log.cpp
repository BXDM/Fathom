#include "log.h"

#include <windows.h>
#include <shlobj.h>

#include <cstdio>
#include <mutex>

namespace ds {

namespace {
std::mutex g_mu;
FILE* g_f = nullptr;
}  // namespace

std::wstring appDataDir() {
  PWSTR p = nullptr;
  std::wstring dir;
  if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &p))) dir = p;
  CoTaskMemFree(p);
  if (dir.empty()) dir = L".";
  dir += L"\\Fathom";
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

void logInit() {
  std::lock_guard lk(g_mu);
  if (g_f) return;
  g_f = _wfopen((appDataDir() + L"\\log.txt").c_str(), L"wb");
}

void logLine(const std::string& s) {
  std::lock_guard lk(g_mu);
  if (!g_f) return;
  SYSTEMTIME st;
  GetLocalTime(&st);
  std::fprintf(g_f, "%02d:%02d:%02d.%03d %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, s.c_str());
  std::fflush(g_f);
}

}  // namespace ds
