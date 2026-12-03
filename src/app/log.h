#pragma once
#include <string>

namespace ds {
// 日志写入 %LOCALAPPDATA%\Fathom\log.txt（启动时截断到最近一次运行）
void logInit();
void logLine(const std::string& s);
std::wstring appDataDir();
}  // namespace ds
