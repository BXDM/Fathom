// GenericScanner：适用于任意文件系统、指定目录、无管理员权限的场景。
#include <windows.h>

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "../win/util.h"
#include "scanner.h"

namespace ds {

namespace {

std::wstring longPath(const std::wstring& p) {
  if (p.rfind(L"\\\\?\\", 0) == 0) return p;
  if (p.rfind(L"\\\\", 0) == 0) return L"\\\\?\\UNC\\" + p.substr(2);
  return L"\\\\?\\" + p;
}

struct Job {
  uint32_t index;
  std::wstring path;  // 不带结尾反斜杠（盘符根除外）
};

}  // namespace

ScanBatch scanGeneric(const std::wstring& rootIn, std::atomic<bool>& cancel, const ProgressFn& progress) {
  std::wstring root = rootIn;
  if (root.size() == 2 && root[1] == L':') root += L'\\';
  while (root.size() > 3 && (root.back() == L'\\' || root.back() == L'/')) root.pop_back();
  for (auto& c : root)
    if (c == L'/') c = L'\\';

  DWORD rootAttrs = GetFileAttributesW(longPath(root).c_str());
  if (rootAttrs == INVALID_FILE_ATTRIBUTES || !(rootAttrs & FILE_ATTRIBUTE_DIRECTORY))
    throw ScanError("目录不存在或无法访问");

  // 簇大小用于估算实际占用
  uint64_t cluster = 4096;
  {
    wchar_t vol[MAX_PATH];
    DWORD spc, bps, fc, tc;
    if (GetVolumePathNameW(root.c_str(), vol, MAX_PATH) && GetDiskFreeSpaceW(vol, &spc, &bps, &fc, &tc))
      cluster = static_cast<uint64_t>(spc) * bps;
  }

  ScanBatch batch;
  batch.engine = "Generic";
  batch.rootPath = toUtf8(root);
  batch.recs.reserve(1 << 16);
  int64_t rootMtime = 0;
  if (WIN32_FILE_ATTRIBUTE_DATA fa; GetFileAttributesExW(longPath(root).c_str(), GetFileExInfoStandard, &fa)) rootMtime = ftToInt(fa.ftLastWriteTime);
  batch.root = batch.add(0, batch.rootPath.data(), batch.rootPath.size(), kDir, rootAttrs, 0, 0, rootMtime);

  std::mutex mu;
  std::condition_variable cv;
  std::deque<Job> jobs;
  jobs.push_back({batch.root, root});
  int active = 0;
  bool done = false;
  std::atomic<uint64_t> items{1}, bytes{0};

  auto worker = [&] {
    struct Ent {
      std::wstring name;
      DWORD attrs;
      uint64_t size;
      int64_t mtime;
    };
    std::vector<Ent> ents;
    std::string utf8;
    for (;;) {
      Job job;
      {
        std::unique_lock lk(mu);
        cv.wait(lk, [&] { return done || !jobs.empty(); });
        if (done) return;
        job = std::move(jobs.front());
        jobs.pop_front();
        active++;
      }
      ents.clear();
      if (!cancel.load(std::memory_order_relaxed)) {
        std::wstring pattern = longPath(job.path);
        if (pattern.back() != L'\\') pattern += L'\\';
        pattern += L'*';
        WIN32_FIND_DATAW fd;
        HANDLE h = FindFirstFileExW(pattern.c_str(), FindExInfoBasic, &fd, FindExSearchNameMatch, nullptr,
                                    FIND_FIRST_EX_LARGE_FETCH);
        if (h != INVALID_HANDLE_VALUE) {
          do {
            const wchar_t* n = fd.cFileName;
            if (n[0] == L'.' && (n[1] == 0 || (n[1] == L'.' && n[2] == 0))) continue;
            uint64_t sz = (static_cast<uint64_t>(fd.nFileSizeHigh) << 32) | fd.nFileSizeLow;
            ents.push_back({n, fd.dwFileAttributes, sz, ftToInt(fd.ftLastWriteTime)});
          } while (FindNextFileW(h, &fd));
          FindClose(h);
        }
      }
      // 在锁外算好实际占用
      std::vector<uint64_t> allocs(ents.size());
      uint64_t bsum = 0;
      for (size_t k = 0; k < ents.size(); k++) {
        auto& e = ents[k];
        if (e.attrs & FILE_ATTRIBUTE_DIRECTORY) continue;
        if (e.attrs & (FILE_ATTRIBUTE_COMPRESSED | FILE_ATTRIBUTE_SPARSE_FILE)) {
          std::wstring fp = longPath(job.path);
          if (fp.back() != L'\\') fp += L'\\';
          fp += e.name;
          DWORD hi = 0;
          DWORD lo = GetCompressedFileSizeW(fp.c_str(), &hi);
          if (lo != INVALID_FILE_SIZE || GetLastError() == NO_ERROR)
            allocs[k] = (static_cast<uint64_t>(hi) << 32) | lo;
          else
            allocs[k] = (e.size + cluster - 1) / cluster * cluster;
        } else {
          allocs[k] = (e.size + cluster - 1) / cluster * cluster;
        }
        bsum += e.size;
      }
      {
        std::lock_guard lk(mu);
        for (size_t k = 0; k < ents.size(); k++) {
          auto& e = ents[k];
          bool dir = e.attrs & FILE_ATTRIBUTE_DIRECTORY;
          bool rp = e.attrs & FILE_ATTRIBUTE_REPARSE_POINT;
          uint8_t fl = (dir ? kDir : 0) | (rp ? kReparse : 0) |
                       ((e.attrs & FILE_ATTRIBUTE_COMPRESSED) ? kCompressed : 0) |
                       ((e.attrs & FILE_ATTRIBUTE_SPARSE_FILE) ? kSparse : 0);
          utf8.clear();
          appendUtf8(utf8, e.name.data(), e.name.size());
          uint32_t idx = batch.add(job.index, utf8.data(), utf8.size(), fl, e.attrs, dir ? 0 : e.size,
                                   dir ? 0 : allocs[k], e.mtime);
          if (dir && !rp) {
            std::wstring sub = job.path;
            if (sub.back() != L'\\') sub += L'\\';
            sub += e.name;
            jobs.push_back({idx, std::move(sub)});
          }
        }
        items.fetch_add(ents.size(), std::memory_order_relaxed);
        bytes.fetch_add(bsum, std::memory_order_relaxed);
        active--;
        if (jobs.empty() && active == 0) done = true;
      }
      cv.notify_all();
    }
  };

  unsigned nt = std::clamp(std::thread::hardware_concurrency(), 2u, 8u);
  std::vector<std::thread> threads;
  for (unsigned k = 0; k < nt; k++) threads.emplace_back(worker);
  {
    std::unique_lock lk(mu);
    while (!done) {
      cv.wait_for(lk, std::chrono::milliseconds(100), [&] { return done; });
      if (progress) {
        ScanProgress p;
        p.items = items.load();
        p.bytes = bytes.load();
        p.phase = "scan";
        lk.unlock();
        progress(p);
        lk.lock();
      }
    }
  }
  for (auto& t : threads) t.join();
  if (cancel) throw ScanError("扫描已取消");
  return batch;
}

}  // namespace ds
