#pragma once
#include <cstddef>
#include <string_view>

namespace ds {

struct Asset {
  const void* data = nullptr;  // gzip 压缩后的内容
  size_t size = 0;
  const char* mime = nullptr;
  bool immutable = false;      // 带 hash 的文件可长缓存
};

// path 形如 "/index.html"；找不到返回 data == nullptr
Asset findAsset(std::string_view path);

}  // namespace ds
