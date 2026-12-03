// 前端资源以 RCDATA 资源嵌入 EXE（gzip 压缩），索引由 web/scripts/embed.mjs 生成。
#include "assets.h"

#include <windows.h>

namespace ds {

namespace {
struct Entry {
  const char* path;
  const char* mime;
  int resId;
  bool immutable;
};
const Entry kEntries[] = {
#include "assets_index.inc"
    {nullptr, nullptr, 0, false},
};
}  // namespace

Asset findAsset(std::string_view path) {
  for (const Entry* e = kEntries; e->path; e++) {
    if (path != e->path) continue;
    HRSRC r = FindResourceW(nullptr, MAKEINTRESOURCEW(e->resId), MAKEINTRESOURCEW(10) /* RT_RCDATA */);
    if (!r) return {};
    HGLOBAL g = LoadResource(nullptr, r);
    if (!g) return {};
    return {LockResource(g), SizeofResource(nullptr, r), e->mime, e->immutable};
  }
  return {};
}

}  // namespace ds
