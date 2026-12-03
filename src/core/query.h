// 只读查询：输入 Tree（及可选的用途分类），输出 JSON 字符串。
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "classify.h"
#include "tree.h"
#include "path.h"

namespace ds {

struct FileQuery {
  uint32_t root = 0;
  std::string sort = "alloc";  // alloc | size | name | mtime
  bool asc = false;
  std::string ext;             // 扩展名（小写）；"(none)" 表示无扩展名
  uint64_t minSize = 0;
  std::string q;               // 文件名子串（不区分 ASCII 大小写）
  bool dirs = false;           // true 时查目录而非文件（仅支持 q 搜索）
  int cat = -1;                // 用途筛选
  int age = -1;                // 年龄分桶筛选
  int sizeBucket = -1;         // 大小分桶筛选
  int64_t now = 0;             // 年龄分桶的参考时间（FILETIME）
  uint32_t offset = 0, limit = 200;
};

int64_t filetimeToUnixMs(int64_t ft);

// cls 可为空（尚未分类时不输出 cat 字段）
std::string jsonChildren(const Tree& t, const Classification* cls, uint32_t id, uint32_t offset, uint32_t limit);
std::string jsonTreemap(const Tree& t, const Classification* cls, uint32_t root, uint32_t maxNodes, int64_t now);
std::string jsonFiles(const Tree& t, const Classification* cls, const FileQuery& q);
std::string jsonTypes(const Tree& t, uint32_t root, uint32_t limit);
std::string jsonPath(const Tree& t, uint32_t id);
std::string jsonNode(const Tree& t, const Classification* cls, uint32_t id);

// 分类依据：用途、规则、命中位置
std::string jsonExplain(const Tree& t, const Classification& c, uint32_t id);
// 规则列表（含每条规则的命中统计）
std::string jsonRules(const Classification& c);
std::string jsonRule(const Rule& r, const RuleHits* hits);
// 解析自定义规则数组；失败返回 false 并给出原因。生成的规则 builtin = false。
bool parseRules(std::string_view body, std::vector<Rule>& out, std::string& err);

// CSV：按前序遍历子树，逐块回调输出（UTF-8）
template <class Sink>
void writeCsv(const Tree& t, uint32_t root, bool dirsOnly, Sink&& sink);

}  // namespace ds

#include "query_csv.inl"
