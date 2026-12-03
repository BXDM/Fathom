// 扫描器输出：扁平记录数组。parent 是同一数组中的下标，根记录的 parent 指向自己。
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ds {

enum RecFlags : uint8_t {
  kDir = 1 << 0,
  kLinkDup = 1 << 1,     // 硬链接的非首个名字：容量只在首个名字上计一次
  kReparse = 1 << 2,     // 重解析点（junction / symlink 等），不跟随
  kCompressed = 1 << 3,
  kSparse = 1 << 4,
  kMeta = 1 << 5,        // NTFS 元文件（$MFT 等）
};

#pragma pack(push, 1)
struct ScanRecord {
  uint32_t parent;
  uint32_t nameOff;   // names 池内偏移（UTF-8）
  uint16_t nameLen;
  uint8_t flags;
  uint8_t reserved;
  uint32_t attrs;     // Win32 FILE_ATTRIBUTE_*
  uint64_t size;      // 逻辑大小
  uint64_t alloc;     // 实际占用
  int64_t mtime;      // FILETIME（100ns，自 1601）
};
#pragma pack(pop)
static_assert(sizeof(ScanRecord) == 40);

struct ScanBatch {
  std::vector<ScanRecord> recs;
  std::string names;
  uint32_t root = 0;
  std::string rootPath;  // UTF-8，如 "C:\" 或 "D:\Projects"
  std::string engine;    // "NTFS/MFT" | "Generic"

  uint32_t add(uint32_t parent, const char* name, size_t len, uint8_t flags, uint32_t attrs,
               uint64_t size, uint64_t alloc, int64_t mtime) {
    ScanRecord r{};
    r.parent = parent;
    r.nameOff = static_cast<uint32_t>(names.size());
    r.nameLen = static_cast<uint16_t>(len > 0xFFFF ? 0xFFFF : len);
    names.append(name, r.nameLen);
    r.flags = flags;
    r.attrs = attrs;
    r.size = size;
    r.alloc = alloc;
    r.mtime = mtime;
    recs.push_back(r);
    return static_cast<uint32_t>(recs.size() - 1);
  }
};

struct ScanProgress {
  uint64_t items = 0;      // 已处理的记录/文件数
  uint64_t total = 0;      // 已知总量（MFT 记录数），未知为 0
  uint64_t bytes = 0;      // 已读取字节（MFT）或已累计文件大小（Generic）
  const char* phase = "";  // "scan" | "build"
};

}  // namespace ds
