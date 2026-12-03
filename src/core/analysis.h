// 空间分析：对子树前序区间做一次遍历，得到用途、文件年龄、文件大小三组分布，以及容量排行。
#pragma once
#include <cstdint>
#include <string>

#include "classify.h"
#include "tree.h"

namespace ds {

constexpr int kAgeBuckets = 6;   // <30 天、30–90 天、90 天–1 年、1–2 年、2–5 年、>5 年
constexpr int kSizeBuckets = 8;  // <4K、4K–64K、64K–1M、1–16M、16–128M、128M–1G、1–4G、>4G

int64_t nowFiletime();
int ageBucket(int64_t mtimeFt, int64_t nowFt);  // mtime 未知（0）归入最旧一档
int sizeBucket(uint64_t bytes);

std::string jsonAnalysis(const Tree& t, const Classification& c, uint32_t root, int64_t nowFt);

}  // namespace ds
