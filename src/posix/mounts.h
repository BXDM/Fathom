// /proc/self/mountinfo 解析：卷列表、按路径找所在挂载（shell.cpp 与原生 exFAT 扫描共用）
#pragma once
#include <cstdio>
#include <string>
#include <vector>

namespace ds {

struct Mount {
  std::string dir, fs, dev;
};

inline std::string unescape(const std::string& s) {  // mountinfo 把空格等写成 \040
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\\' && i + 3 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '3') {
      o += static_cast<char>((s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0'));
      i += 3;
    } else {
      o += s[i];
    }
  }
  return o;
}

inline std::vector<Mount> mounts() {
  std::vector<Mount> out;
  FILE* f = std::fopen("/proc/self/mountinfo", "r");
  if (!f) return out;
  char line[4096];
  while (std::fgets(line, sizeof line, f)) {
    // id parent major:minor root mountpoint options [optional...] - fstype source superopts
    std::vector<std::string> tok;
    for (char* p = line; *p;) {
      while (*p == ' ' || *p == '\n') p++;
      if (!*p) break;
      char* b = p;
      while (*p && *p != ' ' && *p != '\n') p++;
      tok.emplace_back(b, p - b);
    }
    size_t dash = 0;
    for (size_t i = 6; i < tok.size(); i++)
      if (tok[i] == "-") { dash = i; break; }
    if (tok.size() < 5 || !dash || dash + 2 >= tok.size()) continue;
    out.push_back({unescape(tok[4]), tok[dash + 1], unescape(tok[dash + 2])});
  }
  std::fclose(f);
  return out;
}

inline const Mount* mountOf(const std::vector<Mount>& ms, const std::string& path) {
  const Mount* best = nullptr;
  for (auto& m : ms) {
    bool under = path == m.dir || m.dir == "/" ||
                 (path.rfind(m.dir, 0) == 0 && path.size() > m.dir.size() && path[m.dir.size()] == '/');
    if (under && (!best || m.dir.size() >= best->dir.size())) best = &m;
  }
  return best;
}


}  // namespace ds
