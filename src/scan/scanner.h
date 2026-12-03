#pragma once
#include <atomic>
#include <functional>
#include <stdexcept>
#include <string>

#include "record.h"

namespace ds {

using ProgressFn = std::function<void(const ScanProgress&)>;

struct ScanError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

// 普通权限：FindFirstFileExW 多线程遍历。root 为目录或盘符根（"C:\"）。
ScanBatch scanGeneric(const std::wstring& root, std::atomic<bool>& cancel, const ProgressFn& progress);

// 管理员权限：直接读取并解析 NTFS MFT。volume 形如 L"C:"。
ScanBatch scanNtfsMft(const std::wstring& volume, std::atomic<bool>& cancel, const ProgressFn& progress);

}  // namespace ds
