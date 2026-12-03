#include "ntfs_parse.h"

namespace ds::ntfs {

namespace {
constexpr uint32_t kSI = 0x10, kAttrList = 0x20, kFileName = 0x30, kData = 0x80, kIndexAlloc = 0xA0;
constexpr uint32_t kEnd = 0xFFFFFFFFu;

// 遍历属性；cb(type, attrPtr, attrLen) 返回 false 停止
template <class F>
bool forEachAttr(const uint8_t* rec, uint32_t recSize, F&& cb) {
  uint32_t used = rd32(rec + 24);
  if (used > recSize) used = recSize;
  uint32_t off = rd16(rec + 20);
  while (off + 16 <= used) {
    const uint8_t* a = rec + off;
    uint32_t type = rd32(a);
    if (type == kEnd) break;
    uint32_t len = rd32(a + 4);
    if (len < 16 || off + len > used) return false;
    if (!cb(type, a, len)) break;
    off += len;
  }
  return true;
}
}  // namespace

bool applyFixup(uint8_t* rec, uint32_t recSize, uint32_t sectorSize) {
  if (std::memcmp(rec, "FILE", 4) != 0) return false;
  uint16_t usaOff = rd16(rec + 4), usaCount = rd16(rec + 6);
  if (sectorSize == 0 || usaCount == 0) return false;
  if (static_cast<uint32_t>(usaCount - 1) * sectorSize > recSize) return false;
  if (usaOff + usaCount * 2u > recSize) return false;
  uint16_t usn = rd16(rec + usaOff);
  for (uint32_t i = 1; i < usaCount; i++) {
    uint8_t* tail = rec + i * sectorSize - 2;
    if (rd16(tail) != usn) return false;
    std::memcpy(tail, rec + usaOff + i * 2, 2);
  }
  return true;
}

bool decodeRunlist(const uint8_t* p, const uint8_t* end, std::vector<Extent>& out) {
  int64_t lcn = 0;
  while (p < end && *p) {
    uint8_t h = *p++;
    unsigned lenBytes = h & 0x0F, offBytes = h >> 4;
    if (lenBytes == 0 || lenBytes > 8 || offBytes > 8 || p + lenBytes + offBytes > end) return false;
    uint64_t len = 0;
    for (unsigned i = 0; i < lenBytes; i++) len |= static_cast<uint64_t>(p[i]) << (8 * i);
    p += lenBytes;
    if (offBytes == 0) {
      out.push_back({-1, len});  // 稀疏
      continue;
    }
    int64_t delta = 0;
    for (unsigned i = 0; i < offBytes; i++) delta |= static_cast<int64_t>(p[i]) << (8 * i);
    if (p[offBytes - 1] & 0x80)  // 符号扩展
      for (unsigned i = offBytes; i < 8; i++) delta |= static_cast<int64_t>(0xFF) << (8 * i);
    p += offBytes;
    lcn += delta;
    out.push_back({lcn, len});
  }
  return true;
}

bool parseRecord(const uint8_t* rec, uint32_t recSize, Parsed& o) {
  auto keep = std::move(o.names);  // 复用容量，避免每条记录重新分配
  keep.clear();
  o = Parsed{};
  o.names = std::move(keep);
  uint16_t flags = rd16(rec + 22);
  o.inUse = flags & 1;
  if (!o.inUse) return true;
  o.isDir = flags & 2;
  o.seq = rd16(rec + 16);
  o.baseRef = rd64(rec + 32) & 0x0000FFFFFFFFFFFFull;
  return forEachAttr(rec, recSize, [&](uint32_t type, const uint8_t* a, uint32_t len) {
    bool nonRes = a[8];
    uint8_t nameLen = a[9];
    if (!nonRes) {
      uint32_t vlen = rd32(a + 16);
      uint16_t voff = rd16(a + 20);
      if (voff + vlen > len) return true;
      const uint8_t* v = a + voff;
      switch (type) {
        case kSI:
          if (vlen >= 36) {
            o.hasSI = true;
            o.mtime = static_cast<int64_t>(rd64(v + 8));
            o.attrs = rd32(v + 32);
          }
          break;
        case kFileName:
          if (vlen >= 66) {
            uint8_t nl = v[64];
            if (66u + nl * 2u <= vlen)
              o.names.push_back({rd64(v), v[65], nl, reinterpret_cast<const uint16_t*>(v + 66)});
          }
          break;
        case kData:
          if (nameLen == 0) {
            o.hasData = true;
            o.dataSize = vlen;
            // 常驻在 MFT 记录内：不占额外簇
          }
          break;
        case kAttrList:
          o.hasAttrList = true;
          break;
      }
    } else {
      if (len < 64) return true;
      uint64_t lowVcn = rd64(a + 16);
      if (type == kAttrList) o.hasAttrList = true;
      if (type != kData && type != kIndexAlloc) return true;
      // 实际占用 = runlist 中真正分配了物理簇（LCN 存在）的簇数。
      // 比属性头里的 allocated/compressed size 可靠：稀疏、压缩、WOF、$BadClus:$Bad
      // （头里声明整个卷大小，但全部是稀疏 run）都能统一算对；后续片段（lowVcn > 0）也逐个累加。
      uint64_t clusters = 0;
      uint16_t runOff = rd16(a + 32);
      if (runOff < len) {
        thread_local std::vector<Extent> runs;
        runs.clear();
        decodeRunlist(a + runOff, a + len, runs);
        for (const auto& r : runs)
          if (r.lcn >= 0) clusters += r.len;
      }
      if (type == kData && nameLen == 0) {
        o.dataClusters += clusters;
        if (lowVcn == 0) {  // 只有首片段的大小字段有效
          uint16_t aflags = rd16(a + 12);
          o.hasData = true;
          o.dataSize = rd64(a + 48);
          o.dataCompressed = aflags & 0x0001;
          o.dataSparse = aflags & 0x8000;
        }
      } else {
        o.extraClusters += clusters;  // 命名流（ADS / WOF）与目录索引
      }
    }
    return true;
  });
}

int64_t findRunlist(const uint8_t* rec, uint32_t recSize, uint32_t type, std::vector<Extent>& out) {
  int64_t low = -1;
  forEachAttr(rec, recSize, [&](uint32_t t, const uint8_t* a, uint32_t len) {
    if (t != type || !a[8] || a[9] != 0 || len < 64) return true;
    low = static_cast<int64_t>(rd64(a + 16));
    uint16_t runOff = rd16(a + 32);
    if (runOff < len) decodeRunlist(a + runOff, a + len, out);
    return false;
  });
  return low;
}

const uint8_t* residentValue(const uint8_t* rec, uint32_t recSize, uint32_t type, uint32_t* vlen, bool* nonResident) {
  const uint8_t* res = nullptr;
  *nonResident = false;
  forEachAttr(rec, recSize, [&](uint32_t t, const uint8_t* a, uint32_t len) {
    if (t != type) return true;
    if (a[8]) { *nonResident = true; return false; }
    uint32_t l = rd32(a + 16);
    uint16_t off = rd16(a + 20);
    if (off + l <= len) { res = a + off; *vlen = l; }
    return false;
  });
  return res;
}

void parseAttrList(const uint8_t* p, size_t len, std::vector<AttrListEntry>& out) {
  size_t off = 0;
  while (off + 26 <= len) {
    const uint8_t* e = p + off;
    uint16_t elen = rd16(e + 4);
    if (elen < 26 || off + elen > len) break;
    out.push_back({rd32(e), rd64(e + 8), rd64(e + 16) & 0x0000FFFFFFFFFFFFull});
    off += elen;
  }
}

}  // namespace ds::ntfs
