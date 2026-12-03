#include "../app/log.h"

#include <sys/stat.h>
#include <sys/time.h>

#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <mutex>

#include "util.h"

namespace ds {

namespace {
std::mutex g_mu;
FILE* g_f = nullptr;
}  // namespace

// $FATHOM_DATA，否则 $XDG_DATA_HOME/Fathom 或 ~/.local/share/Fathom
std::wstring appDataDir() {
  std::string dir;
  if (const char* d = std::getenv("FATHOM_DATA"); d && *d) {
    dir = d;
  } else if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) {
    dir = std::string(x) + "/Fathom";
  } else {
    const char* h = std::getenv("HOME");
    dir = std::string(h && *h ? h : ".") + "/.local/share/Fathom";
  }
  for (size_t i = 1; i <= dir.size(); i++)
    if (i == dir.size() || dir[i] == '/') mkdir(dir.substr(0, i).c_str(), 0700);
  return toWide(dir);
}

void logInit() {
  std::lock_guard lk(g_mu);
  if (g_f) return;
  g_f = openFile(appDataDir() + L"/log.txt", "wb");
}

void logLine(const std::string& s) {
  std::lock_guard lk(g_mu);
  if (!g_f) return;
  timeval tv;
  gettimeofday(&tv, nullptr);
  std::tm tmv{};
  localtime_r(&tv.tv_sec, &tmv);
  std::fprintf(g_f, "%02d:%02d:%02d.%03d %s\n", tmv.tm_hour, tmv.tm_min, tmv.tm_sec, static_cast<int>(tv.tv_usec / 1000),
               s.c_str());
  std::fflush(g_f);
}

}  // namespace ds
