// 提权扫描 worker 与服务进程之间的命名管道协议。
// 消息：[u8 type][u64 len][payload]
//   'P' 进度：u64 items, u64 total, u64 bytes, u8 phase(0 scan / 1 build)
//   'R' 结果：u32 root, str rootPath, str engine, u64 nrecs, recs[], u64 namesLen, names
//   'E' 错误：UTF-8 文本
#pragma once
#include <windows.h>

#include <string>

#include "record.h"

namespace ds::wire {

bool writeAll(HANDLE h, const void* p, size_t n);
bool readAll(HANDLE h, void* p, size_t n, HANDLE ovEvent);

bool sendProgress(HANDLE h, const ScanProgress& p);
bool sendResult(HANDLE h, const ScanBatch& b);
bool sendError(HANDLE h, const std::string& msg);

struct Message {
  char type = 0;
  ScanProgress progress;
  std::string error;
  ScanBatch batch;
};
// 读取一条消息；管道断开返回 false
bool receive(HANDLE h, HANDLE ovEvent, Message& m);

}  // namespace ds::wire
