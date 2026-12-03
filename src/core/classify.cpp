#include "classify.h"

#include "path.h"

#include <array>
#include <chrono>
#include <unordered_map>

namespace ds {

namespace {
const char* kCatKeys[CatCount] = {"personal", "devdeps", "build", "apps", "system", "cache", "ai", "vdisk", "other", "none"};

std::string lower(std::string_view s) {
  std::string o(s);
  Tree::lowerAscii(o);
  return o;
}

std::vector<std::string> split(std::string_view s, char sep) {
  std::vector<std::string> out;
  size_t b = 0;
  for (size_t i = 0; i <= s.size(); i++) {
    if (i == s.size() || s[i] == sep) {
      std::string part(s.substr(b, i - b));
      while (!part.empty() && part.front() == ' ') part.erase(part.begin());
      while (!part.empty() && part.back() == ' ') part.pop_back();
      if (!part.empty()) out.push_back(std::move(part));
      b = i + 1;
    }
  }
  return out;
}

// pathPrefix：段列表，每段是若干候选；空候选表示任意段（%USER% / *）
using Seg = std::vector<std::string>;
std::vector<Seg> compilePrefix(std::string_view pattern) {
  std::string p = lower(pattern);
  for (auto& c : p)
    if (c == '/' || c == '\\') c = kSep;  // 两种分隔符都接受
  if (p.size() >= 2 && p[1] == ':') p.erase(0, 2);  // 去掉盘符
  std::vector<Seg> segs;
  for (auto& s : split(p, kSep)) {
    if (s == "%user%" || s == "*") segs.push_back({});
    else segs.push_back(split(s, '|'));
  }
  return segs;
}

bool segMatch(const Seg& s, std::string_view name) {
  if (s.empty()) return true;
  for (auto& c : s)
    if (c == name) return true;
  return false;
}

struct SvHash {
  using is_transparent = void;
  size_t operator()(std::string_view s) const { return std::hash<std::string_view>{}(s); }
};
using Map = std::unordered_map<std::string, uint16_t, SvHash, std::equal_to<>>;
struct Source {
  Map dirName, ext;
  std::vector<std::pair<std::vector<Seg>, uint16_t>> prefix;
  std::vector<std::pair<std::string, uint16_t>> glob;
};

struct Inherit {
  uint16_t rule = Classification::kNoRule;
  uint32_t at = 0;
};
}  // namespace

const char* catKey(uint8_t c) { return c < CatCount ? kCatKeys[c] : "none"; }
int catFromKey(std::string_view k) {
  for (int i = 0; i < CatCount; i++)
    if (k == kCatKeys[i]) return i;
  return -1;
}
const char* kindKey(RuleKind k) {
  switch (k) {
    case RuleKind::DirName: return "dirName";
    case RuleKind::PathPrefix: return "pathPrefix";
    case RuleKind::Ext: return "ext";
    case RuleKind::NameGlob: return "nameGlob";
  }
  return "dirName";
}
bool kindFromKey(std::string_view k, RuleKind& out) {
  if (k == "dirName") out = RuleKind::DirName;
  else if (k == "pathPrefix") out = RuleKind::PathPrefix;
  else if (k == "ext") out = RuleKind::Ext;
  else if (k == "nameGlob") out = RuleKind::NameGlob;
  else return false;
  return true;
}

bool globMatch(std::string_view p, std::string_view s) {
  size_t pi = 0, si = 0, star = std::string_view::npos, mark = 0;
  while (si < s.size()) {
    if (pi < p.size() && (p[pi] == '?' || p[pi] == s[si])) { pi++; si++; }
    else if (pi < p.size() && p[pi] == '*') { star = pi++; mark = si; }
    else if (star != std::string_view::npos) { pi = star + 1; si = ++mark; }
    else return false;
  }
  while (pi < p.size() && p[pi] == '*') pi++;
  return pi == p.size();
}

std::string validateRule(const Rule& r) {
  if (r.name.empty() || r.name.size() > 80) return "规则名称为空或过长";
  if (r.pattern.empty() || r.pattern.size() > 400) return "匹配模式为空或过长";
  if (r.cat >= CatCount) return "用途无效";
  if (r.kind == RuleKind::PathPrefix && compilePrefix(r.pattern).empty()) return "路径前缀无效";
  for (unsigned char c : r.pattern)
    if (c < 0x20) return "匹配模式包含控制字符";
  return {};
}

std::vector<Rule> builtinRules() {
  struct B { const char* id; const char* name; RuleKind k; const char* pat; Cat c; };
  static const B kB[] = {
      {"dev-node", "Node.js 依赖", RuleKind::DirName, "node_modules|bower_components|.pnpm-store", CatDevDeps},
      {"dev-py", "Python 环境与依赖", RuleKind::DirName, ".venv|venv|site-packages|.tox|.conda", CatDevDeps},
      {"dev-vcpkg", "第三方依赖目录", RuleKind::DirName, "vcpkg_installed|third_party|vendor|Pods", CatDevDeps},
      {"build-out", "构建输出", RuleKind::DirName, "build|dist|target|obj|out|cmake-build-debug|cmake-build-release|.next|.nuxt", CatBuild},
      {"build-cache", "编译缓存", RuleKind::DirName, "__pycache__|.pytest_cache|.mypy_cache|.parcel-cache|.turbo|.ccache", CatBuild},
      {"build-obj", "编译中间文件", RuleKind::Ext, "obj|o|pdb|ilk|pch|ipch|tlog|lastbuildstate|idb", CatBuild},
      {"cache-app", "应用缓存", RuleKind::DirName, "Cache|Caches|Code Cache|GPUCache|ShaderCache|DawnCache|GrShaderCache|CacheStorage|INetCache|D3DSCache|.cache", CatCache},
      {"cache-ext", "临时文件", RuleKind::Ext, "tmp|temp|dmp|mdmp|etl|crdownload|part", CatCache},
      {"cache-glob", "Office 临时文件", RuleKind::NameGlob, "~$*", CatCache},
      {"ai-ext", "模型权重", RuleKind::Ext, "safetensors|gguf|ggml|ckpt|onnx|pt|pth|bin.index|h5|tflite|mlmodel|engine", CatAI},
      {"vdisk-ext", "虚拟磁盘与镜像", RuleKind::Ext, "vhd|vhdx|vmdk|vdi|qcow2|iso|img|wim|esd|avhdx", CatVDisk},
      {"other-git", "版本库数据", RuleKind::DirName, ".git|.svn|.hg", CatOther},
#ifdef _WIN32
      {"dev-pkg", "包管理器缓存", RuleKind::PathPrefix, "Users\\%USER%\\.m2|.gradle|.nuget|.cargo|go|.rustup|.npm|.yarn|scoop", CatDevDeps},
      {"cache-temp", "临时目录", RuleKind::PathPrefix, "Users\\%USER%\\AppData\\Local\\Temp", CatCache},
      {"cache-wtemp", "系统临时目录", RuleKind::PathPrefix, "Windows\\Temp", CatCache},
      {"ai-hf", "Hugging Face 缓存", RuleKind::PathPrefix, "Users\\%USER%\\.cache\\huggingface|torch|lm-studio", CatAI},
      {"ai-ollama", "Ollama 模型", RuleKind::PathPrefix, "Users\\%USER%\\.ollama", CatAI},
      {"vdisk-wsl", "WSL / Docker 数据", RuleKind::DirName, "wsl|docker-desktop|docker-desktop-data|Virtual Machines|Hyper-V", CatVDisk},
      {"personal-dirs", "个人文件夹", RuleKind::PathPrefix, "Users\\%USER%\\Documents|Pictures|Videos|Music|Desktop|Downloads|OneDrive|Saved Games", CatPersonal},
      {"apps-pf", "程序目录", RuleKind::PathPrefix, "Program Files|Program Files (x86)", CatApps},
      {"apps-user", "用户安装的程序", RuleKind::PathPrefix, "Users\\%USER%\\AppData\\Local\\Programs", CatApps},
      {"apps-pd", "程序数据", RuleKind::PathPrefix, "ProgramData", CatApps},
      {"apps-steam", "游戏库", RuleKind::DirName, "steamapps|SteamLibrary|Epic Games", CatApps},
      {"sys-win", "Windows 系统目录", RuleKind::PathPrefix, "Windows", CatSystem},
      {"sys-files", "系统文件", RuleKind::NameGlob, "pagefile.sys|hiberfil.sys|swapfile.sys|$mft|$mftmirr|$logfile|$volume|$attrdef|$bitmap|$boot|$badclus|$secure|$upcase", CatSystem},
      {"sys-svi", "系统还原与卷信息", RuleKind::PathPrefix, "System Volume Information|$Extend|Recovery|$WinREAgent|$Windows.~BT|$Windows.~WS", CatSystem},
      {"other-recycle", "回收站", RuleKind::PathPrefix, "$Recycle.Bin", CatOther},
#else
      {"dev-pkg", "包管理器缓存", RuleKind::PathPrefix, "home/%USER%/.m2|.gradle|.cargo|go|.rustup|.npm|.yarn|.pnpm-store|.nvm|.pyenv|.conda|miniconda3|anaconda3", CatDevDeps},
      {"cache-temp", "临时目录", RuleKind::PathPrefix, "tmp", CatCache},
      {"cache-var", "系统缓存与临时目录", RuleKind::PathPrefix, "var/cache|tmp", CatCache},
      {"ai-hf", "模型缓存", RuleKind::PathPrefix, "home/%USER%/.cache/huggingface|torch|lm-studio|modelscope", CatAI},
      {"ai-ollama", "Ollama 模型", RuleKind::PathPrefix, "home/%USER%/.ollama", CatAI},
      {"vdisk-docker", "Docker / 虚拟机数据", RuleKind::PathPrefix, "var/lib/docker|containerd|libvirt", CatVDisk},
      {"personal-dirs", "个人文件夹", RuleKind::PathPrefix, "home/%USER%/Documents|Pictures|Videos|Music|Desktop|Downloads|文档|图片|视频|音乐|桌面|下载", CatPersonal},
      {"apps-opt", "程序目录", RuleKind::PathPrefix, "opt|snap", CatApps},
      {"apps-user", "用户安装的程序", RuleKind::PathPrefix, "home/%USER%/.local/opt|bin", CatApps},
      {"apps-usrlocal", "本地安装的程序", RuleKind::PathPrefix, "usr/local", CatApps},
      {"sys-usr", "系统目录", RuleKind::PathPrefix, "usr|boot|etc|lib|lib32|lib64|libx32|bin|sbin|lost+found", CatSystem},
      {"sys-var", "系统数据与日志", RuleKind::PathPrefix, "var/lib|log", CatSystem},
      {"sys-files", "交换文件", RuleKind::NameGlob, "swapfile|swap.img", CatSystem},
      {"other-trash", "回收站", RuleKind::PathPrefix, "home/%USER%/.local/share/Trash", CatOther},
#endif
  };
  std::vector<Rule> out;
  for (auto& b : kB) {
    if (b.c == CatNone) continue;
    out.push_back({std::string("builtin:") + b.id, b.name, b.k, b.pat, static_cast<uint8_t>(b.c), true});
  }
  return out;
}

Classification classify(const Tree& t, std::vector<Rule> rules) {
  auto t0 = std::chrono::steady_clock::now();
  Classification c;
  c.rules = std::move(rules);
  const uint32_t n = t.size();
  c.cat.assign(n, CatNone);
  c.rule.assign(n, Classification::kNoRule);
  c.at.assign(n, 0);
  c.hits.assign(c.rules.size(), {});
  if (!n) return c;

  // 编译规则：src 0 = 自定义，1 = 内置
  Source src[2];
  for (uint16_t i = 0; i < c.rules.size(); i++) {
    const Rule& r = c.rules[i];
    Source& s = src[r.builtin ? 1 : 0];
    switch (r.kind) {
      case RuleKind::DirName:
        for (auto& p : split(lower(r.pattern), '|')) s.dirName.emplace(p, i);
        break;
      case RuleKind::Ext:
        for (auto p : split(lower(r.pattern), '|')) {
          if (!p.empty() && p[0] == '.') p.erase(0, 1);
          s.ext.emplace(p, i);
        }
        break;
      case RuleKind::NameGlob:
        for (auto& p : split(lower(r.pattern), '|')) s.glob.push_back({p, i});
        break;
      case RuleKind::PathPrefix:
        s.prefix.push_back({compilePrefix(r.pattern), i});
        break;
    }
  }

  // 扫描根相对卷根的路径段
  std::vector<std::string> rootSegs;
  {
    std::string rp = lower(t.rootPath());
    if (rp.size() >= 2 && rp[1] == ':') rp.erase(0, 2);
    rootSegs = split(rp, kSep);
  }
  std::vector<std::string_view> segs(rootSegs.begin(), rootSegs.end());

  auto dirOwn = [&](int s, std::string_view nameLower, bool isRoot) -> int {
    // 目录名
    if (isRoot) {
      for (auto it = segs.rbegin(); it != segs.rend(); ++it)
        if (auto f = src[s].dirName.find(*it); f != src[s].dirName.end()) return f->second;
    } else if (auto f = src[s].dirName.find(nameLower); f != src[s].dirName.end()) {
      return f->second;
    }
    // 路径前缀：普通目录要求层级相等；扫描根允许“根在规则路径之下”
    for (auto& [pat, id] : src[s].prefix) {
      if (isRoot ? pat.size() > segs.size() : pat.size() != segs.size()) continue;
      bool ok = true;
      for (size_t k = 0; k < pat.size() && ok; k++) ok = segMatch(pat[k], segs[k]);
      if (ok) return id;
    }
    return -1;
  };
  auto fileOwn = [&](int s, std::string_view nameLower) -> int {
    auto e = extOf(nameLower);
    if (!e.empty())
      if (auto f = src[s].ext.find(e); f != src[s].ext.end()) return f->second;
    for (auto& [g, id] : src[s].glob)
      if (globMatch(g, nameLower)) return id;
    return -1;
  };

  struct Frame {
    uint32_t node, end;
    Inherit in[2];
    bool pushedSeg;
  };
  std::vector<Frame> st;
  const uint32_t root = t.root();

  // 目录内容推断：每个目录一组 10 个用途的容量（只为目录分配）
  std::vector<uint32_t> slot(n, 0xFFFFFFFFu);
  uint32_t ndirs = 0;
  for (uint32_t i = 0; i < n; i++)
    if (t.isDir(i)) slot[i] = ndirs++;
  std::vector<std::array<uint64_t, CatCount>> acc(ndirs);
  for (auto& a : acc) a.fill(0);

  for (uint32_t p = t.pre(root); p < t.end(root); p++) {
    uint32_t v = t.atPre(p);
    while (!st.empty() && p >= st.back().end) {
      if (st.back().pushedSeg) segs.pop_back();
      st.pop_back();
    }
    Inherit in[2];
    if (!st.empty()) { in[0] = st.back().in[0]; in[1] = st.back().in[1]; }
    auto name = t.nameLower(v);

    if (t.isDir(v)) {
      bool isRoot = v == root;
      if (!isRoot) segs.push_back(name);
      for (int s = 0; s < 2; s++) {
        int r = dirOwn(s, name, isRoot);
        if (r >= 0) {
          in[s] = {static_cast<uint16_t>(r), v};
          c.hits[r].dirs++;
        }
      }
      const Inherit& eff = in[0].rule != Classification::kNoRule ? in[0] : in[1];
      if (eff.rule != Classification::kNoRule) {
        c.rule[v] = eff.rule;
        c.at[v] = eff.at;
        c.cat[v] = c.rules[eff.rule].cat;
      } else {
        c.rule[v] = Classification::kInferred;
        c.at[v] = v;
      }
      st.push_back({v, t.end(v), {in[0], in[1]}, !isRoot});
    } else {
      int r = fileOwn(0, name);
      uint32_t at = v;
      if (r < 0 && in[0].rule != Classification::kNoRule) { r = in[0].rule; at = in[0].at; }
      if (r < 0) { r = fileOwn(1, name); at = v; }
      if (r < 0 && in[1].rule != Classification::kNoRule) { r = in[1].rule; at = in[1].at; }
      if (r >= 0) {
        c.rule[v] = static_cast<uint16_t>(r);
        c.at[v] = at;
        c.cat[v] = c.rules[r].cat;
        if (!(t.flags(v) & kLinkDup)) {
          c.hits[r].alloc += t.alloc(v);
          c.hits[r].files++;
        }
      } else {
        c.at[v] = v;
      }
    }
  }

  // 目录推断：逆前序把每个节点的容量累加到父目录的用途桶
  for (uint32_t p = t.end(root); p-- > t.pre(root);) {
    uint32_t v = t.atPre(p);
    if (v != root) {
      auto& pa = acc[slot[t.parent(v)]];
      if (t.isDir(v)) {
        const auto& me = acc[slot[v]];
        for (int k = 0; k < CatCount; k++) pa[k] += me[k];
      } else if (!(t.flags(v) & kLinkDup)) {
        pa[c.cat[v]] += t.alloc(v);
      }
    }
    if (t.isDir(v) && c.rule[v] == Classification::kInferred) {
      const auto& me = acc[slot[v]];
      int best = CatNone;
      uint64_t bv = 0;
      for (int k = 0; k < CatCount; k++)
        if (me[k] > bv) { bv = me[k]; best = k; }
      c.cat[v] = static_cast<uint8_t>(best);
    }
  }
  c.ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
  return c;
}

}  // namespace ds
