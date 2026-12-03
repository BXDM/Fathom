// Linux 版 util：接口与 win/util.h 相同（宽字符串在 Linux 上是 UTF-32），另加文件读写小工具。
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace ds {

inline size_t appendUtf8(std::string& out, const wchar_t* w, size_t len) {
  size_t old = out.size();
  for (size_t i = 0; i < len; i++) {
    uint32_t c = static_cast<uint32_t>(w[i]);
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0x800) {
      out += static_cast<char>(0xC0 | (c >> 6));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += static_cast<char>(0xE0 | (c >> 12));
      out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | (c >> 18));
      out += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
      out += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
  return out.size() - old;
}

inline std::string toUtf8(std::wstring_view w) {
  std::string s;
  appendUtf8(s, w.data(), w.size());
  return s;
}

// 非法字节按 Latin-1 原样保留（Linux 文件名不保证是 UTF-8）
inline std::wstring toWide(std::string_view s) {
  std::wstring w;
  w.reserve(s.size());
  for (size_t i = 0; i < s.size();) {
    unsigned char c = s[i];
    int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
    if (n < 0 || i + n >= s.size()) {
      w += static_cast<wchar_t>(c);
      i++;
      continue;
    }
    uint32_t cp = n == 0 ? c : n == 1 ? (c & 0x1F) : n == 2 ? (c & 0x0F) : (c & 0x07);
    bool ok = true;
    for (int k = 1; k <= n; k++) {
      unsigned char d = s[i + k];
      if ((d & 0xC0) != 0x80) { ok = false; break; }
      cp = (cp << 6) | (d & 0x3F);
    }
    if (!ok) {
      w += static_cast<wchar_t>(c);
      i++;
      continue;
    }
    w += static_cast<wchar_t>(cp);
    i += n + 1;
  }
  return w;
}

inline FILE* openFile(const std::wstring& path, const char* mode) { return std::fopen(toUtf8(path).c_str(), mode); }
inline bool replaceFile(const std::wstring& from, const std::wstring& to) {
  return std::rename(toUtf8(from).c_str(), toUtf8(to).c_str()) == 0;
}

}  // namespace ds
