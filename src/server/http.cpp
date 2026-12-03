// 本地 HTTP 服务：仅监听 127.0.0.1，令牌 + Host/Origin 校验，REST + SSE。
#include "../../third_party/httplib.h"

#include "http.h"

#ifdef _WIN32
#include <bcrypt.h>
#include <objbase.h>
#else
#include <sys/random.h>
#include <sys/stat.h>
#endif

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

#include "../app/elevate.h"
#include "../app/log.h"
#include "../core/json.h"
#include "../core/query.h"
#include "../core/tree.h"
#include "../core/analysis.h"
#include "../core/classify.h"
#include "../core/path.h"
#include "../scan/scanner.h"
#include "../win/shell.h"
#ifdef _WIN32
#include "../win/util.h"
#else
#include "../posix/util.h"
#endif
#include "assets.h"

#ifndef FATHOM_VERSION
#define FATHOM_VERSION "0.1.0"
#endif

namespace ds {

using namespace std::chrono;
using httplib::DataSink;
using httplib::Request;
using httplib::Response;

namespace {

std::string randomToken() {
  uint8_t b[32];
#ifdef _WIN32
  BCryptGenRandom(nullptr, b, sizeof b, BCRYPT_USE_SYSTEM_PREFERRED_RNG);
#else
  for (size_t got = 0; got < sizeof b;) {
    ssize_t n = getrandom(b + got, sizeof b - got, 0);
    if (n > 0) got += static_cast<size_t>(n);
  }
#endif
  static const char* hex = "0123456789abcdef";
  std::string s;
  for (auto c : b) {
    s += hex[c >> 4];
    s += hex[c & 15];
  }
  return s;
}

bool constEq(const std::string& a, const std::string& b) {
  if (a.size() != b.size()) return false;
  unsigned char d = 0;
  for (size_t i = 0; i < a.size(); i++) d |= static_cast<unsigned char>(a[i] ^ b[i]);
  return d == 0;
}

uint64_t nowMs() {
  return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

void sendJson(Response& res, std::string body, int status = 200) {
  res.status = status;
  res.set_header("Cache-Control", "no-store");
  res.set_content(std::move(body), "application/json; charset=utf-8");
}

void sendError(Response& res, int status, std::string_view msg) {
  JsonWriter w;
  w.beginObj().kv("error", msg).endObj();
  sendJson(res, std::move(w.out), status);
}

uint64_t param(const Request& req, const char* name, uint64_t def) {
  if (!req.has_param(name)) return def;
  try {
    return std::stoull(req.get_param_value(name));
  } catch (...) {
    return def;
  }
}

}  // namespace

struct AppServer::Impl {
  httplib::Server svr;
  ServerOptions opt;
  int port = 0;
  std::string token;

  // 当前扫描结果
  std::mutex treeMu;
  std::shared_ptr<const Tree> tree;
  std::shared_ptr<const Classification> cls;  // 与 tree 同代，始终成对替换
  std::mutex rulesMu;
  std::vector<Rule> customRules;

  // 扫描状态（scanMu 保护字符串字段）
  std::mutex scanMu;
  std::thread scanThread;
  std::atomic<bool> scanning{false}, cancel{false};
  std::string state = "idle", target, engine, lastError, notice, fs;
  uint64_t scanStart = 0;
  VolumeSpace space;
  ScanProgress lastProgress;
  std::string lastPhase;

  // SSE 事件广播
  std::mutex evMu;
  std::condition_variable evCv;
  uint64_t evSeq = 0;
  std::deque<std::pair<uint64_t, std::string>> evs;
  int clients = 0;
  bool everClient = false;
  steady_clock::time_point lastGone = steady_clock::now();
  std::atomic<bool> stopping{false};
  std::thread watchdog;

  std::shared_ptr<const Tree> getTree() {
    std::lock_guard lk(treeMu);
    return tree;
  }
  std::pair<std::shared_ptr<const Tree>, std::shared_ptr<const Classification>> snapshot() {
    std::lock_guard lk(treeMu);
    return {tree, cls};
  }
  std::vector<Rule> allRules() {
    std::vector<Rule> r;
    {
      std::lock_guard lk(rulesMu);
      r = customRules;
    }
    for (auto& b : builtinRules()) r.push_back(std::move(b));
    return r;
  }
  std::wstring rulesFile() { return appDataDir() + static_cast<wchar_t>(kSep) + L"rules.json"; }
  void loadRules() {
    FILE* f = openFile(rulesFile(), "rb");
    if (!f) return;
    std::string body;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof buf, f)) > 0 && body.size() < (64 << 10)) body.append(buf, n);
    std::fclose(f);
    std::vector<Rule> rs;
    std::string err;
    if (parseRules(body, rs, err)) {
      std::lock_guard lk(rulesMu);
      customRules = std::move(rs);
    } else {
      logLine("rules.json 无效：" + err);
    }
  }
  bool saveRules(const std::vector<Rule>& rs) {
    std::string o = "[";
    for (size_t i = 0; i < rs.size(); i++) o += (i ? ",\n  " : "\n  ") + jsonRule(rs[i], nullptr);
    o += "\n]\n";
    std::wstring tmp = rulesFile() + L".tmp";
    FILE* f = openFile(tmp, "wb");
    if (!f) return false;
    bool ok = std::fwrite(o.data(), 1, o.size(), f) == o.size();
    std::fclose(f);
    return ok && replaceFile(tmp, rulesFile());
  }

  void publish(std::string_view event, const std::string& data) {
    std::lock_guard lk(evMu);
    evSeq++;
    std::string s = "id: " + std::to_string(evSeq) + "\nevent: ";
    s.append(event);
    s += "\ndata: ";
    s += data;
    s += "\n\n";
    evs.emplace_back(evSeq, std::move(s));
    while (evs.size() > 256) evs.pop_front();
    evCv.notify_all();
  }

  std::string summaryJson() {
    auto t = getTree();
    JsonWriter w;
    w.beginObj();
    w.kv("version", FATHOM_VERSION);
    w.kv("elevated", isElevated());
#ifdef _WIN32
    w.kv("platform", "windows");
#else
    w.kv("platform", "linux");
#endif
    {
      std::lock_guard lk(scanMu);
      w.kv("state", std::string_view(state));
      w.kv("target", std::string_view(target));
      w.kv("engine", std::string_view(engine));
      w.kv("fs", std::string_view(fs));
      w.kv("error", std::string_view(lastError));
      w.kv("notice", std::string_view(notice));
      w.kv("total", space.total);
      w.kv("free", space.free);
      w.kv("used", space.total - space.free);
      if (scanning) w.kv("elapsedMs", nowMs() - scanStart);
    }
    if (t) {
      uint32_t r = t->root();
      w.key("result").beginObj();
      w.kv("rootId", r);
      w.kv("rootPath", std::string_view(t->rootPath()));
      w.kv("engine", std::string_view(t->engine()));
      w.kv("scanMs", t->scanMs);
      w.kv("files", t->fileCount(r));
      w.kv("dirs", t->dirCount(r));
      w.kv("size", t->bytes(r));
      w.kv("alloc", t->alloc(r));
      w.kv("nodes", t->size());
      if (auto c = snapshot().second) w.kv("classifyMs", c->ms);
      w.endObj();
    }
    w.endObj();
    return std::move(w.out);
  }

  void onProgress(const ScanProgress& p) {
    std::string phase = p.phase;
    {
      std::lock_guard lk(scanMu);
      lastProgress = p;
      lastPhase = phase;
    }
    JsonWriter w;
    w.beginObj();
    w.kv("phase", std::string_view(phase));
    w.kv("items", p.items);
    w.kv("total", p.total);
    w.kv("bytes", p.bytes);
    w.kv("elapsedMs", nowMs() - scanStart);
    {
      std::lock_guard lk(scanMu);
      w.kv("engine", std::string_view(engine));
    }
    w.endObj();
    publish("progress", w.out);
  }

  void setEngine(const char* e) {
    std::lock_guard lk(scanMu);
    engine = e;
  }

  void setNotice(const std::string& n) {
    {
      std::lock_guard lk(scanMu);
      notice = n;
    }
    JsonWriter w;
    w.beginObj().kv("message", std::string_view(n)).endObj();
    publish("notice", w.out);
    logLine("notice: " + n);
  }

  void runScan(std::wstring path, bool volumeRoot) {
#ifdef _WIN32
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
#endif
    auto t0 = steady_clock::now();
    auto prog = [this](const ScanProgress& p) { onProgress(p); };
    try {
      ScanBatch b;
#ifdef _WIN32
      bool ntfs = volumeRoot && _wcsicmp(fileSystemOf(path).c_str(), L"NTFS") == 0;
#else
      constexpr bool ntfs = false;  // Linux 只有 Generic 扫描
      (void)volumeRoot;
#endif
      if (ntfs) {
#ifdef _WIN32
        setEngine("NTFS/MFT");
        try {
          b = isElevated() ? scanNtfsMft(path, cancel, prog) : runElevatedMftScan(path, cancel, prog);
        } catch (const ElevationDenied&) {
          setNotice("未获得管理员授权，已改用普通扫描（速度较慢，实际占用为估算值）");
          setEngine("Generic");
          b = scanGeneric(path, cancel, prog);
        } catch (const ScanError& e) {
          if (cancel) throw;
          setNotice(std::string("MFT 扫描失败（") + e.what() + "），已改用普通扫描");
          setEngine("Generic");
          b = scanGeneric(path, cancel, prog);
        }
#endif
      } else {
        setEngine("Generic");
        b = scanGeneric(path, cancel, prog);
      }
      ScanProgress bp;
      bp.items = b.recs.size();
      bp.phase = "build";
      onProgress(bp);
      auto tr = std::make_shared<Tree>(Tree::build(std::move(b)));
      tr->scanMs = duration_cast<milliseconds>(steady_clock::now() - t0).count();
      logLine("scan done: " + std::to_string(tr->size()) + " nodes, " + std::to_string(tr->scanMs) + " ms, engine " +
              tr->engine());
      auto cl = std::make_shared<Classification>(classify(*tr, allRules()));
      logLine("classify: " + std::to_string(cl->ms) + " ms");
      {
        std::lock_guard lk(treeMu);
        tree = std::move(tr);
        cls = std::move(cl);
      }
      {
        std::lock_guard lk(scanMu);
        state = "done";
        space = volumeSpace(path);
      }
      scanning = false;
      publish("done", summaryJson());
    } catch (const std::exception& e) {
      {
        std::lock_guard lk(scanMu);
        state = cancel ? "cancelled" : "error";
        lastError = e.what();
      }
      scanning = false;
      logLine(std::string("scan failed: ") + e.what());
      JsonWriter w;
      w.beginObj().kv("message", e.what()).kv("cancelled", cancel.load()).endObj();
      publish("scan-error", w.out);
    }
#ifdef _WIN32
    CoUninitialize();
#endif
  }

  bool startScan(const std::string& pathUtf8, std::string& err) {
    std::wstring p = toWide(pathUtf8);
#ifdef _WIN32
    for (auto& c : p)
      if (c == L'/') c = L'\\';
    while (!p.empty() && p.back() == L' ') p.pop_back();
    if (p.size() == 2 && p[1] == L':') p += L'\\';
    while (p.size() > 3 && p.back() == L'\\') p.pop_back();
    if (p.empty()) { err = "路径为空"; return false; }
    DWORD a = GetFileAttributesW(p.c_str());
    if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) { err = "目录不存在或无法访问"; return false; }
    bool volumeRoot = p.size() == 3 && p[1] == L':' && p[2] == L'\\';
    if (volumeRoot) p[0] = static_cast<wchar_t>(towupper(p[0]));
#else
    while (!p.empty() && p.back() == L' ') p.pop_back();
    while (p.size() > 1 && p.back() == L'/') p.pop_back();
    if (p.empty()) { err = "路径为空"; return false; }
    if (p[0] != L'/') { err = "请输入绝对路径（以 / 开头）"; return false; }
    struct stat st;
    if (stat(toUtf8(p).c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) { err = "目录不存在或无法访问"; return false; }
    bool volumeRoot = false;
#endif

    bool expected = false;
    if (!scanning.compare_exchange_strong(expected, true)) { err = "正在扫描"; return false; }
    if (scanThread.joinable()) scanThread.join();
    cancel = false;
    {
      std::lock_guard lk(scanMu);
      state = "scanning";
      target = toUtf8(p);
      engine.clear();
      lastError.clear();
      notice.clear();
      fs = toUtf8(fileSystemOf(p));
      space = volumeSpace(p);
      scanStart = nowMs();
      lastProgress = {};
    }
    logLine("scan start: " + toUtf8(p));
    publish("scan-start", summaryJson());
    scanThread = std::thread([this, p, volumeRoot] { runScan(p, volumeRoot); });
    return true;
  }

  void routes();
};

void AppServer::Impl::routes() {
  // 安全校验：Host、Origin、令牌
  svr.set_pre_routing_handler([this](const Request& req, Response& res) {
    const std::string ps = std::to_string(port);
    const std::string host = req.get_header_value("Host");
    if (host != "127.0.0.1:" + ps && host != "localhost:" + ps) {
      res.status = 403;
      res.set_content("forbidden host", "text/plain");
      return httplib::Server::HandlerResponse::Handled;
    }
    const std::string origin = req.get_header_value("Origin");
    if (!origin.empty() && origin != "http://127.0.0.1:" + ps && origin != "http://localhost:" + ps) {
      res.status = 403;
      res.set_content("forbidden origin", "text/plain");
      return httplib::Server::HandlerResponse::Handled;
    }
    if (req.path.rfind("/api/", 0) == 0) {
      std::string tk = req.get_header_value("X-Fathom-Token");
      if (tk.empty() && req.has_param("t")) tk = req.get_param_value("t");
      if (!constEq(tk, token)) {
        sendError(res, 403, "invalid token");
        return httplib::Server::HandlerResponse::Handled;
      }
    }
    return httplib::Server::HandlerResponse::Unhandled;
  });

  svr.Get("/api/summary", [this](const Request&, Response& res) { sendJson(res, summaryJson()); });
  svr.Get("/api/volumes", [](const Request&, Response& res) { sendJson(res, jsonVolumes()); });

  svr.Post("/api/scan", [this](const Request& req, Response& res) {
    std::string err;
    if (!startScan(req.get_param_value("path"), err)) return sendError(res, 409, err);
    sendJson(res, "{\"ok\":true}");
  });
  svr.Post("/api/cancel", [this](const Request&, Response& res) {
    cancel = true;
    sendJson(res, "{\"ok\":true}");
  });

  // SSE：进度与状态推送，同时作为浏览器在线的心跳
  svr.Get("/api/events", [this](const Request&, Response& res) {
    uint64_t start;
    {
      std::lock_guard lk(evMu);
      clients++;
      everClient = true;
      start = evSeq;
    }
    auto last = std::make_shared<uint64_t>(start);
    auto first = std::make_shared<bool>(true);
    res.set_header("Cache-Control", "no-store");
    res.set_header("X-Accel-Buffering", "no");
    res.set_chunked_content_provider(
        "text/event-stream",
        [this, last, first](size_t, DataSink& sink) {
          if (*first) {
            *first = false;
            std::string s = "retry: 1000\nevent: state\ndata: " + summaryJson() + "\n\n";
            return sink.write(s.data(), s.size());
          }
          std::string out;
          {
            std::unique_lock lk(evMu);
            evCv.wait_for(lk, seconds(10), [&] { return stopping.load() || evSeq > *last; });
            if (stopping) return false;
            for (auto& e : evs)
              if (e.first > *last) out += e.second;
            *last = evSeq;
          }
          if (out.empty()) out = ": ping\n\n";
          return sink.write(out.data(), out.size());
        },
        [this](bool) {
          std::lock_guard lk(evMu);
          clients--;
          if (clients == 0) lastGone = steady_clock::now();
        });
  });

  auto withTree = [this](auto&& fn) {
    return [this, fn](const Request& req, Response& res) {
      auto [t, c] = snapshot();
      if (!t || !c) return sendError(res, 409, "尚未扫描");
      fn(*t, c.get(), req, res);
    };
  };
  auto nodeParam = [](const Tree& t, const Request& req, const char* name, Response& res, uint32_t& out) {
    uint64_t v = param(req, name, t.root());
    if (v >= t.size()) { sendError(res, 404, "节点不存在"); return false; }
    out = static_cast<uint32_t>(v);
    return true;
  };

  svr.Get("/api/node", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (nodeParam(t, req, "id", res, id)) sendJson(res, jsonNode(t, cls, id));
  }));
  svr.Get("/api/children", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (!nodeParam(t, req, "id", res, id)) return;
    sendJson(res, jsonChildren(t, cls, id, static_cast<uint32_t>(param(req, "offset", 0)),
                               static_cast<uint32_t>(std::min<uint64_t>(param(req, "limit", 500), 5000))));
  }));
  svr.Get("/api/treemap", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (!nodeParam(t, req, "root", res, id)) return;
    uint32_t maxNodes = static_cast<uint32_t>(std::clamp<uint64_t>(param(req, "maxNodes", 4000), 50, 30000));
    sendJson(res, jsonTreemap(t, cls, id, maxNodes, nowFiletime()));
  }));
  svr.Get("/api/files", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    FileQuery q;
    if (!nodeParam(t, req, "root", res, q.root)) return;
    if (req.has_param("sort")) q.sort = req.get_param_value("sort");
    q.asc = req.get_param_value("order") == "asc";
    q.ext = req.get_param_value("ext");
    Tree::lowerAscii(q.ext);
    q.minSize = param(req, "minSize", 0);
    q.q = req.get_param_value("q");
    q.dirs = req.get_param_value("kind") == "dirs";
    if (req.has_param("cat")) q.cat = catFromKey(req.get_param_value("cat"));
    if (req.has_param("age")) q.age = static_cast<int>(param(req, "age", 99));
    if (req.has_param("sizeBucket")) q.sizeBucket = static_cast<int>(param(req, "sizeBucket", 99));
    q.now = nowFiletime();
    q.offset = static_cast<uint32_t>(param(req, "offset", 0));
    q.limit = static_cast<uint32_t>(param(req, "limit", 200));
    sendJson(res, jsonFiles(t, cls, q));
  }));
  svr.Get("/api/types", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (!nodeParam(t, req, "root", res, id)) return;
    sendJson(res, jsonTypes(t, id, static_cast<uint32_t>(std::clamp<uint64_t>(param(req, "limit", 200), 1, 5000))));
  }));
  svr.Get("/api/path", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (nodeParam(t, req, "id", res, id)) sendJson(res, jsonPath(t, id));
  }));
  svr.Post("/api/reveal", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (!nodeParam(t, req, "id", res, id)) return;
    bool ok = revealInExplorer(toWide(t.fullPath(id)));
    if (!ok) return sendError(res, 500, "无法在资源管理器中打开");
    sendJson(res, "{\"ok\":true}");
  }));
  svr.Get("/api/analysis", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (nodeParam(t, req, "root", res, id)) sendJson(res, jsonAnalysis(t, *cls, id, nowFiletime()));
  }));
  svr.Get("/api/explain", withTree([=]([[maybe_unused]] const Tree& t, [[maybe_unused]] const Classification* cls, const Request& req, Response& res) {
    uint32_t id;
    if (nodeParam(t, req, "id", res, id)) sendJson(res, jsonExplain(t, *cls, id));
  }));

  // 规则：GET 返回全部规则（含命中统计）；PUT 保存自定义规则并立即重新分类（不重扫）
  svr.Get("/api/rules", [this](const Request&, Response& res) {
    if (auto c = snapshot().second) return sendJson(res, jsonRules(*c));
    Classification empty;
    empty.rules = allRules();
    sendJson(res, jsonRules(empty));
  });
  svr.Put("/api/rules", [this](const Request& req, Response& res) {
    std::vector<Rule> rs;
    std::string err;
    if (!parseRules(req.body, rs, err)) return sendError(res, 400, err);
    if (!saveRules(rs)) return sendError(res, 500, "无法保存 rules.json");
    {
      std::lock_guard lk(rulesMu);
      customRules = rs;
    }
    logLine("custom rules saved: " + std::to_string(rs.size()));
    auto [t, c] = snapshot();
    if (t) {
      auto cl = std::make_shared<Classification>(classify(*t, allRules()));
      {
        std::lock_guard lk(treeMu);
        if (tree == t) cls = cl;  // 期间若有新扫描完成，以新扫描的分类为准
      }
      JsonWriter w;
      w.beginObj().kv("ms", cl->ms).endObj();
      publish("reclassified", w.out);
      return sendJson(res, jsonRules(*cl));
    }
    Classification empty;
    empty.rules = allRules();
    sendJson(res, jsonRules(empty));
  });
  // 预览：把待保存的规则放在最高优先级试算一次，返回它的命中量（不保存）
  svr.Post("/api/rules/preview", withTree([=, this](const Tree& t, const Classification*, const Request& req, Response& res) {
    std::vector<Rule> rs;
    std::string err;
    std::string body = "[" + req.body + "]";
    if (!parseRules(body, rs, err) || rs.size() != 1) return sendError(res, 400, err.empty() ? "需要一条规则" : err);
    auto all = allRules();
    all.insert(all.begin(), rs[0]);
    auto c = classify(t, std::move(all));
    JsonWriter w;
    w.beginObj();
    w.kv("alloc", c.hits[0].alloc).kv("files", c.hits[0].files).kv("dirs", c.hits[0].dirs).kv("ms", c.ms);
    w.endObj();
    sendJson(res, std::move(w.out));
  }));

  svr.Get("/api/export.csv", [this](const Request& req, Response& res) {
    auto t = getTree();
    if (!t) return sendError(res, 409, "尚未扫描");
    uint64_t root = param(req, "root", t->root());
    if (root >= t->size()) return sendError(res, 404, "节点不存在");
    bool dirs = req.get_param_value("kind") == "dirs";
    res.set_header("Content-Disposition",
                   std::string("attachment; filename=\"Fathom-") + (dirs ? "dirs" : "files") + ".csv\"");
    res.set_chunked_content_provider("text/csv; charset=utf-8", [t, root, dirs](size_t, DataSink& sink) {
      writeCsv(*t, static_cast<uint32_t>(root), dirs,
               [&](const std::string& s) { return sink.write(s.data(), s.size()); });
      sink.done();
      return true;
    });
  });

  // 静态资源（SPA）
  svr.Get(R"(/.*)", [](const Request& req, Response& res) {
    std::string path = req.path;
    if (path == "/") path = "/index.html";
    Asset a = findAsset(path);
    if (!a.data && path.find('.', path.rfind('/')) == std::string::npos) a = findAsset("/index.html");
    if (!a.data) {
      res.status = 404;
      res.set_content("not found", "text/plain");
      return;
    }
    res.set_header("Content-Encoding", "gzip");
    res.set_header("Cache-Control", a.immutable ? "public, max-age=31536000, immutable" : "no-cache");
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("Referrer-Policy", "no-referrer");
    res.set_content(static_cast<const char*>(a.data), a.size, a.mime);
  });
}

AppServer::AppServer() : d(std::make_unique<Impl>()) {}

AppServer::~AppServer() {
  stop();
  if (d->scanThread.joinable()) {
    d->cancel = true;
    d->scanThread.join();
  }
  if (d->watchdog.joinable()) d->watchdog.join();
}

bool AppServer::bind(const ServerOptions& o) {
  d->opt = o;
  d->token = o.token.empty() ? randomToken() : o.token;
  d->loadRules();
  d->routes();
  d->svr.set_keep_alive_timeout(30);
  if (o.port > 0) {
    if (!d->svr.bind_to_port("127.0.0.1", o.port)) return false;
    d->port = o.port;
  } else {
    d->port = d->svr.bind_to_any_port("127.0.0.1");
    if (d->port <= 0) return false;
  }
  return true;
}

int AppServer::port() const { return d->port; }
const std::string& AppServer::token() const { return d->token; }

void AppServer::run() {
  d->watchdog = std::thread([this] {
    while (!d->stopping) {
      std::this_thread::sleep_for(milliseconds(500));
      if (d->opt.idleExitSec <= 0 || d->scanning) continue;
      bool idle;
      {
        std::lock_guard lk(d->evMu);
        idle = d->everClient && d->clients == 0 && steady_clock::now() - d->lastGone > seconds(d->opt.idleExitSec);
      }
      if (idle) {
        logLine("no browser connected, exiting");
        stop();
      }
    }
  });
  d->svr.listen_after_bind();
  stop();
}

void AppServer::stop() {
  d->stopping = true;
  d->evCv.notify_all();
  d->svr.stop();
}

}  // namespace ds
