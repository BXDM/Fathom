// Linux：没有 MFT 扫描与 UAC 提权，只保留 isElevated 供状态显示。
#include "../app/elevate.h"

#include <unistd.h>

namespace ds {

bool isElevated() { return geteuid() == 0; }

ScanBatch runElevatedMftScan(const std::wstring&, std::atomic<bool>&, const ProgressFn&) {
  throw ScanError("Linux 不支持 MFT 扫描");
}

int scanWorkerMain(const std::wstring&, const std::wstring&) { return 1; }

}  // namespace ds
