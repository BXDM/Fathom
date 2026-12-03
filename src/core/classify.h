// 文件用途分类引擎：基于规则、可解释（每个节点记录命中的规则与命中位置）、可自定义。
// 分类只描述“用途”，从不判定为可删除的垃圾文件；无规则命中的文件归为“未分类”。
#pragma once
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "tree.h"

namespace ds {

enum Cat : uint8_t {
  CatPersonal, CatDevDeps, CatBuild, CatApps, CatSystem, CatCache, CatAI, CatVDisk, CatOther, CatNone, CatCount
};
const char* catKey(uint8_t c);         // "personal" ...
int catFromKey(std::string_view k);    // -1 = 无效

enum class RuleKind : uint8_t { DirName, PathPrefix, Ext, NameGlob };
const char* kindKey(RuleKind k);       // "dirName" | "pathPrefix" | "ext" | "nameGlob"
bool kindFromKey(std::string_view k, RuleKind& out);

// pattern 用 | 分隔多个候选；pathPrefix 用 \ 分段（相对卷根），段内可用 | 候选、%USER% 或 * 匹配任意一段；
// ext 不含点；nameGlob 支持 * 和 ?。匹配一律不区分 ASCII 大小写。
struct Rule {
  std::string id;
  std::string name;
  RuleKind kind = RuleKind::DirName;
  std::string pattern;
  uint8_t cat = CatNone;
  bool builtin = false;
};

std::vector<Rule> builtinRules();
std::string validateRule(const Rule& r);  // 空串 = 合法

struct RuleHits {
  uint64_t alloc = 0, files = 0, dirs = 0;
};

struct Classification {
  static constexpr uint16_t kNoRule = 0xFFFF;    // 无规则命中
  static constexpr uint16_t kInferred = 0xFFFE;  // 目录：按内容推断（占比最大的用途）
  std::vector<Rule> rules;                       // 下标 = 规则号
  std::vector<uint8_t> cat;                      // 每个节点的用途
  std::vector<uint16_t> rule;                    // 每个节点的依据规则
  std::vector<uint32_t> at;                      // 规则命中所在节点（目录规则为祖先目录；文件规则为自身）
  std::vector<RuleHits> hits;                    // 每条规则覆盖的文件容量/个数、直接命中的目录数
  uint64_t ms = 0;
};

// custom 在前、内置在后都可以；优先级：自定义 > 内置；同一来源内 文件级（ext/nameGlob）> 目录级（继承最近的祖先）。
Classification classify(const Tree& t, std::vector<Rule> rules);

bool globMatch(std::string_view pat, std::string_view s);  // 已小写

}  // namespace ds
