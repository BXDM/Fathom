#pragma once
#include <cstdint>
#include <string>

namespace ds {

struct VolumeSpace {
  uint64_t total = 0, free = 0;
};

std::string jsonVolumes();
VolumeSpace volumeSpace(const std::wstring& path);
std::wstring fileSystemOf(const std::wstring& path);  // "NTFS" / "exFAT" ...
bool revealInExplorer(const std::wstring& path);
bool openUrl(const std::wstring& url);

}  // namespace ds
