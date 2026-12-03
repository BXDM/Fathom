#include "query.h"

#include <algorithm>
#include <queue>

#include "analysis.h"
#include "json.h"
#include "json_parse.h"

namespace ds {

int64_t filetimeToUnixMs(int64_t ft) {
  if (ft <= 116444736000000000LL) return 0;
  return (ft - 116444736000000000LL) / 10000;
}

namespace {

void nodeFields(JsonWriter& w, const Tree& t, const Classification* cls, uint32_t i) {
  w.kv("id", i);
  w.kv("name", t.name(i));
  bool dir = t.isDir(i);
  w.kv("dir", dir);
  w.kv("size", t.bytes(i));
  w.kv("alloc", t.alloc(i));
  w.kv("mtime", filetimeToUnixMs(t.mtime(i)));
  if (dir) {
    w.kv("files", t.fileCount(i));
    w.kv("dirs", t.dirCount(i));
    w.kv("kids", t.childCount(i));
  } else {
    w.kv("ext", std::string_view(t.extName(t.ext(i))));
  }
  uint8_t f = t.flags(i);
  if (f & (kLinkDup | kReparse | kCompressed | kSparse | kMeta)) w.kv("flags", static_cast<unsigned>(f));
  if (cls) w.kv("cat", catKey(cls->cat[i]));
}

}  // namespace

std::string jsonNode(const Tree& t, const Classification* cls, uint32_t id) {
  JsonWriter w;
  w.beginObj();
  nodeFields(w, t, cls, id);
  w.kv("path", std::string_view(t.fullPath(id)));
  w.kv("parent", id == t.root() ? -1 : static_cast<int64_t>(t.parent(id)));
  w.endObj();
  return std::move(w.out);
}

std::string jsonChildren(const Tree& t, const Classification* cls, uint32_t id, uint32_t offset, uint32_t limit) {
  JsonWriter w;
  w.beginObj();
  uint32_t total = t.childCount(id);
  w.kv("total", total);
  w.key("items").beginArr();
  const uint32_t* c = t.childBegin(id);
  for (uint32_t k = offset; k < total && k < offset + limit; k++) {
    w.beginObj();
    nodeFields(w, t, cls, c[k]);
    w.endObj();
  }
  w.endArr();
  w.endObj();
  return std::move(w.out);
}

// Treemap：从根开始，优先展开占用最大的目录，直到节点预算用完。
// 每个已展开目录只带够覆盖其 99.8% 容量的子项（且最多 kMaxKids 个），其余合并为“其他”。
std::string jsonTreemap(const Tree& t, const Classification* cls, uint32_t root, uint32_t maxNodes, int64_t now) {
  constexpr uint32_t kMaxKids = 400;
  constexpr int kMaxDepth = 24;
  struct Exp { uint32_t shown; uint64_t restAlloc; uint32_t restCount; };
  std::vector<std::pair<uint32_t, Exp>> expanded;  // 节点 -> 展开信息（顺序无关）
  std::vector<int32_t> expIdx;                     // 稀疏：只为访问过的节点存
  // 用 unordered 的替代：按需扩容的稠密数组在百万节点下仅 4MB，可接受
  expIdx.assign(t.size(), -1);

  using Item = std::pair<uint64_t, std::pair<uint32_t, int>>;  // alloc, (node, depth)
  std::priority_queue<Item> pq;
  pq.push({t.alloc(root), {root, 0}});
  uint32_t used = 1;
  const uint64_t rootAlloc = std::max<uint64_t>(t.alloc(root), 1);
  while (!pq.empty() && used < maxNodes) {
    auto [a, nd] = pq.top();
    pq.pop();
    auto [v, depth] = nd;
    uint32_t cnt = t.childCount(v);
    if (cnt == 0) continue;
    const uint32_t* c = t.childBegin(v);
    uint64_t total = std::max<uint64_t>(t.alloc(v), 1), acc = 0;
    uint32_t k = 0;
    for (; k < cnt && k < kMaxKids && used < maxNodes; k++) {
      // 已覆盖 99.8% 且剩余项相对整棵树极小，截断
      if (k >= 1 && acc * 1000 >= total * 998) break;
      if (k >= 1 && t.alloc(c[k]) * 20000 < rootAlloc) break;
      acc += t.alloc(c[k]);
      used++;
      if (t.isDir(c[k]) && t.childCount(c[k]) && depth + 1 < kMaxDepth)
        pq.push({t.alloc(c[k]), {c[k], depth + 1}});
    }
    Exp e{k, 0, cnt - k};
    for (uint32_t j = k; j < cnt; j++) e.restAlloc += t.alloc(c[j]);
    if (e.restCount) used++;
    expIdx[v] = static_cast<int32_t>(expanded.size());
    expanded.push_back({v, e});
  }

  JsonWriter w;
  // 递归输出（深度 <= kMaxDepth）
  auto emit = [&](auto&& self, uint32_t v) -> void {
    w.beginObj();
    w.kv("id", v);
    w.kv("name", t.name(v));
    w.kv("alloc", t.alloc(v));
    w.kv("size", t.bytes(v));
    bool dir = t.isDir(v);
    w.kv("dir", dir);
    if (!dir) w.kv("ext", std::string_view(t.extName(t.ext(v))));
    else w.kv("files", t.fileCount(v));
    if (cls) w.kv("cat", catKey(cls->cat[v]));
    w.kv("age", ageBucket(t.mtime(v), now));
    int32_t ei = expIdx[v];
    if (ei >= 0) {
      const Exp& e = expanded[ei].second;
      w.key("kids").beginArr();
      const uint32_t* c = t.childBegin(v);
      for (uint32_t k = 0; k < e.shown; k++) self(self, c[k]);
      if (e.restCount) {
        w.beginObj();
        w.kv("id", -1);
        w.kv("name", std::string_view("其他 " + std::to_string(e.restCount) + " 项"));
        w.kv("alloc", e.restAlloc);
        w.kv("other", e.restCount);
        w.endObj();
      }
      w.endArr();
    } else if (dir && t.childCount(v)) {
      w.kv("more", true);
    }
    w.endObj();
  };
  emit(emit, root);
  return std::move(w.out);
}

std::string jsonFiles(const Tree& t, const Classification* cls, const FileQuery& q) {
  std::string needle = q.q;
  Tree::lowerAscii(needle);
  const bool subtree = q.root != t.root();
  uint32_t extId = 0xFFFFFFFFu;
  if (!q.ext.empty()) {
    if (q.ext == "(none)") extId = 1;
    else {
      extId = 0xFFFFFFFEu;  // 不存在的扩展名：无结果
      for (uint32_t e = 2; e < t.extCount(); e++)
        if (t.extName(e) == q.ext) { extId = e; break; }
    }
  }
  auto match = [&](uint32_t v) {
    if (subtree && !t.inSubtree(v, q.root)) return false;
    if (extId != 0xFFFFFFFFu && t.ext(v) != extId) return false;
    if (q.minSize && t.alloc(v) < q.minSize) return false;
    if (!needle.empty() && t.nameLower(v).find(needle) == std::string_view::npos) return false;
    if (q.cat >= 0 && (!cls || cls->cat[v] != q.cat)) return false;
    if (q.age >= 0 && ageBucket(t.mtime(v), q.now) != q.age) return false;
    if (q.sizeBucket >= 0 && sizeBucket(t.bytes(v)) != q.sizeBucket) return false;
    if ((q.cat >= 0 || q.age >= 0 || q.sizeBucket >= 0) && (t.flags(v) & kLinkDup)) return false;
    return true;
  };

  std::vector<uint32_t> page;
  uint32_t total = 0;
  const uint32_t limit = std::min<uint32_t>(q.limit, 10000);
  auto take = [&](uint32_t v) {
    if (!match(v)) return;
    if (total >= q.offset && page.size() < limit) page.push_back(v);
    total++;
  };
  if (q.dirs) {
    // 目录搜索：前序扫描子树，结果按实际占用降序
    std::vector<uint32_t> all;
    for (uint32_t p = t.pre(q.root); p < t.end(q.root); p++) {
      uint32_t v = t.atPre(p);
      if (t.isDir(v) && v != q.root && match(v)) all.push_back(v);
    }
    std::sort(all.begin(), all.end(), [&](uint32_t a, uint32_t b) { return t.alloc(a) > t.alloc(b); });
    total = static_cast<uint32_t>(all.size());
    for (uint32_t k = q.offset; k < all.size() && page.size() < limit; k++) page.push_back(all[k]);
  } else {
    const auto& list = t.filesSorted(q.sort);
    // name 列表是升序，其他是降序
    bool natAsc = q.sort == "name";
    if (q.asc == natAsc)
      for (uint32_t v : list) take(v);
    else
      for (auto it = list.rbegin(); it != list.rend(); ++it) take(*it);
  }

  JsonWriter w;
  w.beginObj();
  w.kv("total", total);
  w.key("items").beginArr();
  for (uint32_t v : page) {
    w.beginObj();
    nodeFields(w, t, cls, v);
    w.kv("dirPath", std::string_view(t.fullPath(t.parent(v))));
    w.endObj();
  }
  w.endArr();
  w.endObj();
  return std::move(w.out);
}

std::string jsonTypes(const Tree& t, uint32_t root, uint32_t limit) {
  auto st = t.extStats(root);
  JsonWriter w;
  w.beginObj();
  w.kv("total", static_cast<uint64_t>(st.size()));
  w.key("items").beginArr();
  for (size_t k = 0; k < st.size() && k < limit; k++) {
    const auto& e = st[k];
    w.beginObj();
    w.kv("ext", e.ext == 1 ? std::string_view("(none)") : std::string_view(t.extName(e.ext)));
    w.kv("size", e.size);
    w.kv("alloc", e.alloc);
    w.kv("count", e.count);
    w.endObj();
  }
  if (st.size() > limit) {
    ExtStat rest{0};
    for (size_t k = limit; k < st.size(); k++) {
      rest.size += st[k].size;
      rest.alloc += st[k].alloc;
      rest.count += st[k].count;
    }
    w.beginObj();
    w.kv("ext", "(other)");
    w.kv("size", rest.size);
    w.kv("alloc", rest.alloc);
    w.kv("count", rest.count);
    w.kv("kinds", static_cast<uint64_t>(st.size() - limit));
    w.endObj();
  }
  w.endArr();
  w.endObj();
  return std::move(w.out);
}

std::string jsonPath(const Tree& t, uint32_t id) {
  std::vector<uint32_t> chain;
  for (uint32_t v = id;; v = t.parent(v)) {
    chain.push_back(v);
    if (v == t.root()) break;
  }
  JsonWriter w;
  w.beginObj();
  w.kv("path", std::string_view(t.fullPath(id)));
  w.key("chain").beginArr();
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    w.beginObj();
    w.kv("id", *it);
    w.kv("name", *it == t.root() ? std::string_view(t.rootPath()) : t.name(*it));
    w.kv("dir", t.isDir(*it));
    w.endObj();
  }
  w.endArr();
  w.endObj();
  return std::move(w.out);
}

}  // namespace ds

namespace ds {

std::string jsonRule(const Rule& r, const RuleHits* hits) {
  JsonWriter w;
  w.beginObj();
  w.kv("id", std::string_view(r.id));
  w.kv("name", std::string_view(r.name));
  w.kv("kind", kindKey(r.kind));
  w.kv("pattern", std::string_view(r.pattern));
  w.kv("category", catKey(r.cat));
  w.kv("builtin", r.builtin);
  if (hits) {
    w.kv("alloc", hits->alloc);
    w.kv("files", hits->files);
    w.kv("dirs", hits->dirs);
  }
  w.endObj();
  return std::move(w.out);
}

std::string jsonRules(const Classification& c) {
  std::string o = "{\"ms\":" + std::to_string(c.ms) + ",\"rules\":[";
  for (size_t i = 0; i < c.rules.size(); i++) {
    if (i) o += ',';
    o += jsonRule(c.rules[i], i < c.hits.size() ? &c.hits[i] : nullptr);
  }
  o += "]}";
  return o;
}

std::string jsonExplain(const Tree& t, const Classification& c, uint32_t id) {
  JsonWriter w;
  w.beginObj();
  w.kv("id", id);
  w.kv("cat", catKey(c.cat[id]));
  uint16_t r = c.rule[id];
  if (r == Classification::kNoRule) {
    w.kv("basis", "none");
  } else if (r == Classification::kInferred) {
    w.kv("basis", "inferred");  // 目录无规则命中：按内容中占比最大的用途推断
  } else {
    w.kv("basis", "rule");
    w.key("rule").raw(jsonRule(c.rules[r], nullptr));
    w.kv("atId", c.at[id]);
    w.kv("atSelf", c.at[id] == id);
    w.kv("atPath", std::string_view(t.fullPath(c.at[id])));
  }
  w.endObj();
  return std::move(w.out);
}

bool parseRules(std::string_view body, std::vector<Rule>& out, std::string& err) {
  if (body.size() > 64 * 1024) { err = "请求体过大"; return false; }
  json::Value v;
  if (!json::Parser(body).parse(v, err)) return false;
  const json::Value* arr = v.type == json::Value::Array ? &v : v.get("rules");
  if (!arr || arr->type != json::Value::Array) { err = "需要规则数组"; return false; }
  if (arr->arr.size() > 500) { err = "规则过多（最多 500 条）"; return false; }
  out.clear();
  int seq = 0;
  for (const auto& it : arr->arr) {
    if (it.type != json::Value::Object) { err = "规则必须是对象"; return false; }
    Rule r;
    r.builtin = false;
    r.name = it.str("name");
    r.pattern = it.str("pattern");
    r.id = it.str("id");
    if (r.id.empty() || r.id.rfind("builtin:", 0) == 0) r.id = "custom:" + std::to_string(++seq);
    if (!kindFromKey(it.str("kind"), r.kind)) { err = "匹配方式无效：" + it.str("kind"); return false; }
    int cat = catFromKey(it.str("category"));
    if (cat < 0) { err = "用途无效：" + it.str("category"); return false; }
    r.cat = static_cast<uint8_t>(cat);
    if (auto e = validateRule(r); !e.empty()) { err = r.name + "：" + e; return false; }
    out.push_back(std::move(r));
  }
  return true;
}

}  // namespace ds
