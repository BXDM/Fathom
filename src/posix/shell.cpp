// Linux：挂载点列表（/proc/self/mountinfo）与容量（statvfs）。没有资源管理器，不支持定位。
#include "../win/shell.h"

#include <sys/statvfs.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../core/json.h"
#include "util.h"

namespace ds {

namespace {

struct Mount {
  std::string dir, fs, dev;
};

std::string unescape(const std::string& s) {  // mountinfo 把空格等写成 \040
  std::string o;
  for (size_t i = 0; i < s.size(); i++) {
    if (s[i] == '\\' && i + 3 < s.size() && s[i + 1] >= '0' && s[i + 1] <= '3') {
      o += static_cast<char>((s[i + 1] - '0') * 64 + (s[i + 2] - '0') * 8 + (s[i + 3] - '0'));
      i += 3;
    } else {
      o += s[i];
    }
  }
  return o;
}

std::vector<Mount> mounts() {
  std::vector<Mount> out;
  FILE* f = std::fopen("/proc/self/mountinfo", "r");
  if (!f) return out;
  char line[4096];
  while (std::fgets(line, sizeof line, f)) {
    // id parent major:minor root mountpoint options [optional...] - fstype source superopts
    std::vector<std::string> tok;
    for (char* p = line; *p;) {
      while (*p == ' ' || *p == '\n') p++;
      if (!*p) break;
      char* b = p;
      while (*p && *p != ' ' && *p != '\n') p++;
      tok.emplace_back(b, p - b);
    }
    size_t dash = 0;
    for (size_t i = 6; i < tok.size(); i++)
      if (tok[i] == "-") { dash = i; break; }
    if (tok.size() < 5 || !dash || dash + 2 >= tok.size()) continue;
    out.push_back({unescape(tok[4]), tok[dash + 1], unescape(tok[dash + 2])});
  }
  std::fclose(f);
  return out;
}

bool realFs(const std::string& fs) {
  static const char* kFs[] = {"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "zfs", "vfat", "exfat", "ntfs",
                              "ntfs3", "fuseblk", "hfsplus", "nfs", "nfs4", "cifs", "smb3", "fuse.sshfs"};
  for (auto k : kFs)
    if (fs == k) return true;
  return false;
}

const Mount* mountOf(const std::vector<Mount>& ms, const std::string& path) {
  const Mount* best = nullptr;
  for (auto& m : ms) {
    bool under = path == m.dir || m.dir == "/" ||
                 (path.rfind(m.dir, 0) == 0 && path.size() > m.dir.size() && path[m.dir.size()] == '/');
    if (under && (!best || m.dir.size() >= best->dir.size())) best = &m;
  }
  return best;
}

}  // namespace

VolumeSpace volumeSpace(const std::wstring& path) {
  VolumeSpace v;
  struct statvfs s;
  if (statvfs(toUtf8(path).c_str(), &s) == 0) {
    v.total = static_cast<uint64_t>(s.f_blocks) * s.f_frsize;
    v.free = static_cast<uint64_t>(s.f_bfree) * s.f_frsize;
  }
  return v;
}

std::wstring fileSystemOf(const std::wstring& path) {
  auto ms = mounts();
  const Mount* m = mountOf(ms, toUtf8(path));
  return m ? toWide(m->fs) : std::wstring();
}

std::string jsonVolumes() {
  JsonWriter w;
  w.beginArr();
  std::vector<std::string> seen;
  for (auto& m : mounts()) {
    if (!realFs(m.fs) || m.dir.rfind("/snap/", 0) == 0 || m.dir.rfind("/boot", 0) == 0) continue;
    bool dup = false;
    for (auto& s : seen) dup |= s == m.dir;
    if (dup) continue;
    seen.push_back(m.dir);
    struct statvfs s;
    if (statvfs(m.dir.c_str(), &s) != 0 || s.f_blocks == 0) continue;
    bool remote = m.fs.rfind("nfs", 0) == 0 || m.fs == "cifs" || m.fs == "smb3" || m.fs == "fuse.sshfs";
    bool removable = m.dir.rfind("/media/", 0) == 0 || m.dir.rfind("/run/media/", 0) == 0 || m.dir.rfind("/mnt/", 0) == 0;
    std::string name = m.dir == "/" ? "/" : m.dir.substr(m.dir.rfind('/') + 1);
    w.beginObj();
    w.kv("path", std::string_view(m.dir));
    w.kv("letter", std::string_view(name));
    w.kv("label", "");  // 界面按类型显示「本地磁盘 / 可移动磁盘」
    w.kv("fs", std::string_view(m.fs));
    w.kv("type", remote ? "remote" : removable ? "removable" : "fixed");
    w.kv("total", static_cast<uint64_t>(s.f_blocks) * s.f_frsize);
    w.kv("free", static_cast<uint64_t>(s.f_bfree) * s.f_frsize);
    w.endObj();
  }
  w.endArr();
  return std::move(w.out);
}

bool revealInExplorer(const std::wstring&) { return false; }
bool openUrl(const std::wstring&) { return false; }

}  // namespace ds
