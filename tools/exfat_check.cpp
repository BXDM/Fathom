// 原生 exFAT 扫描的对比 / 测速工具（实验，只读）。每次只跑一种引擎，便于分别统计 CPU 与峰值内存：
//   exfat_check native|posix <扫描路径> [--dump 文件.tsv] [--device 设备或镜像 --mount 挂载点] [--threads N] [--cold]
//   --cold：扫描前对块设备（或镜像文件）做 POSIX_FADV_DONTNEED，丢掉它的页缓存（不需要 root，只影响该设备）
// 结果用 tools/exfat_compare.py 对比两份 dump。
#include <fcntl.h>
#include <sys/resource.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../src/posix/exfat_native.h"
#include "../src/posix/mounts.h"

using namespace ds;

static double tv(const timeval& t) { return t.tv_sec + t.tv_usec / 1e6; }

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s native|posix PATH [--dump F] [--device D --mount M] [--threads N] [--cold]\n", argv[0]);
    return 2;
  }
  std::string engine = argv[1], root = argv[2], dump;
  ExfatOptions opt;
  bool cold = false;
  for (int i = 3; i < argc; i++) {
    std::string a = argv[i];
    if (a == "--dump" && i + 1 < argc) dump = argv[++i];
    else if (a == "--device" && i + 1 < argc) opt.device = argv[++i];
    else if (a == "--mount" && i + 1 < argc) opt.mountDir = argv[++i];
    else if (a == "--threads" && i + 1 < argc) opt.threads = static_cast<unsigned>(std::atoi(argv[++i]));
    else if (a == "--first" && i + 1 < argc) opt.firstRead = static_cast<uint32_t>(std::atoi(argv[++i])) << 10;
    else if (a == "--cold") cold = true;
  }
  if (cold) {
    std::string dev = opt.device;
    if (dev.empty()) {
      auto ms = mounts();
      if (const Mount* m = mountOf(ms, root)) dev = m->dev;
    }
    int fd = open(dev.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0 || posix_fadvise(fd, 0, 0, POSIX_FADV_DONTNEED) != 0) {
      std::fprintf(stderr, "无法丢弃 %s 的缓存（需要能读取该设备）\n", dev.c_str());
      return 1;
    }
    close(fd);
  }

  std::atomic<bool> cancel{false};
  ScanBatch b;
  ExfatStats st;
  std::string why;
  rusage r0, r1;
  getrusage(RUSAGE_SELF, &r0);
  auto t0 = std::chrono::steady_clock::now();
  if (engine == "native") {
    if (!scanExfatNative(root, opt, cancel, nullptr, b, st, why)) {
      std::fprintf(stderr, "原生扫描失败：%s\n", why.c_str());
      return 1;
    }
  } else {
    setenv("FATHOM_EXFAT_NATIVE", "0", 1);
    b = scanGeneric(std::wstring(root.begin(), root.end()), cancel, nullptr);
  }
  double wall = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  getrusage(RUSAGE_SELF, &r1);

  uint64_t files = 0, dirs = 0, size = 0, alloc = 0;
  for (auto& r : b.recs) {
    if (r.flags & kDir) dirs++;
    else files++, size += r.size, alloc += r.alloc;
  }
  std::printf("{\"engine\":\"%s\",\"wall\":%.3f,\"user\":%.3f,\"sys\":%.3f,\"maxrssMB\":%.1f,\"files\":%llu,\"dirs\":%llu,"
              "\"size\":%llu,\"alloc\":%llu,\"readMB\":%.1f,\"reads\":%llu,\"deleted\":%llu,\"badSets\":%llu,\"cluster\":%u}\n",
              engine.c_str(), wall, tv(r1.ru_utime) - tv(r0.ru_utime), tv(r1.ru_stime) - tv(r0.ru_stime), r1.ru_maxrss / 1024.0,
              (unsigned long long)files, (unsigned long long)dirs - 1, (unsigned long long)size, (unsigned long long)alloc,
              st.bytesRead / 1048576.0, (unsigned long long)st.reads, (unsigned long long)st.deleted,
              (unsigned long long)st.badSets, st.clusterSize);

  if (!dump.empty()) {
    // 每行：相对路径 \t d|f \t 逻辑大小 \t 实际占用 \t mtime（100ns）；路径里的 \t \n \ 转义
    std::vector<std::string> path(b.recs.size());
    FILE* f = std::fopen(dump.c_str(), "w");
    for (size_t i = 0; i < b.recs.size(); i++) {
      auto& r = b.recs[i];
      if (i == b.root) continue;
      std::string name(b.names.data() + r.nameOff, r.nameLen), esc;
      for (char c : name) esc += c == '\t' ? std::string("\\t") : c == '\n' ? std::string("\\n") : c == '\\' ? std::string("\\\\") : std::string(1, c);
      path[i] = r.parent == b.root ? esc : path[r.parent] + "/" + esc;
      std::fprintf(f, "%s\t%c\t%llu\t%llu\t%lld\n", path[i].c_str(), (r.flags & kDir) ? 'd' : 'f', (unsigned long long)r.size,
                   (unsigned long long)r.alloc, (long long)r.mtime);
    }
    std::fclose(f);
  }
  return 0;
}
