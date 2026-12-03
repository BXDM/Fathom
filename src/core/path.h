// 路径分隔符：Windows 用反斜杠，Linux 用斜杠。扫描器、树、CSV、规则匹配共用。
#pragma once

namespace ds {
#ifdef _WIN32
inline constexpr char kSep = '\\';
#else
inline constexpr char kSep = '/';
#endif
}  // namespace ds
