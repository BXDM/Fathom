#include "tree.h"

#include "path.h"

#include <algorithm>
#include <unordered_map>

namespace ds {

Tree& Tree::operator=(Tree&& o) noexcept {
  n_ = o.n_;
  root_ = o.root_;
  rootPath_ = std::move(o.rootPath_);
  engine_ = std::move(o.engine_);
  parent_ = std::move(o.parent_);
  nameOff_ = std::move(o.nameOff_);
  attrs_ = std::move(o.attrs_);
  files_ = std::move(o.files_);
  dirs_ = std::move(o.dirs_);
  ext_ = std::move(o.ext_);
  nameLen_ = std::move(o.nameLen_);
  flags_ = std::move(o.flags_);
  size_ = std::move(o.size_);
  alloc_ = std::move(o.alloc_);
  mtime_ = std::move(o.mtime_);
  names_ = std::move(o.names_);
  lower_ = std::move(o.lower_);
  childStart_ = std::move(o.childStart_);
  children_ = std::move(o.children_);
  pre_ = std::move(o.pre_);
  end_ = std::move(o.end_);
  order_ = std::move(o.order_);
  byAlloc_ = std::move(o.byAlloc_);
  extNames_ = std::move(o.extNames_);
  rootExt_ = std::move(o.rootExt_);
  byName_ = std::move(o.byName_);
  byMtime_ = std::move(o.byMtime_);
  bySize_ = std::move(o.bySize_);
  scanMs = o.scanMs;
  return *this;
}

std::string_view extOf(std::string_view name) {
  auto dot = name.rfind('.');
  if (dot == std::string_view::npos || dot == 0 || dot + 1 >= name.size()) return {};
  auto e = name.substr(dot + 1);
  if (e.size() > 16) return {};  // 过长的“扩展名”多半是文件名的一部分
  return e;
}

void Tree::lowerAscii(std::string& s) {
  for (auto& c : s)
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
}

namespace {

// 迭代 DFS 计算前序；返回访问到的节点数
uint32_t computePreorder(uint32_t n, uint32_t root, const std::vector<uint32_t>& cs,
                         const std::vector<uint32_t>& ch, std::vector<uint32_t>& pre,
                         std::vector<uint32_t>& end, std::vector<uint32_t>& order) {
  constexpr uint32_t kNone = 0xFFFFFFFFu;
  pre.assign(n, kNone);
  end.assign(n, 0);
  order.clear();
  order.reserve(n);
  struct Frame { uint32_t node, next; };
  std::vector<Frame> st;
  st.push_back({root, cs[root]});
  pre[root] = 0;
  order.push_back(root);
  while (!st.empty()) {
    auto& f = st.back();
    if (f.next < cs[f.node + 1]) {
      uint32_t c = ch[f.next++];
      if (pre[c] != kNone) continue;  // 防御：不应出现
      pre[c] = static_cast<uint32_t>(order.size());
      order.push_back(c);
      st.push_back({c, cs[c]});
    } else {
      end[f.node] = static_cast<uint32_t>(order.size());
      st.pop_back();
    }
  }
  return static_cast<uint32_t>(order.size());
}

void buildCsr(uint32_t n, uint32_t root, const std::vector<uint32_t>& parent,
              std::vector<uint32_t>& cs, std::vector<uint32_t>& ch) {
  cs.assign(n + 1, 0);
  for (uint32_t i = 0; i < n; i++)
    if (i != root) cs[parent[i] + 1]++;
  for (uint32_t i = 0; i < n; i++) cs[i + 1] += cs[i];
  ch.assign(n ? n - 1 : 0, 0);
  std::vector<uint32_t> fill(cs.begin(), cs.end() - 1);
  for (uint32_t i = 0; i < n; i++)
    if (i != root) ch[fill[parent[i]]++] = i;
}

}  // namespace

Tree Tree::build(ScanBatch&& b) {
  Tree t;
  const uint32_t n = static_cast<uint32_t>(b.recs.size());
  t.n_ = n;
  t.root_ = b.root;
  t.rootPath_ = std::move(b.rootPath);
  t.engine_ = std::move(b.engine);
  t.names_ = std::move(b.names);
  t.lower_ = t.names_;
  lowerAscii(t.lower_);

  t.parent_.resize(n);
  t.nameOff_.resize(n);
  t.nameLen_.resize(n);
  t.flags_.resize(n);
  t.attrs_.resize(n);
  t.size_.resize(n);
  t.alloc_.resize(n);
  t.mtime_.resize(n);
  t.files_.assign(n, 0);
  t.dirs_.assign(n, 0);
  t.ext_.assign(n, 0);
  for (uint32_t i = 0; i < n; i++) {
    const auto& r = b.recs[i];
    t.nameOff_[i] = r.nameOff;
    t.nameLen_[i] = r.nameLen;
    t.flags_[i] = r.flags;
    t.attrs_[i] = r.attrs;
    t.size_[i] = r.size;
    t.alloc_[i] = r.alloc;
    t.mtime_[i] = r.mtime;
    uint32_t p = r.parent;
    // 父节点必须存在且是目录，否则挂到根下
    if (i == t.root_) p = i;
    else if (p >= n || p == i || !(b.recs[p].flags & kDir)) p = t.root_;
    t.parent_[i] = p;
  }
  b.recs = {};
  if (n == 0) return t;
  t.flags_[t.root_] |= kDir;

  // CSR + 前序；有环时把未访问到的节点挂到根下重来（每轮至少断开一个环）
  for (int iter = 0; iter < 64; iter++) {
    buildCsr(n, t.root_, t.parent_, t.childStart_, t.children_);
    uint32_t seen = computePreorder(n, t.root_, t.childStart_, t.children_, t.pre_, t.end_, t.order_);
    if (seen == n) break;
    for (uint32_t i = 0; i < n; i++)
      if (t.pre_[i] == 0xFFFFFFFFu) t.parent_[i] = t.root_;
  }

  // 自底向上聚合（逆前序）
  for (uint32_t i = 0; i < n; i++) {
    if (t.isDir(i)) t.dirs_[i] = (i == t.root_) ? 0 : 1;
    else t.files_[i] = 1;
  }
  for (uint32_t k = n; k-- > 1;) {
    uint32_t v = t.order_[k];
    uint32_t p = t.parent_[v];
    if (!(t.flags_[v] & kLinkDup)) {
      t.size_[p] += t.size_[v];
      t.alloc_[p] += t.alloc_[v];
    }
    t.files_[p] += t.files_[v];
    t.dirs_[p] += t.dirs_[v];
  }

  // 子节点按实际占用降序
  for (uint32_t i = 0; i < n; i++) {
    auto* b0 = t.children_.data() + t.childStart_[i];
    auto* b1 = t.children_.data() + t.childStart_[i + 1];
    if (b1 - b0 > 1)
      std::sort(b0, b1, [&](uint32_t a, uint32_t c) {
        if (t.alloc_[a] != t.alloc_[c]) return t.alloc_[a] > t.alloc_[c];
        return t.size_[a] > t.size_[c];
      });
  }

  // 扩展名
  std::unordered_map<std::string_view, uint32_t> extIdx;
  t.extNames_.push_back("");  // 0 = 目录
  t.extNames_.push_back("");  // 1 = 无扩展名
  for (uint32_t i = 0; i < n; i++) {
    if (t.isDir(i)) continue;
    auto e = extOf(t.nameLower(i));
    if (e.empty()) { t.ext_[i] = 1; continue; }
    auto it = extIdx.find(e);
    if (it == extIdx.end()) {
      uint32_t id = static_cast<uint32_t>(t.extNames_.size());
      t.extNames_.emplace_back(e);
      it = extIdx.emplace(e, id).first;
    }
    t.ext_[i] = it->second;
  }

  // 文件按实际占用排序
  t.byAlloc_.reserve(t.files_[t.root_]);
  for (uint32_t i = 0; i < n; i++)
    if (!t.isDir(i)) t.byAlloc_.push_back(i);
  std::sort(t.byAlloc_.begin(), t.byAlloc_.end(), [&](uint32_t a, uint32_t c) {
    if (t.alloc_[a] != t.alloc_[c]) return t.alloc_[a] > t.alloc_[c];
    if (t.size_[a] != t.size_[c]) return t.size_[a] > t.size_[c];
    return a < c;
  });

  t.rootExt_ = t.extStats(t.root_);
  return t;
}

const std::vector<uint32_t>& Tree::filesSorted(std::string_view key) const {
  if (key == "alloc" || key.empty()) return byAlloc_;
  std::lock_guard lk(sortMu_);
  std::vector<uint32_t>* v;
  if (key == "name") v = &byName_;
  else if (key == "mtime") v = &byMtime_;
  else if (key == "size") v = &bySize_;
  else return byAlloc_;
  if (v->empty() && !byAlloc_.empty()) {
    *v = byAlloc_;
    if (key == "name")
      std::stable_sort(v->begin(), v->end(), [&](uint32_t a, uint32_t b) { return nameLower(a) < nameLower(b); });
    else if (key == "mtime")
      std::stable_sort(v->begin(), v->end(), [&](uint32_t a, uint32_t b) { return mtime_[a] > mtime_[b]; });
    else
      std::stable_sort(v->begin(), v->end(), [&](uint32_t a, uint32_t b) { return size_[a] > size_[b]; });
  }
  return *v;
}

std::vector<ExtStat> Tree::extStats(uint32_t root) const {
  if (root == root_ && !rootExt_.empty()) return rootExt_;
  std::vector<ExtStat> acc(extNames_.size());
  for (uint32_t e = 0; e < acc.size(); e++) acc[e].ext = e;
  for (uint32_t p = pre_[root]; p < end_[root]; p++) {
    uint32_t v = order_[p];
    if (isDir(v) || (flags_[v] & kLinkDup)) continue;
    auto& a = acc[ext_[v]];
    a.size += size_[v];
    a.alloc += alloc_[v];
    a.count++;
  }
  std::vector<ExtStat> out;
  for (auto& a : acc)
    if (a.count) out.push_back(a);
  std::sort(out.begin(), out.end(), [](const ExtStat& a, const ExtStat& b) {
    if (a.alloc != b.alloc) return a.alloc > b.alloc;
    return a.size > b.size;
  });
  return out;
}

std::string Tree::fullPath(uint32_t i) const {
  std::vector<uint32_t> chain;
  for (uint32_t v = i; v != root_; v = parent_[v]) chain.push_back(v);
  std::string s = rootPath_;
  for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
    if (!s.empty() && s.back() != kSep) s += kSep;
    s.append(name(*it));
  }
  return s;
}

}  // namespace ds
