#include "wire.h"

#include <cstring>
#include <vector>

namespace ds::wire {

bool writeAll(HANDLE h, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  while (n) {
    DWORD chunk = static_cast<DWORD>(std::min<size_t>(n, 1 << 20)), w = 0;
    if (!WriteFile(h, b, chunk, &w, nullptr) || w == 0) return false;
    b += w;
    n -= w;
  }
  return true;
}

// 管道以 FILE_FLAG_OVERLAPPED 打开（服务端），这里用事件同步等待
bool readAll(HANDLE h, void* p, size_t n, HANDLE ev) {
  auto* b = static_cast<uint8_t*>(p);
  while (n) {
    DWORD chunk = static_cast<DWORD>(std::min<size_t>(n, 1 << 20)), r = 0;
    OVERLAPPED ov{};
    ov.hEvent = ev;
    if (!ReadFile(h, b, chunk, &r, &ov)) {
      if (GetLastError() != ERROR_IO_PENDING) return false;
      if (!GetOverlappedResult(h, &ov, &r, TRUE)) return false;
    }
    if (r == 0) return false;
    b += r;
    n -= r;
  }
  return true;
}

namespace {
bool header(HANDLE h, char t, uint64_t len) {
  uint8_t hdr[9];
  hdr[0] = static_cast<uint8_t>(t);
  std::memcpy(hdr + 1, &len, 8);
  return writeAll(h, hdr, 9);
}
void putStr(std::vector<uint8_t>& o, const std::string& s) {
  uint32_t n = static_cast<uint32_t>(s.size());
  o.insert(o.end(), reinterpret_cast<uint8_t*>(&n), reinterpret_cast<uint8_t*>(&n) + 4);
  o.insert(o.end(), s.begin(), s.end());
}
}  // namespace

bool sendProgress(HANDLE h, const ScanProgress& p) {
  uint8_t buf[25];
  std::memcpy(buf, &p.items, 8);
  std::memcpy(buf + 8, &p.total, 8);
  std::memcpy(buf + 16, &p.bytes, 8);
  buf[24] = std::strcmp(p.phase, "build") == 0 ? 1 : 0;
  return header(h, 'P', sizeof buf) && writeAll(h, buf, sizeof buf);
}

bool sendError(HANDLE h, const std::string& msg) {
  return header(h, 'E', msg.size()) && writeAll(h, msg.data(), msg.size());
}

bool sendResult(HANDLE h, const ScanBatch& b) {
  std::vector<uint8_t> head;
  head.insert(head.end(), reinterpret_cast<const uint8_t*>(&b.root), reinterpret_cast<const uint8_t*>(&b.root) + 4);
  putStr(head, b.rootPath);
  putStr(head, b.engine);
  uint64_t nrec = b.recs.size(), nnames = b.names.size();
  uint64_t total = head.size() + 8 + nrec * sizeof(ScanRecord) + 8 + nnames;
  return header(h, 'R', total) && writeAll(h, head.data(), head.size()) && writeAll(h, &nrec, 8) &&
         writeAll(h, b.recs.data(), nrec * sizeof(ScanRecord)) && writeAll(h, &nnames, 8) &&
         writeAll(h, b.names.data(), nnames);
}

bool receive(HANDLE h, HANDLE ev, Message& m) {
  uint8_t hdr[9];
  if (!readAll(h, hdr, 9, ev)) return false;
  m.type = static_cast<char>(hdr[0]);
  uint64_t len;
  std::memcpy(&len, hdr + 1, 8);
  switch (m.type) {
    case 'P': {
      uint8_t buf[25];
      if (len != 25 || !readAll(h, buf, 25, ev)) return false;
      std::memcpy(&m.progress.items, buf, 8);
      std::memcpy(&m.progress.total, buf + 8, 8);
      std::memcpy(&m.progress.bytes, buf + 16, 8);
      m.progress.phase = buf[24] ? "build" : "scan";
      return true;
    }
    case 'E':
      if (len > (1 << 16)) return false;
      m.error.resize(len);
      return readAll(h, m.error.data(), len, ev);
    case 'R': {
      auto rdStr = [&](std::string& s) {
        uint32_t n;
        if (!readAll(h, &n, 4, ev) || n > (1 << 16)) return false;
        s.resize(n);
        return n == 0 || readAll(h, s.data(), n, ev);
      };
      uint64_t n;
      if (!readAll(h, &m.batch.root, 4, ev) || !rdStr(m.batch.rootPath) || !rdStr(m.batch.engine)) return false;
      if (!readAll(h, &n, 8, ev) || n > (1ull << 31) / sizeof(ScanRecord)) return false;
      m.batch.recs.resize(n);
      if (!readAll(h, m.batch.recs.data(), n * sizeof(ScanRecord), ev)) return false;
      if (!readAll(h, &n, 8, ev) || n > (1ull << 32)) return false;
      m.batch.names.resize(n);
      if (!readAll(h, m.batch.names.data(), n, ev)) return false;
      // 校验：名字偏移不能越界
      for (const auto& r : m.batch.recs)
        if (uint64_t(r.nameOff) + r.nameLen > m.batch.names.size()) return false;
      return m.batch.root < m.batch.recs.size();
    }
  }
  return false;
}

}  // namespace ds::wire
