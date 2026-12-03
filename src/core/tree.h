// 扫描结果的内存模型：SoA 连续数组 + CSR 子节点 + 前序区间。与平台无关，有单测。
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>
#include <mutex>

#include "../scan/record.h"

namespace ds {

struct ExtStat {
  uint32_t ext;
  uint64_t size = 0, alloc = 0;
  uint64_t count = 0;
};

class Tree {
 public:
  // 从扫描批次构建：修复孤儿/环、聚合、排序、建索引。batch 会被移动消费。
  static Tree build(ScanBatch&& batch);

  uint32_t size() const { return n_; }
  uint32_t root() const { return root_; }
  const std::string& rootPath() const { return rootPath_; }
  const std::string& engine() const { return engine_; }

  bool isDir(uint32_t i) const { return flags_[i] & kDir; }
  uint8_t flags(uint32_t i) const { return flags_[i]; }
  uint32_t parent(uint32_t i) const { return parent_[i]; }
  std::string_view name(uint32_t i) const { return {names_.data() + nameOff_[i], nameLen_[i]}; }
  std::string_view nameLower(uint32_t i) const { return {lower_.data() + nameOff_[i], nameLen_[i]}; }
  uint64_t bytes(uint32_t i) const { return size_[i]; }
  uint64_t alloc(uint32_t i) const { return alloc_[i]; }
  int64_t mtime(uint32_t i) const { return mtime_[i]; }
  uint32_t attrs(uint32_t i) const { return attrs_[i]; }
  uint32_t fileCount(uint32_t i) const { return files_[i]; }
  uint32_t dirCount(uint32_t i) const { return dirs_[i]; }
  uint32_t ext(uint32_t i) const { return ext_[i]; }
  const std::string& extName(uint32_t e) const { return extNames_[e]; }
  uint32_t extCount() const { return static_cast<uint32_t>(extNames_.size()); }

  // 子节点（已按实际占用降序）
  const uint32_t* childBegin(uint32_t i) const { return children_.data() + childStart_[i]; }
  uint32_t childCount(uint32_t i) const { return childStart_[i + 1] - childStart_[i]; }

  // 前序：节点 v 在 i 的子树中 <=> pre(i) <= pre(v) < end(i)
  uint32_t pre(uint32_t i) const { return pre_[i]; }
  uint32_t end(uint32_t i) const { return end_[i]; }
  uint32_t atPre(uint32_t p) const { return order_[p]; }
  bool inSubtree(uint32_t v, uint32_t root) const { return pre_[v] >= pre_[root] && pre_[v] < end_[root]; }

  // 全部文件按实际占用降序（size 字段并列时按逻辑大小）
  const std::vector<uint32_t>& filesByAlloc() const { return byAlloc_; }
  // 按需构建并缓存的其他排序：key = "name" | "mtime" | "size"
  const std::vector<uint32_t>& filesSorted(std::string_view key) const;

  std::vector<ExtStat> extStats(uint32_t root) const;
  std::string fullPath(uint32_t i) const;
  // UTF-8 小写化（仅 ASCII），供搜索
  static void lowerAscii(std::string& s);

  uint64_t scanMs = 0;

 private:
  uint32_t n_ = 0, root_ = 0;
  std::string rootPath_, engine_;
  std::vector<uint32_t> parent_, nameOff_, attrs_, files_, dirs_, ext_;
  std::vector<uint16_t> nameLen_;
  std::vector<uint8_t> flags_;
  std::vector<uint64_t> size_, alloc_;
  std::vector<int64_t> mtime_;
  std::string names_, lower_;
  std::vector<uint32_t> childStart_, children_;
  std::vector<uint32_t> pre_, end_, order_;
  std::vector<uint32_t> byAlloc_;
  std::vector<std::string> extNames_;
  std::vector<ExtStat> rootExt_;

  mutable std::mutex sortMu_;
  mutable std::vector<uint32_t> byName_, byMtime_, bySize_;

 public:
  Tree() = default;
  Tree(Tree&& o) noexcept { *this = std::move(o); }
  Tree& operator=(Tree&& o) noexcept;
};

// 文件扩展名（小写，不含点）；无扩展名返回空
std::string_view extOf(std::string_view name);

}  // namespace ds
