#include "shell.h"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <thread>

#include "../core/json.h"
#include "util.h"

namespace ds {

namespace {
std::wstring volumeRoot(const std::wstring& path) {
  wchar_t vol[MAX_PATH];
  if (GetVolumePathNameW(path.c_str(), vol, MAX_PATH)) return vol;
  return path.substr(0, 3);
}
}  // namespace

VolumeSpace volumeSpace(const std::wstring& path) {
  VolumeSpace v;
  ULARGE_INTEGER avail, total, freeAll;
  if (GetDiskFreeSpaceExW(volumeRoot(path).c_str(), &avail, &total, &freeAll)) {
    v.total = total.QuadPart;
    v.free = freeAll.QuadPart;
  }
  return v;
}

std::wstring fileSystemOf(const std::wstring& path) {
  wchar_t fs[MAX_PATH + 1] = {};
  if (GetVolumeInformationW(volumeRoot(path).c_str(), nullptr, 0, nullptr, nullptr, nullptr, fs, MAX_PATH + 1))
    return fs;
  return {};
}

std::string jsonVolumes() {
  JsonWriter w;
  w.beginArr();
  wchar_t buf[512];
  DWORD n = GetLogicalDriveStringsW(511, buf);
  UINT oldMode = SetErrorMode(SEM_FAILCRITICALERRORS);  // 空光驱不弹窗
  for (wchar_t* p = buf; p < buf + n && *p; p += wcslen(p) + 1) {
    UINT type = GetDriveTypeW(p);
    if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE && type != DRIVE_REMOTE) continue;
    wchar_t label[MAX_PATH + 1] = {}, fs[MAX_PATH + 1] = {};
    if (!GetVolumeInformationW(p, label, MAX_PATH + 1, nullptr, nullptr, nullptr, fs, MAX_PATH + 1)) continue;
    ULARGE_INTEGER avail, total, freeAll;
    if (!GetDiskFreeSpaceExW(p, &avail, &total, &freeAll)) continue;
    w.beginObj();
    w.kv("path", std::string_view(toUtf8(p)));
    w.kv("letter", std::string_view(toUtf8(std::wstring(p, 2))));
    w.kv("label", std::string_view(toUtf8(label)));
    w.kv("fs", std::string_view(toUtf8(fs)));
    w.kv("type", type == DRIVE_FIXED ? "fixed" : type == DRIVE_REMOVABLE ? "removable" : "remote");
    w.kv("total", static_cast<uint64_t>(total.QuadPart));
    w.kv("free", static_cast<uint64_t>(freeAll.QuadPart));
    w.endObj();
  }
  SetErrorMode(oldMode);
  w.endArr();
  return std::move(w.out);
}

bool revealInExplorer(const std::wstring& path) {
  // Shell API 需要 STA；放到独立线程，避免占用 HTTP 线程的 COM 状态
  bool ok = false;
  std::thread([&] {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE))) return;
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (SUCCEEDED(SHParseDisplayName(path.c_str(), nullptr, &pidl, 0, nullptr))) {
      ok = SUCCEEDED(SHOpenFolderAndSelectItems(pidl, 0, nullptr, 0));
      CoTaskMemFree(pidl);
    }
    CoUninitialize();
  }).join();
  return ok;
}

bool openUrl(const std::wstring& url) {
  return reinterpret_cast<INT_PTR>(ShellExecuteW(nullptr, L"open", url.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) > 32;
}

}  // namespace ds
