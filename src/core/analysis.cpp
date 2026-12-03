#include "analysis.h"

#include <algorithm>
#include <chrono>
#include <queue>

#include "json.h"
#include "query.h"

namespace ds {

int64_t nowFiletime() {
  auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
  return ms * 10000 + 116444736000000000LL;
}

int ageBucket(int64_t mt, int64_t now) {
  if (mt <= 0) return kAgeBuckets - 1;
  int64_t days = (now - mt) / (864000000000LL);
  if (days < 30) return 0;
  if (days < 90) return 1;
  if (days < 365) return 2;
  if (days < 730) return 3;
  if (days < 1826) return 4;
  return 5;
}

int sizeBucket(uint64_t b) {
  static const uint64_t edges[] = {4096, 65536, 1ull << 20, 16ull << 20, 128ull << 20, 1ull << 30, 4ull << 30};
  int i = 0;
  while (i < 7 && b >= edges[i]) i++;
  return i;
}

namespace {
struct Bucket {
  uint64_t alloc = 0, size = 0, count = 0;
};
void putBuckets(JsonWriter& w, const char* key, const Bucket* b, int n) {
  w.key(key).beginArr();
  for (int i = 0; i < n; i++) {
    w.beginObj();
    w.kv("alloc", b[i].alloc);
    w.kv("size", b[i].size);
    w.kv("count", b[i].count);
    w.endObj();
  }
  w.endArr();
}
void rankNode(JsonWriter& w, const Tree& t, const Classification& c, uint32_t v) {
  w.beginObj();
  w.kv("id", v);
  w.kv("name", t.name(v));
  w.kv("dir", t.isDir(v));
  w.kv("alloc", t.alloc(v));
  w.kv("size", t.bytes(v));
  w.kv("cat", catKey(c.cat[v]));
  if (t.isDir(v)) w.kv("files", t.fileCount(v));
  else w.kv("ext", std::string_view(t.extName(t.ext(v))));
  w.kv("mtime", filetimeToUnixMs(t.mtime(v)));
  w.kv("dirPath", std::string_view(t.fullPath(t.parent(v))));
  w.endObj();
}
}  // namespace

std::string jsonAnalysis(const Tree& t, const Classification& c, uint32_t root, int64_t now) {
  Bucket cats[CatCount], ages[kAgeBuckets], sizes[kSizeBuckets];
  constexpr size_t kTop = 20;
  using Item = std::pair<uint64_t, uint32_t>;
  std::priority_queue<Item, std::vector<Item>, std::greater<Item>> topDirs;  // 最小堆
  uint64_t files = 0;
  for (uint32_t p = t.pre(root); p < t.end(root); p++) {
    uint32_t v = t.atPre(p);
    if (t.isDir(v)) {
      if (v == root) continue;
      // 去除“单链目录”：最大的子目录占其 95% 以上时，容量只在更深的那层上榜
      bool pass = false;
      const uint32_t* k = t.childBegin(v);
      for (uint32_t i = 0; i < t.childCount(v); i++)
        if (t.isDir(k[i])) {
          pass = t.alloc(k[i]) * 100 >= t.alloc(v) * 95;
          break;
        }
      if (pass || t.alloc(v) == 0) continue;
      if (topDirs.size() < kTop) topDirs.push({t.alloc(v), v});
      else if (t.alloc(v) > topDirs.top().first) { topDirs.pop(); topDirs.push({t.alloc(v), v}); }
      continue;
    }
    if (t.flags(v) & kLinkDup) continue;
    uint64_t a = t.alloc(v), s = t.bytes(v);
    auto add = [&](Bucket& b) { b.alloc += a; b.size += s; b.count++; };
    add(cats[c.cat[v]]);
    add(ages[ageBucket(t.mtime(v), now)]);
    add(sizes[sizeBucket(s)]);
    files++;
  }

  JsonWriter w;
  w.beginObj();
  w.kv("root", root);
  w.kv("files", files);
  w.kv("alloc", t.alloc(root));
  w.key("cats").beginArr();
  for (int i = 0; i < CatCount; i++) {
    w.beginObj();
    w.kv("cat", catKey(static_cast<uint8_t>(i)));
    w.kv("alloc", cats[i].alloc);
    w.kv("size", cats[i].size);
    w.kv("count", cats[i].count);
    w.endObj();
  }
  w.endArr();
  putBuckets(w, "ages", ages, kAgeBuckets);
  putBuckets(w, "sizes", sizes, kSizeBuckets);

  std::vector<uint32_t> dirs;
  while (!topDirs.empty()) { dirs.push_back(topDirs.top().second); topDirs.pop(); }
  std::reverse(dirs.begin(), dirs.end());
  w.key("topDirs").beginArr();
  for (uint32_t v : dirs) rankNode(w, t, c, v);
  w.endArr();
  w.key("topFiles").beginArr();
  size_t n = 0;
  for (uint32_t v : t.filesByAlloc()) {
    if (n >= kTop) break;
    if (root != t.root() && !t.inSubtree(v, root)) continue;
    if (t.flags(v) & kLinkDup) continue;
    rankNode(w, t, c, v);
    n++;
  }
  w.endArr();
  w.endObj();
  return std::move(w.out);
}

}  // namespace ds
