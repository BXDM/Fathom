// writeCsv 实现：利用前序顺序维护路径栈，避免每行回溯父链。
#pragma once
#include <cstdio>
#include <ctime>
#include <string>
#include <vector>

namespace ds {

inline void csvField(std::string& o, std::string_view s) {
  bool quote = s.find_first_of(",\"\r\n") != std::string_view::npos;
  if (!quote) { o.append(s); return; }
  o += '"';
  for (char c : s) {
    if (c == '"') o += '"';
    o += c;
  }
  o += '"';
}

template <class Sink>
void writeCsv(const Tree& t, uint32_t root, bool dirsOnly, Sink&& sink) {
  std::string buf = "\xEF\xBB\xBF";
  buf += dirsOnly ? "路径,逻辑大小,实际占用,文件数,目录数,修改时间\r\n"
                  : "路径,扩展名,逻辑大小,实际占用,修改时间\r\n";
  struct Frame { uint32_t node; size_t len; };
  std::vector<Frame> st;
  std::string path = t.fullPath(root);
  st.push_back({root, path.size()});
  char num[64];
  for (uint32_t p = t.pre(root); p < t.end(root); p++) {
    uint32_t v = t.atPre(p);
    if (v != root) {
      while (st.size() > 1 && st.back().node != t.parent(v)) st.pop_back();
      path.resize(st.back().len);
      if (!path.empty() && path.back() != kSep) path += kSep;
      path.append(t.name(v));
      if (t.isDir(v)) st.push_back({v, path.size()});
    }
    if (t.isDir(v) != dirsOnly) continue;
    csvField(buf, path);
    if (!dirsOnly) {
      buf += ',';
      buf += t.extName(t.ext(v));
    }
    int64_t ms = filetimeToUnixMs(t.mtime(v));
    if (dirsOnly)
      std::snprintf(num, sizeof num, ",%llu,%llu,%u,%u,", (unsigned long long)t.bytes(v),
                    (unsigned long long)t.alloc(v), t.fileCount(v), t.dirCount(v));
    else
      std::snprintf(num, sizeof num, ",%llu,%llu,", (unsigned long long)t.bytes(v),
                    (unsigned long long)t.alloc(v));
    buf += num;
    if (ms > 0) {
      time_t secs = static_cast<time_t>(ms / 1000);
      std::tm tmv{};
#ifdef _WIN32
      localtime_s(&tmv, &secs);
#else
      localtime_r(&secs, &tmv);
#endif
      std::strftime(num, sizeof num, "%Y-%m-%d %H:%M:%S", &tmv);
      buf += num;
    }
    buf += "\r\n";
    if (buf.size() > (1 << 20)) {
      if (!sink(buf)) return;
      buf.clear();
    }
  }
  if (!buf.empty()) sink(buf);
}

}  // namespace ds
