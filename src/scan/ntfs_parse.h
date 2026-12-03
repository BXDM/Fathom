// NTFS FILE 记录解析：与平台无关，便于单测。
#pragma once
#include <cstdint>
#include <cstring>
#include <vector>

namespace ds::ntfs {

struct Extent {
  int64_t lcn;     // -1 = 稀疏（无物理簇）
  uint64_t len;    // 簇数
};

struct NameAttr {
  uint64_t parentRef;      // 低 48 位记录号，高 16 位序列号
  uint8_t ns;              // 0 POSIX, 1 Win32, 2 DOS, 3 Win32&DOS
  uint8_t len;             // UTF-16 字符数
  const uint16_t* name;    // 指向记录缓冲（未对齐也安全读取需 memcpy）
};

struct Parsed {
  bool inUse = false;
  bool isDir = false;
  uint16_t seq = 0;
  uint64_t baseRef = 0;    // 非 0 表示扩展记录
  bool hasSI = false;
  uint32_t attrs = 0;
  int64_t mtime = 0;
  // 未命名 $DATA：大小来自首片段或常驻值；占用按物理簇数（本记录内所有片段）
  bool hasData = false;
  uint64_t dataSize = 0;
  uint64_t dataClusters = 0;
  bool dataCompressed = false, dataSparse = false;
  uint64_t extraClusters = 0; // 命名流 + 索引分配的物理簇数
  std::vector<NameAttr> names;
  // 可选：收集 $DATA 运行列表（只用于 $MFT 自身）
  bool hasAttrList = false;
};

inline uint16_t rd16(const uint8_t* p) { uint16_t v; std::memcpy(&v, p, 2); return v; }
inline uint32_t rd32(const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return v; }
inline uint64_t rd64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return v; }

// 应用 update sequence fixup；失败（损坏/撕裂写）返回 false
bool applyFixup(uint8_t* rec, uint32_t recSize, uint32_t sectorSize);

// 解码 runlist；返回 false 表示格式错误
bool decodeRunlist(const uint8_t* p, const uint8_t* end, std::vector<Extent>& out);

// 解析（已 fixup 的）记录。
bool parseRecord(const uint8_t* rec, uint32_t recSize, Parsed& out);

// 在记录中找属性 type（unnamed=true 时只要无名属性）的非常驻 runlist，追加到 out；返回 lowestVcn，找不到返回 -1
int64_t findRunlist(const uint8_t* rec, uint32_t recSize, uint32_t type, std::vector<Extent>& out);

// 属性列表项
struct AttrListEntry {
  uint32_t type;
  uint64_t lowestVcn;
  uint64_t segRef;
};
void parseAttrList(const uint8_t* p, size_t len, std::vector<AttrListEntry>& out);
// 读取记录中的常驻属性值；返回 nullptr 表示不存在或非常驻
const uint8_t* residentValue(const uint8_t* rec, uint32_t recSize, uint32_t type, uint32_t* len, bool* nonResident);

}  // namespace ds::ntfs
