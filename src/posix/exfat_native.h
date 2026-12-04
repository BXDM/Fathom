// 原生 exFAT 扫描（实验）：只读打开块设备（或镜像文件），直接解析引导扇区、FAT 与目录项，
// 绕开内核 exFAT 驱动的目录遍历（逐格 sb_bread + 整卷 s_lock，老目录里大量已删除项时每目录可达数十毫秒）。
// 任何一步不确定都返回 false 并给出原因，调用方回退到 POSIX 扫描。
#pragma once
#include <atomic>
#include <cstdint>
#include <string>

#include "../scan/scanner.h"

namespace ds {

struct ExfatStats {
  uint64_t bytesRead = 0;   // 实际 pread 的字节数（含 FAT）
  uint64_t reads = 0;       // pread 次数
  uint64_t dirs = 0;        // 解析的目录数
  uint64_t deleted = 0;     // 跳过的已删除目录项
  uint64_t badSets = 0;     // 损坏 / 不完整的目录项集合
  uint32_t clusterSize = 0;
  std::string device;
};

struct ExfatOptions {
  std::string device;       // 为空时按挂载表找 root 所在的块设备；也可直接给镜像文件
  std::string mountDir;     // device 非空时必须给出：该卷挂载在哪（用于计算 root 在卷内的路径）
  // 冷缓存下瓶颈是 U 盘 / 移动硬盘的 4 KB 随机读能力（PSSD 约 1.9 万次/秒）：
  // 多数目录一页就装得下，先读 4 KB（读盘量 1.4 GB → 0.22 GB）；线程多一些让队列一直是满的（32 → 128：2.6 s → 2.1 s）
  unsigned threads = 128;
  uint32_t firstRead = 4 << 10;  // 每个目录第一次读多少字节（之后翻倍，最大 1 MB）
  bool checkRoot = true;    // 扫描后核对 root 一级目录与内核 readdir 是否一致
};

// 成功返回 true 并填好 out（engine = "exFAT/原生"）；失败返回 false，why 说明原因
bool scanExfatNative(const std::string& root, const ExfatOptions& opt, std::atomic<bool>& cancel,
                     const ProgressFn& progress, ScanBatch& out, ExfatStats& st, std::string& why);

}  // namespace ds
