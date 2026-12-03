// 前端资源由 assets.S 用 .incbin 嵌入可执行文件（gzip 压缩），索引由 web/scripts/embed.mjs 生成。
#include "../server/assets.h"

#include <cstdint>

#define FATHOM_ASSET(id) extern "C" const uint8_t fathom_asset_##id[], fathom_asset_##id##_end[];
#include "assets_syms.inc"
#undef FATHOM_ASSET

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
struct Blob {
  int id;
  const uint8_t* begin;
  const uint8_t* end;
};
const Blob kBlobs[] = {
#define FATHOM_ASSET(id) {id, fathom_asset_##id, fathom_asset_##id##_end},
#include "assets_syms.inc"
#undef FATHOM_ASSET
    {0, nullptr, nullptr},
};
}  // namespace

Asset findAsset(std::string_view path) {
  for (const Entry* e = kEntries; e->path; e++) {
    if (path != e->path) continue;
    for (const Blob* b = kBlobs; b->begin; b++)
      if (b->id == e->resId) return {b->begin, static_cast<size_t>(b->end - b->begin), e->mime, e->immutable};
    return {};
  }
  return {};
}

}  // namespace ds
