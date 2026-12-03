#pragma once
#include <atomic>
#include <string>

#include "../scan/scanner.h"

namespace ds {

struct ElevationDenied : ScanError {
  ElevationDenied() : ScanError("用户取消了管理员授权") {}
};

bool isElevated();

// 以 runas 启动 "Fathom.exe --scan-worker <C:> <pipe>"，经命名管道接收 MFT 扫描结果。
ScanBatch runElevatedMftScan(const std::wstring& volume, std::atomic<bool>& cancel, const ProgressFn& progress);

// worker 进程入口
int scanWorkerMain(const std::wstring& volume, const std::wstring& pipe);

}  // namespace ds
