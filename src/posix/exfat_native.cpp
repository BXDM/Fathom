// 原生 exFAT 扫描（实验）。规范：Microsoft "exFAT file system specification"。
// 只读：块设备以 O_RDONLY 打开，从不写入；不用 O_DIRECT（与内核驱动共用块设备页缓存，读到的元数据与挂载视图一致）。
#include "exfat_native.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <condition_variable>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <set>
#include <thread>
#include <vector>

#include "mounts.h"

namespace ds {

namespace {

static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "FAT 直接按主机字节序读入");

// 与 generic.cpp 一致的属性位（沿用 Windows FILE_ATTRIBUTE_* 含义）
constexpr uint32_t kAttrHidden = 0x2, kAttrDir = 0x10, kAttrReparse = 0x400;
constexpr uint32_t kFatEnd = 0xFFFFFFF8;  // ≥ 此值为链尾；0xFFFFFFF7 为坏簇

inline uint16_t le16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | p[1] << 8); }
inline uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | static_cast<uint32_t>(p[3]) << 24; }
inline uint64_t le64(const uint8_t* p) { return le32(p) | static_cast<uint64_t>(le32(p + 4)) << 32; }

struct Volume {
  int fd = -1;
  uint32_t clusterSize = 0, clusterCount = 0, rootCluster = 0;
  uint64_t heapOffset = 0;  // 字节
  std::vector<uint32_t> fat;
  std::atomic<uint64_t> bytes{0}, reads{0};

  ~Volume() {
    if (fd >= 0) close(fd);
  }
  bool readAt(void* buf, size_t len, uint64_t off) {
    size_t done = 0;
    while (done < len) {
      ssize_t n = pread(fd, static_cast<char*>(buf) + done, len - done, static_cast<off_t>(off + done));
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) return false;
      done += static_cast<size_t>(n);
    }
    bytes += len;
    reads++;
    return true;
  }
  bool valid(uint32_t c) const { return c >= 2 && c - 2 < clusterCount; }
  uint64_t offsetOf(uint32_t c) const { return heapOffset + static_cast<uint64_t>(c - 2) * clusterSize; }
};

struct Run {
  uint32_t first, count;
};

// 目录的簇 → 连续段（相邻簇合并成一次读取）。链越界或成环返回 false。
bool clusterRuns(const Volume& v, uint32_t first, bool noFatChain, uint64_t dataLen, std::vector<Run>& runs) {
  runs.clear();
  if (!v.valid(first)) return false;
  if (noFatChain) {
    uint64_t n = (dataLen + v.clusterSize - 1) / v.clusterSize;
    if (n == 0 || first - 2 + n > v.clusterCount) return false;
    runs.push_back({first, static_cast<uint32_t>(n)});
    return true;
  }
  uint64_t steps = 0;
  for (uint32_t c = first;;) {
    if (!v.valid(c) || ++steps > v.clusterCount) return false;
    if (!runs.empty() && runs.back().first + runs.back().count == c)
      runs.back().count++;
    else
      runs.push_back({c, 1});
    uint32_t next = v.fat[c];
    if (next >= kFatEnd) return true;
    c = next;
  }
}

// 读目录内容直到 0x00 结束项（规范：其后全部未使用）。块从 32 KB 起翻倍到 1 MB，小目录只读一小段。
bool readDir(Volume& v, const std::vector<Run>& runs, std::vector<uint8_t>& buf, size_t& used, size_t firstRead) {
  buf.clear();
  size_t chunk = firstRead;
  for (const Run& r : runs) {
    uint64_t off = v.offsetOf(r.first), left = static_cast<uint64_t>(r.count) * v.clusterSize;
    while (left) {
      size_t n = static_cast<size_t>(std::min<uint64_t>(left, chunk));
      size_t at = buf.size();
      buf.resize(at + n);
      if (!v.readAt(buf.data() + at, n, off)) return false;
      for (size_t i = at; i + 32 <= at + n; i += 32)
        if (buf[i] == 0) {
          used = i;
          return true;
        }
      off += n;
      left -= n;
      chunk = std::min<size_t>(chunk * 2, 1 << 20);
    }
  }
  used = buf.size();
  return true;
}

void appendUtf16(std::string& out, const std::vector<uint16_t>& u) {
  for (size_t i = 0; i < u.size(); i++) {
    uint32_t c = u[i];
    if (c >= 0xD800 && c < 0xDC00 && i + 1 < u.size() && u[i + 1] >= 0xDC00 && u[i + 1] < 0xE000)
      c = 0x10000 + ((c - 0xD800) << 10) + (u[++i] - 0xDC00);
    else if (c >= 0xD800 && c < 0xE000)
      c = 0xFFFD;
    if (c < 0x80) {
      out += static_cast<char>(c);
    } else if (c < 0x800) {
      out += static_cast<char>(0xC0 | c >> 6);
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else if (c < 0x10000) {
      out += static_cast<char>(0xE0 | c >> 12);
      out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    } else {
      out += static_cast<char>(0xF0 | c >> 18);
      out += static_cast<char>(0x80 | (c >> 12 & 0x3F));
      out += static_cast<char>(0x80 | (c >> 6 & 0x3F));
      out += static_cast<char>(0x80 | (c & 0x3F));
    }
  }
}

// exFAT 时间戳 → FILETIME。与内核一致：有效时区按其换算到 UTC，无效时区按 UTC（内核 time_offset 默认 0）
int64_t exfatTime(uint32_t ts, uint8_t cs, uint8_t tz) {
  std::tm t{};
  t.tm_year = static_cast<int>((ts >> 25) & 0x7F) + 80;
  t.tm_mon = static_cast<int>((ts >> 21) & 0xF) - 1;
  t.tm_mday = static_cast<int>((ts >> 16) & 0x1F);
  t.tm_hour = static_cast<int>((ts >> 11) & 0x1F);
  t.tm_min = static_cast<int>((ts >> 5) & 0x3F);
  t.tm_sec = static_cast<int>(ts & 0x1F) * 2;
  if (t.tm_mon < 0 || t.tm_mday == 0) return 0;
  int64_t sec = timegm(&t);
  if (tz & 0x80) {
    int off = tz & 0x7F;
    if (off & 0x40) off -= 0x80;
    sec -= static_cast<int64_t>(off) * 15 * 60;
  }
  int64_t sub = 0;
  if (cs) {
    sec += cs / 100;
    sub = static_cast<int64_t>(cs % 100) * 100000;  // 10 ms → 100 ns
  }
  return sec * 10000000 + sub + 116444736000000000LL;
}

struct Ent {
  std::string name;
  bool dir;
  uint64_t size;
  int64_t mtime;
  uint32_t first;
  bool noFatChain;
};

// 解析目录项。已删除项（InUse 位为 0）只计数跳过；不完整 / 损坏的集合跳过并计数（内核同样列不出它们）。
void parseDir(const uint8_t* b, size_t n, std::vector<Ent>& out, uint64_t& deleted, uint64_t& bad) {
  std::vector<uint16_t> units;
  for (size_t i = 0; i + 32 <= n;) {
    uint8_t type = b[i];
    if (type == 0) break;
    if (!(type & 0x80)) {
      deleted++;
      i += 32;
      continue;
    }
    if (type != 0x85) {  // 位图、大写表、卷标、GUID、孤立的次要项……
      i += 32;
      continue;
    }
    const uint8_t* f = b + i;
    unsigned sc = f[1];
    if (sc < 2 || sc > 18 || i + (sc + 1) * 32 > n || f[32] != 0xC0) {
      bad++;
      i += 32;
      continue;
    }
    const uint8_t* s = f + 32;
    unsigned nameLen = s[3];
    if (nameLen == 0 || (nameLen + 14) / 15 > sc - 1) {
      bad++;
      i += 32;
      continue;
    }
    units.clear();
    bool ok = true;
    for (unsigned k = 2; k <= sc && units.size() < nameLen; k++) {
      const uint8_t* e = f + k * 32;
      if (e[0] != 0xC1) {
        ok = false;
        break;
      }
      for (unsigned j = 0; j < 15 && units.size() < nameLen; j++) units.push_back(le16(e + 2 + 2 * j));
    }
    if (!ok || units.size() < nameLen) {
      bad++;
      i += 32;
      continue;
    }
    Ent e;
    appendUtf16(e.name, units);
    e.dir = le16(f + 4) & 0x10;
    e.size = le64(s + 24);
    e.mtime = exfatTime(le32(f + 12), f[21], f[23]);
    e.first = le32(s + 20);
    e.noFatChain = s[1] & 0x02;
    out.push_back(std::move(e));
    i += (sc + 1) * 32;
  }
}

bool sameNameLoose(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++) {
    unsigned char x = a[i], y = b[i];
    if (x != y && std::tolower(x) != std::tolower(y)) return false;
  }
  return true;
}

struct Job {
  uint32_t index;
  std::string path;
  uint32_t first;
  bool noFatChain;
  uint64_t dataLen;
};

}  // namespace

bool scanExfatNative(const std::string& rootIn, const ExfatOptions& opt, std::atomic<bool>& cancel,
                     const ProgressFn& progress, ScanBatch& out, ExfatStats& st, std::string& why) {
  std::string root = rootIn;
  while (root.size() > 1 && root.back() == '/') root.pop_back();

  // 1. 设备与 root 在卷内的路径
  auto ms = mounts();
  std::string dev = opt.device, mdir = opt.mountDir;
  if (dev.empty()) {
    const Mount* m = mountOf(ms, root);
    if (!m || m->fs != "exfat") return why = "不是 exFAT 卷", false;
    dev = m->dev;
    mdir = m->dir;
  }
  if (mdir.empty() || (root != mdir && root.rfind(mdir == "/" ? mdir : mdir + "/", 0) != 0))
    return why = "扫描路径不在该卷内", false;
  std::vector<std::string> comps;
  for (size_t p = mdir.size(); p < root.size();) {
    size_t q = root.find('/', p + 1);
    if (q == std::string::npos) q = root.size();
    std::string c = root.substr(p + 1, q - p - 1);
    if (!c.empty()) comps.push_back(c);
    p = q;
  }
  // 挂在扫描范围内的其他文件系统：与 POSIX 扫描一致，显示但不进入
  std::set<std::string> otherMounts;
  for (auto& m : ms)
    if (m.dir.size() > root.size() && m.dir.rfind(root == "/" ? root : root + "/", 0) == 0 && m.dir != mdir)
      otherMounts.insert(m.dir);
  st.device = dev;

  // 2. 只读打开
  Volume v;
  v.fd = open(dev.c_str(), O_RDONLY | O_CLOEXEC);
  if (v.fd < 0) return why = (errno == EACCES ? "没有读取 " : "无法打开 ") + dev, false;

  // 3. 引导扇区
  uint8_t bs[512];
  if (!v.readAt(bs, sizeof bs, 0)) return why = "读取引导扇区失败", false;
  if (std::memcmp(bs + 3, "EXFAT   ", 8) != 0 || bs[510] != 0x55 || bs[511] != 0xAA) return why = "引导扇区不是 exFAT", false;
  unsigned bpsShift = bs[108], spcShift = bs[109];
  if (bpsShift < 9 || bpsShift > 12 || bpsShift + spcShift > 25) return why = "簇参数无效", false;
  uint64_t fatOffset = le32(bs + 80), fatLength = le32(bs + 84);
  v.heapOffset = static_cast<uint64_t>(le32(bs + 88)) << bpsShift;
  v.clusterCount = le32(bs + 92);
  v.rootCluster = le32(bs + 96);
  v.clusterSize = 1u << (bpsShift + spcShift);
  st.clusterSize = v.clusterSize;
  unsigned numFats = bs[110], activeFat = (numFats == 2 && (le16(bs + 106) & 1)) ? 1 : 0;
  uint64_t fatBytes = (static_cast<uint64_t>(v.clusterCount) + 2) * 4;
  if (!v.clusterCount || fatBytes > (fatLength << bpsShift) || !v.valid(v.rootCluster)) return why = "FAT 参数无效", false;

  // 4. FAT 一次读入内存（PSSD：约 15 MB），之后的簇链全部查内存
  v.fat.resize(v.clusterCount + 2);
  uint64_t fatStart = (fatOffset + activeFat * fatLength) << bpsShift;
  for (uint64_t done = 0; done < fatBytes;) {
    size_t n = static_cast<size_t>(std::min<uint64_t>(fatBytes - done, 4 << 20));
    if (!v.readAt(reinterpret_cast<uint8_t*>(v.fat.data()) + done, n, fatStart + done)) return why = "读取 FAT 失败", false;
    done += n;
  }

  // 5. 从卷根找到扫描起点
  std::vector<Run> runs;
  std::vector<uint8_t> buf;
  std::vector<Ent> ents;
  uint64_t deleted = 0, bad = 0;
  uint32_t cur = v.rootCluster;
  bool curNoFat = false;
  uint64_t curLen = 0;
  for (auto& c : comps) {
    size_t used = 0;
    if (!clusterRuns(v, cur, curNoFat, curLen, runs) || !readDir(v, runs, buf, used, opt.firstRead)) return why = "读取目录失败：" + c, false;
    ents.clear();
    parseDir(buf.data(), used, ents, deleted, bad);
    const Ent* hit = nullptr;
    for (auto& e : ents)
      if (e.name == c) hit = &e;
    if (!hit)
      for (auto& e : ents)
        if (sameNameLoose(e.name, c)) hit = &e;
    if (!hit || !hit->dir) return why = "在卷内找不到目录：" + c, false;
    cur = hit->first;
    curNoFat = hit->noFatChain;
    curLen = hit->size;
  }

  struct stat rst;
  if (stat(root.c_str(), &rst) != 0 || !S_ISDIR(rst.st_mode)) return why = "目录不存在或无法访问", false;
  ScanBatch batch;
  batch.engine = "exFAT/Native";
  batch.rootPath = root;
  batch.recs.reserve(1 << 16);
  int64_t rootMtime = static_cast<int64_t>(rst.st_mtim.tv_sec) * 10000000 + rst.st_mtim.tv_nsec / 100 + 116444736000000000LL;
  batch.root = batch.add(0, root.data(), root.size(), kDir, kAttrDir, 0, 0, rootMtime);

  // 6. 并行遍历：每个线程独立 pread，没有卷级锁
  std::mutex mu;
  std::condition_variable cv;
  std::deque<Job> jobs;
  jobs.push_back({batch.root, root, cur, curNoFat, curLen});
  int active = 0;
  bool done = false;
  std::string fail;
  std::atomic<uint64_t> items{1}, bytes{0};
  std::vector<std::string> rootNames;

  auto worker = [&] {
    std::vector<Run> wruns;
    std::vector<uint8_t> wbuf;
    std::vector<Ent> wents;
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
      wents.clear();
      uint64_t del = 0, bd = 0;
      std::string err;
      // 空目录可能没有分配簇（FirstCluster = 0）
      if (!cancel.load(std::memory_order_relaxed) && job.first != 0) {
        size_t used = 0;
        if (!clusterRuns(v, job.first, job.noFatChain, job.dataLen, wruns))
          err = "簇链无效：" + job.path;
        else if (!readDir(v, wruns, wbuf, used, opt.firstRead))
          err = "读取目录失败：" + job.path;
        else
          parseDir(wbuf.data(), used, wents, del, bd);
      }
      uint64_t bsum = 0;
      {
        std::lock_guard lk(mu);
        if (!err.empty() && fail.empty()) fail = err;
        st.deleted += del;
        st.badSets += bd;
        st.dirs++;
        for (auto& e : wents) {
          uint32_t attrs = e.dir ? kAttrDir : 0;
          uint8_t fl = e.dir ? kDir : 0;
          if (e.name[0] == '.') attrs |= kAttrHidden;
          std::string sub = job.path;
          if (sub.back() != '/') sub += '/';
          sub += e.name;
          bool mountPoint = e.dir && otherMounts.count(sub);
          if (mountPoint) {
            attrs |= kAttrReparse;
            fl |= kReparse;
          }
          uint64_t alloc = e.dir ? 0 : (e.size + v.clusterSize - 1) / v.clusterSize * v.clusterSize;
          uint32_t idx = batch.add(job.index, e.name.data(), e.name.size(), fl, attrs, e.dir ? 0 : e.size, alloc, e.mtime);
          if (job.index == batch.root) rootNames.push_back(e.name);
          if (!e.dir) bsum += e.size;
          if (e.dir && !mountPoint) jobs.push_back({idx, std::move(sub), e.first, e.noFatChain, e.size});
        }
        items.fetch_add(wents.size(), std::memory_order_relaxed);
        bytes.fetch_add(bsum, std::memory_order_relaxed);
        active--;
        if ((jobs.empty() && active == 0) || !fail.empty()) done = true;
      }
      cv.notify_all();
    }
  };

  std::vector<std::thread> threads;
  for (unsigned k = 0; k < std::max(1u, opt.threads); k++) threads.emplace_back(worker);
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
  st.bytesRead = v.bytes.load();
  st.reads = v.reads.load();
  if (cancel) return why = "扫描已取消", false;
  if (!fail.empty()) return why = fail, false;

  // 7. 一致性核对：根一级的名字必须与内核 readdir 完全一致（不一致说明正在写入或解析有误）
  if (opt.checkRoot) {
    std::vector<std::string> kernel;
    if (DIR* d = opendir(root.c_str())) {
      while (dirent* de = readdir(d))
        if (std::strcmp(de->d_name, ".") && std::strcmp(de->d_name, "..")) kernel.push_back(de->d_name);
      closedir(d);
    }
    std::sort(kernel.begin(), kernel.end());
    std::sort(rootNames.begin(), rootNames.end());
    if (kernel != rootNames) return why = "与内核目录列表不一致（" + std::to_string(rootNames.size()) + " / " + std::to_string(kernel.size()) + "）", false;
  }
  out = std::move(batch);
  return true;
}

}  // namespace ds
