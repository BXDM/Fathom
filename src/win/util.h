#pragma once
#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>

namespace ds {

inline std::string toUtf8(std::wstring_view w) {
  if (w.empty()) return {};
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  std::string s(n, '\0');
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), s.data(), n, nullptr, nullptr);
  return s;
}

// 追加到已有缓冲，避免临时分配
inline size_t appendUtf8(std::string& out, const wchar_t* w, size_t len) {
  if (!len) return 0;
  size_t old = out.size();
  out.resize(old + len * 3);
  int n = WideCharToMultiByte(CP_UTF8, 0, w, (int)len, out.data() + old, (int)(len * 3), nullptr, nullptr);
  out.resize(old + n);
  return n;
}

inline std::wstring toWide(std::string_view s) {
  if (s.empty()) return {};
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  std::wstring w(n, L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), n);
  return w;
}

inline int64_t ftToInt(FILETIME f) {
  return static_cast<int64_t>((static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime);
}

}  // namespace ds

namespace ds {

inline FILE* openFile(const std::wstring& path, const char* mode) {
  return _wfopen(path.c_str(), toWide(mode).c_str());
}
inline bool replaceFile(const std::wstring& from, const std::wstring& to) {
  return MoveFileExW(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING);
}

}  // namespace ds
