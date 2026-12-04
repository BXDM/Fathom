// Linux 版 GenericScanner：openat + fstatat 多线程遍历。不跟随符号链接，不跨文件系统（同 du -x）。
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/vfs.h>
#include <unistd.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <utility>
#include <vector>

#include "../app/log.h"
#include "../scan/scanner.h"
#include "exfat_native.h"
#include "util.h"

namespace ds {

namespace {

// 与 Windows FILE_ATTRIBUTE_* 对齐，前端和查询沿用同一套含义
constexpr uint32_t kAttrHidden = 0x2, kAttrDir = 0x10, kAttrReparse = 0x400;

// exFAT / FAT / FUSE（ntfs-3g）/ ntfs3 的内核驱动读目录时持有整卷的锁：多线程只会空转烧 CPU，速度不变
// （实测 PSSD：8 线程每个都 100% 内核态，吞吐和单线程一样）。这些文件系统只用 2 个线程。
unsigned threadsFor(const std::string& root) {
  unsigned n = std::clamp(std::thread::hardware_concurrency(), 2u, 8u);
  struct statfs sf;
  if (statfs(root.c_str(), &sf) != 0) return n;
  switch (static_cast<unsigned long>(sf.f_type)) {
    case 0x2011BAB0:  // exfat
    case 0x4d44:      // vfat / msdos
    case 0x65735546:  // fuse
    case 0x7366746e:  // ntfs3
      return 2;
    default:
      return n;
  }
}

int64_t toFiletime(const timespec& t) {
  return static_cast<int64_t>(t.tv_sec) * 10000000 + t.tv_nsec / 100 + 116444736000000000LL;
}

struct Job {
  uint32_t index;
  std::string path;
};

}  // namespace

ScanBatch scanGeneric(const std::wstring& rootIn, std::atomic<bool>& cancel, const ProgressFn& progress) {
  std::string root = toUtf8(rootIn);
  while (root.size() > 1 && root.back() == '/') root.pop_back();

  struct stat rst;
  if (root.empty() || root[0] != '/' || stat(root.c_str(), &rst) != 0 || !S_ISDIR(rst.st_mode))
    throw ScanError("目录不存在或无法访问");
  const dev_t rootDev = rst.st_dev;

  // exFAT：先试原生扫描（需要能只读打开块设备），任何原因不可用都回退到下面的 POSIX 遍历。
  // 环境变量 FATHOM_EXFAT_NATIVE=0 可关闭（对比测试用）。
  struct statfs sf;
  const char* nativeEnv = std::getenv("FATHOM_EXFAT_NATIVE");
  if (statfs(root.c_str(), &sf) == 0 && static_cast<unsigned long>(sf.f_type) == 0x2011BAB0 &&
      !(nativeEnv && std::string(nativeEnv) == "0")) {
    ScanBatch nb;
    ExfatStats es;
    std::string why;
    if (scanExfatNative(root, ExfatOptions{}, cancel, progress, nb, es, why)) {
      logLine("exFAT 原生扫描：" + es.device + "，" + std::to_string(es.dirs) + " 个目录，读取 " +
              std::to_string(es.bytesRead >> 20) + " MB / " + std::to_string(es.reads) + " 次，跳过已删除项 " +
              std::to_string(es.deleted) + "，损坏项 " + std::to_string(es.badSets));
      return nb;
    }
    if (cancel) throw ScanError("扫描已取消");
    logLine("exFAT 原生扫描未用（" + why + "），改用 POSIX 遍历");
  }

  ScanBatch batch;
  batch.engine = "Generic";
  batch.rootPath = root;
  batch.recs.reserve(1 << 16);
  batch.root = batch.add(0, root.data(), root.size(), kDir, kAttrDir, 0, 0, toFiletime(rst.st_mtim));

  std::mutex mu;
  std::condition_variable cv;
  std::deque<Job> jobs;
  jobs.push_back({batch.root, root});
  int active = 0;
  bool done = false;
  std::atomic<uint64_t> items{1}, bytes{0};
  std::set<std::pair<dev_t, ino_t>> links;  // 多链接文件：只在第一个名字上计容量

  auto worker = [&] {
    struct Ent {
      std::string name;
      uint32_t attrs;
      uint8_t flags;
      uint64_t size, alloc;
      int64_t mtime;
      dev_t dev;
      ino_t ino;
      bool multi;
    };
    std::vector<Ent> ents;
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
      uint64_t bsum = 0;
      int fd = cancel.load(std::memory_order_relaxed) ? -1 : open(job.path.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC);
      if (fd >= 0) {
        if (DIR* d = fdopendir(fd)) {
          while (dirent* de = readdir(d)) {
            const char* n = de->d_name;
            if (n[0] == '.' && (n[1] == 0 || (n[1] == '.' && n[2] == 0))) continue;
            struct stat st;
            if (fstatat(fd, n, &st, AT_SYMLINK_NOFOLLOW) != 0) continue;
            Ent e{n, 0, 0, 0, 0, toFiletime(st.st_mtim), st.st_dev, st.st_ino, false};
            if (n[0] == '.') e.attrs |= kAttrHidden;
            if (S_ISDIR(st.st_mode)) {
              e.attrs |= kAttrDir;
              e.flags |= kDir;
              if (st.st_dev != rootDev) {  // 挂载点：显示但不进入
                e.attrs |= kAttrReparse;
                e.flags |= kReparse;
              }
            } else {
              if (S_ISLNK(st.st_mode)) {
                e.attrs |= kAttrReparse;
                e.flags |= kReparse;
              }
              e.size = static_cast<uint64_t>(st.st_size);
              e.alloc = static_cast<uint64_t>(st.st_blocks) * 512;
              if (S_ISREG(st.st_mode) && e.alloc + 4096 < e.size) e.flags |= kSparse;
              e.multi = S_ISREG(st.st_mode) && st.st_nlink > 1;
              bsum += e.size;
            }
            ents.push_back(std::move(e));
          }
          closedir(d);
        } else {
          close(fd);
        }
      }
      {
        std::lock_guard lk(mu);
        for (auto& e : ents) {
          if (e.multi && !links.emplace(e.dev, e.ino).second) e.flags |= kLinkDup;
          uint32_t idx = batch.add(job.index, e.name.data(), e.name.size(), e.flags, e.attrs, e.size, e.alloc, e.mtime);
          if ((e.flags & kDir) && !(e.flags & kReparse)) {
            std::string sub = job.path;
            if (sub.back() != '/') sub += '/';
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

  unsigned nt = threadsFor(root);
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
