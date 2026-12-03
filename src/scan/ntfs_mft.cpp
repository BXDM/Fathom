// NtfsScanner：直接读取 $MFT，多线程解析 FILE 记录，再重建父子关系。
// 需要管理员权限（打开 \\.\C: 卷句柄）。
#include <windows.h>
#include <winioctl.h>

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "../win/util.h"
#include "ntfs_parse.h"
#include "scanner.h"

namespace ds {

namespace {

using namespace ntfs;

struct AlignedBuf {
  uint8_t* p = nullptr;
  size_t cap = 0;
  explicit AlignedBuf(size_t n) : p(static_cast<uint8_t*>(VirtualAlloc(nullptr, n, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE))), cap(n) {
    if (!p) throw ScanError("内存不足");
  }
  ~AlignedBuf() { if (p) VirtualFree(p, 0, MEM_RELEASE); }
  AlignedBuf(const AlignedBuf&) = delete;
  AlignedBuf& operator=(const AlignedBuf&) = delete;
};

struct Volume {
  HANDLE h = INVALID_HANDLE_VALUE;
  uint32_t cluster = 4096, sector = 512, recSize = 1024;
  uint64_t mftValid = 0;
  int64_t mftStartLcn = 0;
  std::vector<Extent> mft;  // $MFT 的簇映射（按 VCN 顺序）
  ~Volume() { if (h != INVALID_HANDLE_VALUE) CloseHandle(h); }

  bool readDisk(uint64_t off, void* buf, uint32_t len) const {
    OVERLAPPED ov{};
    ov.Offset = static_cast<DWORD>(off);
    ov.OffsetHigh = static_cast<DWORD>(off >> 32);
    DWORD got = 0;
    return ReadFile(h, buf, len, &got, &ov) && got == len;
  }

  // 读取 $MFT 中 [byteOff, byteOff+len) 的内容（可跨多个 extent）；len、byteOff 需按扇区对齐
  bool readMft(uint64_t byteOff, uint8_t* buf, uint64_t len) const {
    uint64_t vcnByte = 0;
    for (const auto& e : mft) {
      uint64_t eBytes = e.len * cluster;
      if (byteOff < vcnByte + eBytes && len) {
        uint64_t inOff = byteOff - vcnByte;
        uint64_t n = std::min<uint64_t>(eBytes - inOff, len);
        if (e.lcn < 0) std::memset(buf, 0, n);
        else if (!readDisk(static_cast<uint64_t>(e.lcn) * cluster + inOff, buf, static_cast<uint32_t>(n))) return false;
        buf += n;
        byteOff += n;
        len -= n;
      }
      vcnByte += eBytes;
      if (!len) return true;
    }
    return len == 0;
  }
};

struct FileInfo {
  uint64_t size = 0, alloc = 0;
  int64_t mtime = 0;
  uint32_t attrs = 0;
  uint16_t seq = 0;
  uint8_t st = 0;  // 1 在用的基记录, 2 目录, 4 压缩, 8 稀疏
};

struct NameEnt {
  uint32_t rec, parentRec;
  uint32_t off;
  uint16_t parentSeq;
  uint16_t len;
  uint8_t ns;
  uint8_t worker;
};

struct ExtContrib {
  uint32_t base;
  uint8_t kind;  // 1 = 未命名 $DATA 首片段, 2 = 追加占用
  uint8_t fl;
  uint64_t size, alloc;
};

struct WorkerOut {
  std::vector<NameEnt> names;
  std::string pool;
  std::vector<ExtContrib> ext;
};

struct Chunk {
  uint32_t firstRec, count;
  std::unique_ptr<AlignedBuf> buf;
};

void loadMftExtents(Volume& v) {
  uint32_t rlen = (v.recSize + v.sector - 1) / v.sector * v.sector;
  rlen = std::max(rlen, v.sector);
  AlignedBuf rec0(std::max<uint32_t>(rlen, v.cluster));
  if (!v.readDisk(static_cast<uint64_t>(v.mftStartLcn) * v.cluster, rec0.p, rlen) ||
      !applyFixup(rec0.p, v.recSize, v.sector))
    throw ScanError("无法读取 $MFT 记录 0");
  std::vector<std::pair<uint64_t, std::vector<Extent>>> pieces;
  {
    std::vector<Extent> ex;
    int64_t low = findRunlist(rec0.p, v.recSize, 0x80, ex);
    if (low != 0 || ex.empty()) throw ScanError("$MFT 的 $DATA 运行列表无效");
    pieces.push_back({0, std::move(ex)});
  }
  v.mft = pieces[0].second;

  // 碎片很多时 $MFT 自身带 $ATTRIBUTE_LIST，其余 $DATA 片段在扩展记录里
  uint32_t alen = 0;
  bool nonRes = false;
  const uint8_t* al = residentValue(rec0.p, v.recSize, 0x20, &alen, &nonRes);
  std::vector<uint8_t> alData;
  if (al) alData.assign(al, al + alen);
  else if (nonRes) {
    std::vector<Extent> ex;
    findRunlist(rec0.p, v.recSize, 0x20, ex);
    for (auto& e : ex) {
      if (e.lcn < 0) continue;
      AlignedBuf b(e.len * v.cluster);
      if (v.readDisk(static_cast<uint64_t>(e.lcn) * v.cluster, b.p, static_cast<uint32_t>(e.len * v.cluster)))
        alData.insert(alData.end(), b.p, b.p + e.len * v.cluster);
    }
  }
  if (alData.empty()) return;
  std::vector<AttrListEntry> ents;
  parseAttrList(alData.data(), alData.size(), ents);
  AlignedBuf rb(std::max<uint32_t>(rlen, v.cluster));
  for (auto& e : ents) {
    if (e.type != 0x80 || e.segRef == 0) continue;
    uint64_t off = e.segRef * v.recSize;
    uint64_t aligned = off / v.sector * v.sector;
    uint32_t delta = static_cast<uint32_t>(off - aligned);
    if (!v.readMft(aligned, rb.p, (delta + v.recSize + v.sector - 1) / v.sector * v.sector)) continue;
    uint8_t* r = rb.p + delta;
    if (!applyFixup(r, v.recSize, v.sector)) continue;
    std::vector<Extent> ex;
    int64_t low = findRunlist(r, v.recSize, 0x80, ex);
    if (low > 0) pieces.push_back({static_cast<uint64_t>(low), std::move(ex)});
  }
  std::sort(pieces.begin(), pieces.end(), [](auto& a, auto& b) { return a.first < b.first; });
  v.mft.clear();
  for (auto& p : pieces) v.mft.insert(v.mft.end(), p.second.begin(), p.second.end());
}

}  // namespace

ScanBatch scanNtfsMft(const std::wstring& volume, std::atomic<bool>& cancel, const ProgressFn& progress) {
  std::wstring letter = volume.substr(0, 2);  // "C:"
  Volume v;
  std::wstring dev = L"\\\\.\\" + letter;
  v.h = CreateFileW(dev.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, 0, nullptr);
  if (v.h == INVALID_HANDLE_VALUE) {
    DWORD e = GetLastError();
    throw ScanError(e == ERROR_ACCESS_DENIED ? "读取 MFT 需要管理员权限" : "无法打开卷 " + toUtf8(letter));
  }
  NTFS_VOLUME_DATA_BUFFER vd{};
  DWORD got = 0;
  if (!DeviceIoControl(v.h, FSCTL_GET_NTFS_VOLUME_DATA, nullptr, 0, &vd, sizeof vd, &got, nullptr))
    throw ScanError("不是 NTFS 卷");
  v.cluster = vd.BytesPerCluster;
  v.sector = vd.BytesPerSector;
  v.recSize = vd.BytesPerFileRecordSegment;
  v.mftValid = static_cast<uint64_t>(vd.MftValidDataLength.QuadPart);
  v.mftStartLcn = vd.MftStartLcn.QuadPart;
  if (v.recSize < v.sector || v.recSize % v.sector) throw ScanError("不支持的 MFT 记录大小");
  loadMftExtents(v);

  const uint32_t totalRecs = static_cast<uint32_t>(v.mftValid / v.recSize);
  std::vector<FileInfo> info(totalRecs);

  // 读取线程（当前线程）+ 解析线程池；有界队列控制内存
  const unsigned nw = std::clamp(std::thread::hardware_concurrency(), 2u, 16u);
  const uint32_t recsPerChunk = std::max<uint32_t>(1, (8u << 20) / v.recSize);
  std::mutex mu;
  std::condition_variable cvWork, cvFree;
  std::deque<Chunk> work;
  std::vector<std::unique_ptr<AlignedBuf>> freeBufs;
  for (unsigned k = 0; k < nw * 2; k++) freeBufs.push_back(std::make_unique<AlignedBuf>(recsPerChunk * size_t(v.recSize)));
  bool readDone = false;
  std::atomic<uint64_t> parsed{0}, bytesRead{0};
  std::vector<WorkerOut> outs(nw);

  auto worker = [&](unsigned wid) {
    WorkerOut& out = outs[wid];
    Parsed pr;
    for (;;) {
      Chunk c;
      {
        std::unique_lock lk(mu);
        cvWork.wait(lk, [&] { return readDone || !work.empty(); });
        if (work.empty()) return;
        c = std::move(work.front());
        work.pop_front();
      }
      for (uint32_t k = 0; k < c.count; k++) {
        uint32_t recNo = c.firstRec + k;
        uint8_t* r = c.buf->p + size_t(k) * v.recSize;
        if (!applyFixup(r, v.recSize, v.sector)) continue;
        if (!parseRecord(r, v.recSize, pr) || !pr.inUse) continue;
        uint32_t base = pr.baseRef ? static_cast<uint32_t>(pr.baseRef) : recNo;
        if (base >= totalRecs) continue;
        uint8_t fl = (pr.dataCompressed ? 4 : 0) | (pr.dataSparse ? 8 : 0);
        if (!pr.baseRef) {
          FileInfo& fi = info[recNo];
          fi.st = 1 | (pr.isDir ? 2 : 0) | fl;
          fi.seq = pr.seq;
          fi.mtime = pr.mtime;
          fi.attrs = pr.attrs;
          fi.size = pr.hasData ? pr.dataSize : 0;
          fi.alloc = (pr.dataClusters + pr.extraClusters) * v.cluster;
        } else {
          if (pr.hasData) out.ext.push_back({base, 1, fl, pr.dataSize, 0});
          if (pr.dataClusters + pr.extraClusters)
            out.ext.push_back({base, 2, 0, 0, (pr.dataClusters + pr.extraClusters) * v.cluster});
        }
        for (const auto& nm : pr.names) {
          NameEnt ne{};
          ne.rec = base;
          ne.parentRec = static_cast<uint32_t>(nm.parentRef & 0xFFFFFFFFFFFFull);
          ne.parentSeq = static_cast<uint16_t>(nm.parentRef >> 48);
          ne.ns = nm.ns;
          ne.worker = static_cast<uint8_t>(wid);
          ne.off = static_cast<uint32_t>(out.pool.size());
          // 名字指针可能未对齐：拷贝到对齐缓冲
          wchar_t wbuf[256];
          std::memcpy(wbuf, nm.name, nm.len * 2u);
          ne.len = static_cast<uint16_t>(appendUtf8(out.pool, wbuf, nm.len));
          out.names.push_back(ne);
        }
      }
      parsed.fetch_add(c.count, std::memory_order_relaxed);
      {
        std::lock_guard lk(mu);
        freeBufs.push_back(std::move(c.buf));
      }
      cvFree.notify_one();
    }
  };

  std::vector<std::thread> threads;
  for (unsigned k = 0; k < nw; k++) threads.emplace_back(worker, k);

  auto lastReport = std::chrono::steady_clock::now();
  auto report = [&](bool force) {
    auto now = std::chrono::steady_clock::now();
    if (!progress || (!force && now - lastReport < std::chrono::milliseconds(100))) return;
    lastReport = now;
    ScanProgress p;
    p.items = parsed.load();
    p.total = totalRecs;
    p.bytes = bytesRead.load();
    p.phase = "scan";
    progress(p);
  };

  bool ioError = false;
  for (uint32_t r = 0; r < totalRecs && !cancel; r += recsPerChunk) {
    uint32_t cnt = std::min(recsPerChunk, totalRecs - r);
    std::unique_ptr<AlignedBuf> buf;
    {
      std::unique_lock lk(mu);
      while (freeBufs.empty()) {
        cvFree.wait_for(lk, std::chrono::milliseconds(100));
        lk.unlock();
        report(false);
        lk.lock();
      }
      buf = std::move(freeBufs.back());
      freeBufs.pop_back();
    }
    if (!v.readMft(uint64_t(r) * v.recSize, buf->p, uint64_t(cnt) * v.recSize)) {
      ioError = true;
      std::lock_guard lk(mu);
      freeBufs.push_back(std::move(buf));
      break;
    }
    bytesRead.fetch_add(uint64_t(cnt) * v.recSize, std::memory_order_relaxed);
    {
      std::lock_guard lk(mu);
      work.push_back({r, cnt, std::move(buf)});
    }
    cvWork.notify_one();
    report(false);
  }
  {
    std::lock_guard lk(mu);
    readDone = true;
  }
  cvWork.notify_all();
  while (true) {
    bool busy;
    {
      std::lock_guard lk(mu);
      busy = !work.empty() || freeBufs.size() < nw * 2;
    }
    if (!busy) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    report(false);
  }
  for (auto& t : threads) t.join();
  if (cancel) throw ScanError("扫描已取消");
  if (ioError) throw ScanError("读取 $MFT 失败");
  report(true);
  if (progress) {
    ScanProgress p;
    p.items = parsed.load();
    p.total = totalRecs;
    p.bytes = bytesRead.load();
    p.phase = "build";
    progress(p);
  }

  // 扩展记录的属性合并回基记录
  for (auto& o : outs)
    for (auto& e : o.ext) {
      FileInfo& fi = info[e.base];
      if (e.kind == 1) {
        fi.size = e.size;
        fi.alloc += e.alloc;
        fi.st |= e.fl;
      } else {
        fi.alloc += e.alloc;
      }
    }

  // 名字按记录号分组（计数排序）
  std::vector<uint32_t> nameStart(totalRecs + 1, 0);
  size_t nameTotal = 0;
  for (auto& o : outs) {
    for (auto& ne : o.names) nameStart[ne.rec + 1]++;
    nameTotal += o.names.size();
  }
  for (uint32_t r = 0; r < totalRecs; r++) nameStart[r + 1] += nameStart[r];
  std::vector<NameEnt> names(nameTotal);
  {
    std::vector<uint32_t> fill(nameStart.begin(), nameStart.end() - 1);
    for (auto& o : outs)
      for (auto& ne : o.names) names[fill[ne.rec]++] = ne;
  }
  auto nameStr = [&](const NameEnt& ne) -> std::string_view {
    return {outs[ne.worker].pool.data() + ne.off, ne.len};
  };

  ScanBatch batch;
  batch.engine = "NTFS/MFT";
  batch.rootPath = toUtf8(letter) + "\\";
  batch.recs.reserve(totalRecs);
  constexpr uint32_t kRootRec = 5;
  constexpr uint32_t kNone = 0xFFFFFFFFu;
  if (totalRecs <= kRootRec || !(info[kRootRec].st & 1)) throw ScanError("MFT 根目录记录无效");

  std::vector<uint32_t> recIdx(totalRecs, kNone);
  struct Dup { uint32_t rec, parentRec; uint16_t parentSeq; std::string_view name; };
  std::vector<Dup> dups;
  struct Link { uint32_t parentRec; uint16_t parentSeq; std::string_view name; };
  std::vector<Link> links;

  // 根放在下标 0
  {
    const FileInfo& fi = info[kRootRec];
    batch.root = batch.add(kRootRec, batch.rootPath.data(), batch.rootPath.size(), kDir, fi.attrs, 0, fi.alloc, fi.mtime);
    recIdx[kRootRec] = batch.root;
  }
  for (uint32_t r = 0; r < totalRecs; r++) {
    const FileInfo& fi = info[r];
    if (!(fi.st & 1) || r == kRootRec) continue;
    uint32_t a = nameStart[r], b = nameStart[r + 1];
    if (a == b) continue;
    bool hasLong = false;
    for (uint32_t k = a; k < b; k++)
      if (names[k].ns != 2) hasLong = true;
    links.clear();
    for (uint32_t k = a; k < b; k++) {
      const auto& ne = names[k];
      if (hasLong && ne.ns == 2) continue;
      auto nm = nameStr(ne);
      bool dup = false;
      for (auto& l : links)
        if (l.parentRec == ne.parentRec && l.name == nm) dup = true;
      if (!dup) links.push_back({ne.parentRec, ne.parentSeq, nm});
    }
    bool dir = fi.st & 2;
    uint8_t fl = (dir ? kDir : 0) | ((fi.attrs & FILE_ATTRIBUTE_REPARSE_POINT) ? kReparse : 0) |
                 ((fi.st & 4) || (fi.attrs & FILE_ATTRIBUTE_COMPRESSED) ? kCompressed : 0) |
                 ((fi.st & 8) || (fi.attrs & FILE_ATTRIBUTE_SPARSE_FILE) ? kSparse : 0) | (r < 16 ? kMeta : 0);
    uint32_t attrs = fi.attrs | (dir ? FILE_ATTRIBUTE_DIRECTORY : 0);
    // 暂存父记录号，稍后统一映射
    uint32_t idx = batch.add(links[0].parentRec, links[0].name.data(), links[0].name.size(), fl, attrs,
                             dir ? 0 : fi.size, fi.alloc, fi.mtime);
    recIdx[r] = idx;
    // 其余链接（硬链接）稍后追加；主链接的父序列号也借 dups 传递（最高位标记）
    for (size_t k = 1; k < links.size(); k++) dups.push_back({r, links[k].parentRec, links[k].parentSeq, links[k].name});
    if (links[0].parentSeq) dups.push_back({r | 0x80000000u, links[0].parentRec, links[0].parentSeq, {}});
  }

  auto validParent = [&](uint32_t pr, uint16_t pseq) -> uint32_t {
    if (pr >= totalRecs || recIdx[pr] == kNone || !(info[pr].st & 2)) return batch.root;
    if (pseq && info[pr].seq && pseq != info[pr].seq) return batch.root;
    return recIdx[pr];
  };
  // 主链接的父节点：先按记录号映射，序列号校验在下面用 dups 中的标记补上
  const uint32_t primaryCount = static_cast<uint32_t>(batch.recs.size());
  for (uint32_t i = 0; i < primaryCount; i++) {
    if (i == batch.root) { batch.recs[i].parent = i; continue; }
    batch.recs[i].parent = validParent(batch.recs[i].parent, 0);
  }
  for (auto& d : dups) {
    if (d.rec & 0x80000000u) {
      uint32_t r = d.rec & 0x7FFFFFFFu;
      batch.recs[recIdx[r]].parent = validParent(d.parentRec, d.parentSeq);
      continue;
    }
    const ScanRecord src = batch.recs[recIdx[d.rec]];
    uint32_t idx = batch.add(validParent(d.parentRec, d.parentSeq), d.name.data(), d.name.size(),
                             static_cast<uint8_t>(src.flags | kLinkDup), src.attrs, src.size, src.alloc, src.mtime);
    (void)idx;
  }
  return batch;
}

}  // namespace ds
