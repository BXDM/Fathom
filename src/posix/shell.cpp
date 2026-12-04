// Linux：挂载点列表（/proc/self/mountinfo）与容量（statvfs）。没有资源管理器，不支持定位。
#include "../win/shell.h"

#include <sys/statvfs.h>

#include <cstdio>
#include <string>
#include <vector>

#include "../core/json.h"
#include "mounts.h"
#include "util.h"

namespace ds {

namespace {

bool realFs(const std::string& fs) {
  static const char* kFs[] = {"ext2", "ext3", "ext4", "xfs", "btrfs", "f2fs", "zfs", "vfat", "exfat", "ntfs",
                              "ntfs3", "fuseblk", "hfsplus", "nfs", "nfs4", "cifs", "smb3", "fuse.sshfs"};
  for (auto k : kFs)
    if (fs == k) return true;
  return false;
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
