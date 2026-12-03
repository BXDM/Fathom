// 核心逻辑单测：MFT 记录解析、runlist、树构建/聚合/前序区间、查询、CSV。
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../src/core/analysis.h"
#include "../src/core/classify.h"
#include "../src/core/json.h"
#include "../src/core/json_parse.h"
#include "../src/core/query.h"
#include "../src/core/tree.h"
#include "../src/scan/ntfs_parse.h"

using namespace ds;

// 测试数据按 Windows 写；Linux 上卷根是 "/"、分隔符是 "/"，Windows 专属目录换成对应的 Linux 目录
#ifdef _WIN32
#define ROOT "C:\\"
#define S "\\"
#define USERS "Users"
#define SYSDIR "Windows"
#define SYSSUB "System32"
#define SWAPFILE "pagefile.sys"
#else
#define ROOT "/"
#define S "/"
#define USERS "home"
#define SYSDIR "usr"
#define SYSSUB "lib"
#define SWAPFILE "swapfile"
#endif

static int g_fail = 0, g_pass = 0;
#define CHECK(c)                                                         \
  do {                                                                   \
    if (c) g_pass++;                                                     \
    else { g_fail++; std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } \
  } while (0)

// ---------- 合成 FILE 记录 ----------
struct RecBuilder {
  std::vector<uint8_t> b;
  uint32_t off;
  static constexpr uint32_t kSize = 1024, kSector = 512;
  RecBuilder(uint16_t flags, uint64_t baseRef = 0, uint16_t seq = 1) : b(kSize, 0) {
    std::memcpy(b.data(), "FILE", 4);
    put16(4, 48);  // usa offset
    put16(6, 3);   // usa count: 1 + 1024/512
    put16(16, seq);
    put16(20, 56);  // first attr
    put16(22, flags);
    put64(32, baseRef);
    off = 56;
  }
  void put16(size_t o, uint16_t v) { std::memcpy(&b[o], &v, 2); }
  void put32(size_t o, uint32_t v) { std::memcpy(&b[o], &v, 4); }
  void put64(size_t o, uint64_t v) { std::memcpy(&b[o], &v, 8); }
  void resident(uint32_t type, const std::vector<uint8_t>& val, const std::u16string& name = u"") {
    uint32_t nameOff = 24, valOff = (nameOff + name.size() * 2 + 7) & ~7u;
    uint32_t len = (valOff + val.size() + 7) & ~7u;
    put32(off, type);
    put32(off + 4, len);
    b[off + 8] = 0;
    b[off + 9] = static_cast<uint8_t>(name.size());
    put16(off + 10, nameOff);
    put32(off + 16, static_cast<uint32_t>(val.size()));
    put16(off + 20, valOff);
    std::memcpy(&b[off + nameOff], name.data(), name.size() * 2);
    std::memcpy(&b[off + valOff], val.data(), val.size());
    off += len;
  }
  void nonResident(uint32_t type, uint64_t lowVcn, uint64_t alloc, uint64_t real, const std::vector<uint8_t>& runs,
                   uint16_t aflags = 0, uint64_t compressed = 0, const std::u16string& name = u"") {
    bool comp = aflags & 0x8001;
    uint32_t hdr = comp ? 72 : 64;
    uint32_t nameOff = hdr, runOff = (nameOff + name.size() * 2 + 7) & ~7u;
    uint32_t len = (runOff + runs.size() + 1 + 7) & ~7u;
    put32(off, type);
    put32(off + 4, len);
    b[off + 8] = 1;
    b[off + 9] = static_cast<uint8_t>(name.size());
    put16(off + 10, nameOff);
    put16(off + 12, aflags);
    put64(off + 16, lowVcn);
    put16(off + 32, runOff);
    put16(off + 34, comp ? 4 : 0);
    put64(off + 40, alloc);
    put64(off + 48, real);
    put64(off + 56, real);
    if (comp) put64(off + 64, compressed);
    std::memcpy(&b[off + nameOff], name.data(), name.size() * 2);
    std::memcpy(&b[off + runOff], runs.data(), runs.size());
    off += len;
  }
  void si(int64_t mtime, uint32_t attrs) {
    std::vector<uint8_t> v(48, 0);
    std::memcpy(&v[8], &mtime, 8);
    std::memcpy(&v[32], &attrs, 4);
    resident(0x10, v);
  }
  void fileName(uint64_t parentRef, const std::u16string& name, uint8_t ns) {
    std::vector<uint8_t> v(66 + name.size() * 2, 0);
    std::memcpy(&v[0], &parentRef, 8);
    v[64] = static_cast<uint8_t>(name.size());
    v[65] = ns;
    std::memcpy(&v[66], name.data(), name.size() * 2);
    resident(0x30, v);
  }
  // 结束标记 + 写入 USA（模拟磁盘上的形态）
  std::vector<uint8_t> finish() {
    put32(off, 0xFFFFFFFFu);
    put32(24, off + 8);
    uint16_t usn = 0x1234;
    put16(48, usn);
    for (int i = 1; i <= 2; i++) {
      size_t tail = i * kSector - 2;
      std::memcpy(&b[48 + i * 2], &b[tail], 2);  // 保存原值
      put16(tail, usn);
    }
    return b;
  }
};

static void testRunlist() {
  using namespace ntfs;
  // 0x21: 1 字节长度, 2 字节偏移；长度 0x18, LCN 0x5634
  // 0x11: 长度 0x10, 偏移 -0x10（符号扩展）；0x01: 稀疏 8 簇
  std::vector<uint8_t> r = {0x21, 0x18, 0x34, 0x56, 0x11, 0x10, 0xF0, 0x01, 0x08, 0x00};
  std::vector<Extent> ex;
  CHECK(decodeRunlist(r.data(), r.data() + r.size(), ex));
  CHECK(ex.size() == 3);
  CHECK(ex[0].lcn == 0x5634 && ex[0].len == 0x18);
  CHECK(ex[1].lcn == 0x5634 - 0x10 && ex[1].len == 0x10);
  CHECK(ex[2].lcn == -1 && ex[2].len == 8);
  std::vector<uint8_t> bad = {0x31, 0x01, 0x00};
  ex.clear();
  CHECK(!decodeRunlist(bad.data(), bad.data() + bad.size(), ex));
}

static void testRecord() {
  using namespace ntfs;
  RecBuilder rb(1);  // 在用的文件
  rb.si(132000000000000000LL, 0x20);
  rb.fileName((uint64_t(3) << 48) | 5, u"PROGRA~1.TXT", 2);
  rb.fileName((uint64_t(3) << 48) | 5, u"Program notes.txt", 1);
  rb.nonResident(0x80, 0, 8192, 5000, {0x11, 0x02, 0x10});
  rb.nonResident(0x80, 0, 4096, 100, {0x11, 0x01, 0x20}, 0, 0, u"Zone.Identifier");
  auto rec = rb.finish();
  // 撕裂写检测：改坏一个扇区尾
  auto broken = rec;
  broken[1022] ^= 0xFF;
  CHECK(!applyFixup(broken.data(), 1024, 512));
  CHECK(applyFixup(rec.data(), 1024, 512));
  Parsed p;
  CHECK(parseRecord(rec.data(), 1024, p));
  CHECK(p.inUse && !p.isDir);
  CHECK(p.hasSI && p.attrs == 0x20 && p.mtime == 132000000000000000LL);
  CHECK(p.names.size() == 2);
  CHECK(p.names[1].ns == 1 && p.names[1].len == 17);
  CHECK((p.names[1].parentRef & 0xFFFFFFFFFFFFull) == 5);
  CHECK(p.hasData && p.dataSize == 5000 && p.dataClusters == 2);
  CHECK(p.extraClusters == 1);  // ADS 计入实际占用

  // 稀疏：只算有物理簇的 run（2 簇实际 + 0x3E 簇稀疏）
  RecBuilder sb(1);
  sb.fileName(5, u"sparse.bin", 1);
  sb.nonResident(0x80, 0, 1 << 30, 1 << 30, {0x11, 0x02, 0x10, 0x01, 0x3E}, 0x8000, 8192);
  auto srec = sb.finish();
  CHECK(applyFixup(srec.data(), 1024, 512));
  CHECK(parseRecord(srec.data(), 1024, p));
  CHECK(p.dataSize == (1u << 30) && p.dataClusters == 2 && p.dataSparse);

  // $BadClus:$Bad 形态：头里声明整卷大小、无稀疏标记，但 runlist 全是稀疏 → 占用 0
  RecBuilder bb(1);
  bb.fileName(5, u"$BadClus", 3);
  bb.resident(0x80, {});
  bb.nonResident(0x80, 0, 4096ull << 30, 0, {0x04, 0x00, 0x00, 0x00, 0x40}, 0, 0, u"$Bad");
  auto brec = bb.finish();
  CHECK(applyFixup(brec.data(), 1024, 512));
  CHECK(parseRecord(brec.data(), 1024, p));
  CHECK(p.dataClusters == 0 && p.extraClusters == 0);

  // 后续片段（lowVcn > 0）只贡献簇数，不覆盖大小
  RecBuilder fb(1, 0x77);
  fb.nonResident(0x80, 0x100, 0, 0, {0x11, 0x05, 0x20});
  auto frec = fb.finish();
  CHECK(applyFixup(frec.data(), 1024, 512));
  CHECK(parseRecord(frec.data(), 1024, p));
  CHECK(!p.hasData && p.dataClusters == 5 && p.baseRef == 0x77);

  // 常驻小文件：实际占用 0
  RecBuilder tb(1);
  tb.fileName(5, u"tiny.txt", 3);
  tb.resident(0x80, std::vector<uint8_t>(37, 'x'));
  auto trec = tb.finish();
  CHECK(applyFixup(trec.data(), 1024, 512));
  CHECK(parseRecord(trec.data(), 1024, p));
  CHECK(p.hasData && p.dataSize == 37 && p.dataClusters == 0);

  // 目录 + 索引分配；扩展记录
  RecBuilder db(3, 0x1234);
  db.nonResident(0xA0, 0, 16384, 16384, {0x11, 0x04, 0x30}, 0, 0, u"$I30");
  auto drec = db.finish();
  CHECK(applyFixup(drec.data(), 1024, 512));
  CHECK(parseRecord(drec.data(), 1024, p));
  CHECK(p.isDir && p.baseRef == 0x1234 && p.extraClusters == 4);

  // findRunlist
  RecBuilder mb(1);
  mb.nonResident(0x80, 0, 4096 * 0x20, 4096 * 0x20, {0x21, 0x20, 0x00, 0x10});
  auto mrec = mb.finish();
  CHECK(applyFixup(mrec.data(), 1024, 512));
  std::vector<Extent> ex;
  CHECK(findRunlist(mrec.data(), 1024, 0x80, ex) == 0);
  CHECK(ex.size() == 1 && ex[0].lcn == 0x1000 && ex[0].len == 0x20);
}

static ScanBatch sampleBatch() {
  ScanBatch b;
  b.rootPath = ROOT;
  b.engine = "test";
  auto add = [&](uint32_t parent, const char* name, uint8_t fl, uint64_t size, uint64_t alloc) {
    return b.add(parent, name, std::strlen(name), fl, 0, size, alloc, 132000000000000000LL);
  };
  b.root = add(0, ROOT, kDir, 0, 0);                    // 0
  uint32_t users = add(0, "Users", kDir, 0, 4096);     // 1
  uint32_t win = add(0, "Windows", kDir, 0, 0);        // 2
  add(users, "a.MP4", 0, 1000, 4096);                  // 3
  add(users, "b.txt", 0, 10, 0);                       // 4
  uint32_t deep = add(win, "System32", kDir, 0, 0);    // 5
  add(deep, "big.dll", 0, 900000, 901120);             // 6
  add(deep, "noext", 0, 5, 4096);                      // 7
  add(users, "big.dll", kLinkDup, 900000, 901120);     // 8 硬链接（不重复计数）
  add(999, "orphan.log", 0, 50, 4096);                 // 9 父不存在 -> 根
  add(4, "child-of-file", 0, 1, 4096);                 // 10 父是文件 -> 根
  // 环：11 <-> 12
  add(12, "cycA", kDir, 0, 0);                         // 11
  add(11, "cycB", kDir, 0, 0);                         // 12
  add(11, "inCycle.bin", 0, 7, 4096);                  // 13
  return b;
}

static void testTree() {
  Tree t = Tree::build(sampleBatch());
  CHECK(t.size() == 14);
  CHECK(t.root() == 0);
  // 环被打断，所有节点都在根的子树内
  for (uint32_t i = 0; i < t.size(); i++) CHECK(t.inSubtree(i, 0));
  CHECK(t.end(0) == 14);
  CHECK(t.parent(9) == 0 && t.parent(10) == 0);
  // 聚合
  CHECK(t.alloc(5) == 901120 + 4096);
  CHECK(t.alloc(2) == 901120 + 4096);
  CHECK(t.alloc(1) == 4096 + 4096 + 0);  // 自身 4096 + a.MP4；硬链接不计
  CHECK(t.bytes(1) == 1010);
  uint64_t expect = (4096 + 4096) + (901120 + 4096) + 4096 + 4096 + 4096;  // 含环里的 inCycle
  CHECK(t.alloc(0) == expect);
  CHECK(t.fileCount(0) == 8);
  CHECK(t.fileCount(1) == 3);
  // 子节点按实际占用降序
  CHECK(t.childCount(0) >= 4);
  CHECK(t.childBegin(0)[0] == 2);
  // 子树区间
  CHECK(t.inSubtree(6, 2) && t.inSubtree(7, 5) && !t.inSubtree(3, 2));
  // 扩展名
  auto st = t.extStats(0);
  CHECK(!st.empty() && t.extName(st[0].ext) == "dll" && st[0].count == 1);
  bool hasMp4 = false;
  for (auto& e : st)
    if (t.extName(e.ext) == "mp4") hasMp4 = true;
  CHECK(hasMp4);
  // 排序索引
  CHECK(t.filesByAlloc().front() == 6 || t.filesByAlloc().front() == 8);
  CHECK(t.fullPath(6) == ROOT "Windows" S "System32" S "big.dll");
  CHECK(t.fullPath(0) == ROOT);
}

static void testQuery() {
  Tree t = Tree::build(sampleBatch());
  FileQuery q;
  q.q = "BIG";
  std::string j = jsonFiles(t, nullptr, q);
  CHECK(j.find("\"total\":2") != std::string::npos);
  q = {};
  q.root = 2;
  j = jsonFiles(t, nullptr, q);
  CHECK(j.find("\"total\":2") != std::string::npos);
  q = {};
  q.ext = "(none)";
  j = jsonFiles(t, nullptr, q);
  CHECK(j.find("noext") != std::string::npos && j.find("a.MP4") == std::string::npos);
  q = {};
  q.sort = "name";
  q.asc = true;
  q.limit = 1;
  j = jsonFiles(t, nullptr, q);
  CHECK(j.find("\"name\":\"a.MP4\"") != std::string::npos);
  q.asc = false;
  j = jsonFiles(t, nullptr, q);
  CHECK(j.find("\"name\":\"orphan.log\"") != std::string::npos);

  j = jsonTreemap(t, nullptr, 0, 100, 0);
  CHECK(j.find("\"System32\"") != std::string::npos && j.find("\"kids\"") != std::string::npos);
  j = jsonTreemap(t, nullptr, 0, 3, 0);
  CHECK(j.find("其他") != std::string::npos || j.find("\"more\":true") != std::string::npos);
  j = jsonPath(t, 6);
#ifdef _WIN32
  CHECK(j.find("\"path\":\"C:\\\\Windows\\\\System32\\\\big.dll\"") != std::string::npos);
#else
  CHECK(j.find("\"path\":\"/Windows/System32/big.dll\"") != std::string::npos);
#endif
  j = jsonChildren(t, nullptr, 1, 0, 10);
  CHECK(j.find("\"total\":3") != std::string::npos);

  std::string csv;
  writeCsv(t, 2, false, [&](const std::string& s) { csv += s; return true; });
  CHECK(csv.find(ROOT "Windows" S "System32" S "big.dll,dll,900000,901120,") != std::string::npos);
  CHECK(csv.find("a.MP4") == std::string::npos);
  csv.clear();
  writeCsv(t, 0, true, [&](const std::string& s) { csv += s; return true; });
  CHECK(csv.find(ROOT "Windows" S "System32,") != std::string::npos);
}

static void testJson() {
  JsonWriter w;
  w.beginObj().kv("a", 1).kv("s", std::string_view("x\"y\n")).key("arr").beginArr().val(1).val(2).endArr().endObj();
  CHECK(w.out == "{\"a\":1,\"s\":\"x\\\"y\\n\",\"arr\":[1,2]}");
}

// ---------- 用途分类 ----------
static ScanBatch classifyBatch() {
  ScanBatch b;
  b.rootPath = ROOT;
  b.engine = "test";
  int64_t now = nowFiletime();
  int64_t day = 864000000000LL;
  auto add = [&](uint32_t parent, const char* name, uint8_t fl, uint64_t size, int64_t ageDays = 10) {
    return b.add(parent, name, std::strlen(name), fl, 0, size, size, now - ageDays * day);
  };
  b.root = add(0, ROOT, kDir, 0);                                            // 0
  uint32_t users = add(0, USERS, kDir, 0);                                  // 1
  uint32_t jason = add(users, "alex", kDir, 0);                            // 2
  uint32_t proj = add(jason, "Projects", kDir, 0);                          // 3
  uint32_t app = add(proj, "app", kDir, 0);                                 // 4
  uint32_t nm = add(app, "node_modules", kDir, 0);                          // 5
  add(nm, "x.js", 0, 1000);                                                 // 6  devdeps（目录名，命中位置 = 5）
  add(nm, "model.safetensors", 0, 5000, 400);                               // 7  ai（内置文件级 > 内置目录级）
  uint32_t docs = add(jason, "Documents", kDir, 0);                         // 8
  add(docs, "a.pdf", 0, 300, 2000);                                         // 9  personal（%USER% 前缀）
  uint32_t cache = add(jason, ".cache", kDir, 0);                           // 10
  uint32_t hf = add(cache, "huggingface", kDir, 0);                         // 11
  add(hf, "blob.bin", 0, 7000);                                             // 12 ai（更深的前缀覆盖祖先目录名）
  uint32_t oc = add(cache, "other", kDir, 0);                               // 13
  add(oc, "c.dat", 0, 40);                                                  // 14 cache
  uint32_t win = add(0, SYSDIR, kDir, 0);                                   // 15
  uint32_t s32 = add(win, SYSSUB, kDir, 0);                                 // 16
  add(s32, "k.dll", 0, 900);                                                // 17 system / 自定义 ext 后 apps
  uint32_t misc = add(0, "misc", kDir, 0);                                  // 18
  add(misc, "unknown.xyz", 0, 70, 3000);                                    // 19 none
  add(nm, "x-link.js", kLinkDup, 1000);                                     // 20 硬链接：不计入命中统计
  add(0, SWAPFILE, 0, 2000);                                                // 21 system（文件名通配）
  return b;
}

static void testClassify() {
  Tree t = Tree::build(classifyBatch());
  auto c = classify(t, builtinRules());
  auto cat = [&](uint32_t i) { return std::string(catKey(c.cat[i])); };
  CHECK(cat(6) == "devdeps" && c.at[6] == 5);
  CHECK(cat(7) == "ai" && c.at[7] == 7);
  CHECK(cat(9) == "personal" && c.at[9] == 8);
  CHECK(cat(12) == "ai" && c.at[12] == 11);
  CHECK(cat(14) == "cache" && c.at[14] == 10);
  CHECK(cat(17) == "system" && c.at[17] == 15);
  CHECK(cat(19) == "none" && c.rule[19] == Classification::kNoRule);
  CHECK(cat(21) == "system");
  CHECK(cat(5) == "devdeps" && c.rule[5] != Classification::kInferred);
  // app 目录无规则：按内容推断（ai 5000 > devdeps 1000）
  CHECK(c.rule[4] == Classification::kInferred && cat(4) == "ai");
  CHECK(c.rule[18] == Classification::kInferred && cat(18) == "none");
  // 命中统计：硬链接不重复计
  uint16_t nmRule = c.rule[6];
  CHECK(c.hits[nmRule].files == 1 && c.hits[nmRule].alloc == 1000 && c.hits[nmRule].dirs == 1);

  // 自定义规则优先于内置
  std::vector<Rule> rules;
  rules.push_back({"custom:1", "杂项", RuleKind::DirName, "MISC", CatOther, false});
  rules.push_back({"custom:2", "系统 DLL 视作程序", RuleKind::Ext, ".DLL", CatApps, false});
  rules.push_back({"custom:3", "Office 锁文件", RuleKind::NameGlob, "unknown.*", CatOther, false});
  for (auto& r : builtinRules()) rules.push_back(r);
  auto c2 = classify(t, rules);
  CHECK(std::string(catKey(c2.cat[18])) == "other" && c2.rule[18] == 0);
  CHECK(std::string(catKey(c2.cat[17])) == "apps" && c2.rule[17] == 1);
  CHECK(std::string(catKey(c2.cat[19])) == "other");

  // 扫描根位于规则路径之下：根直接继承
  ScanBatch sb;
  sb.rootPath = ROOT USERS S "alex" S "Documents" S "Work";
  sb.root = sb.add(0, "x", 1, kDir, 0, 0, 0, 0);
  sb.add(0, "r.docx", 6, 0, 0, 10, 10, 0);
  Tree t3 = Tree::build(std::move(sb));
  auto c3 = classify(t3, builtinRules());
  CHECK(std::string(catKey(c3.cat[1])) == "personal");

  // 解释与分析
  std::string ex = jsonExplain(t, c, 6);
  CHECK(ex.find("\"basis\":\"rule\"") != std::string::npos && ex.find("node_modules") != std::string::npos);
  CHECK(jsonExplain(t, c, 4).find("\"inferred\"") != std::string::npos);
  std::string an = jsonAnalysis(t, c, t.root(), nowFiletime());
  CHECK(an.find("\"cat\":\"ai\",\"alloc\":12000") != std::string::npos);
  CHECK(an.find("\"topDirs\"") != std::string::npos);
  // 单链目录（.cache → huggingface 不是 95%，Users → alex 是）
  CHECK(an.find("\"name\":\"" USERS "\"") == std::string::npos);
  // 筛选：用途 / 年龄 / 大小
  FileQuery q;
  q.cat = CatAI;
  CHECK(jsonFiles(t, &c, q).find("\"total\":2") != std::string::npos);
  q = {};
  q.age = ageBucket(nowFiletime() - 3000 * 864000000000LL, nowFiletime());
  q.now = nowFiletime();
  CHECK(jsonFiles(t, &c, q).find("\"total\":2") != std::string::npos);
  CHECK(sizeBucket(4095) == 0 && sizeBucket(4096) == 1 && sizeBucket(5ull << 30) == 7);
  CHECK(globMatch("~$*", "~$report.docx") && !globMatch("~$*", "report.docx") && globMatch("a?c*", "abcde"));
}

static void testJsonParse() {
  using namespace ds::json;
  Value v;
  std::string err;
  CHECK(Parser(R"({"a":[1,2,{"b":"x\u4e2d\ud83d\ude00"}],"t":true,"n":null})").parse(v, err));
  CHECK(v.get("a") && v.get("a")->arr.size() == 3 && v.get("a")->arr[2].str("b") == "x\xE4\xB8\xAD\xF0\x9F\x98\x80");
  CHECK(!Parser("{\"a\":1,}").parse(v, err));
  CHECK(!Parser("[1,2").parse(v, err));
  CHECK(!Parser("\"\\ud800\"").parse(v, err));
  CHECK(!Parser(std::string(100, '[')).parse(v, err));  // 深度限制
  CHECK(!Parser("{} x").parse(v, err));

  std::vector<Rule> rs;
  CHECK(parseRules(R"([{"name":"HF","kind":"pathPrefix","pattern":"Users\\%USER%\\.cache\\huggingface","category":"ai"}])", rs, err));
  CHECK(rs.size() == 1 && rs[0].kind == RuleKind::PathPrefix && rs[0].cat == CatAI && !rs[0].builtin && rs[0].id == "custom:1");
  CHECK(!parseRules(R"([{"name":"x","kind":"regex","pattern":"a","category":"ai"}])", rs, err));
  CHECK(!parseRules(R"([{"name":"x","kind":"ext","pattern":"","category":"ai"}])", rs, err));
  CHECK(!parseRules(R"([{"name":"x","kind":"ext","pattern":"a","category":"junk"}])", rs, err));
  CHECK(!parseRules(std::string(70000, ' '), rs, err));
}

int main() {
  testRunlist();
  testRecord();
  testTree();
  testQuery();
  testJson();
  testClassify();
  testJsonParse();
  std::printf("%d passed, %d failed\n", g_pass, g_fail);
  return g_fail ? 1 : 0;
}
