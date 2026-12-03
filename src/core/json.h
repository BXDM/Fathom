// 只负责输出的轻量 JSON 写出器，自动处理逗号。
#pragma once
#include <cstdint>
#include <cstdio>
#include <string>
#include <string_view>
#include <vector>

namespace ds {

class JsonWriter {
 public:
  std::string out;

  JsonWriter& beginObj() { sep(); out += '{'; first_.push_back(true); return *this; }
  JsonWriter& endObj() { out += '}'; first_.pop_back(); return *this; }
  JsonWriter& beginArr() { sep(); out += '['; first_.push_back(true); return *this; }
  JsonWriter& endArr() { out += ']'; first_.pop_back(); return *this; }

  JsonWriter& key(std::string_view k) {
    sep();
    str(k);
    out += ':';
    afterKey_ = true;
    return *this;
  }
  JsonWriter& val(std::string_view s) { sep(); str(s); return *this; }
  JsonWriter& val(const char* s) { return val(std::string_view(s)); }
  JsonWriter& val(bool b) { sep(); out += b ? "true" : "false"; return *this; }
  JsonWriter& val(int64_t v) { sep(); out += std::to_string(v); return *this; }
  JsonWriter& val(uint64_t v) { sep(); out += std::to_string(v); return *this; }
  JsonWriter& val(int v) { return val(static_cast<int64_t>(v)); }
  JsonWriter& val(unsigned v) { return val(static_cast<uint64_t>(v)); }
  JsonWriter& val(double v) {
    sep();
    char buf[32];
    std::snprintf(buf, sizeof buf, "%.6g", v);
    out += buf;
    return *this;
  }
  JsonWriter& null() { sep(); out += "null"; return *this; }
  // 追加一段已序列化的 JSON 值
  JsonWriter& raw(std::string_view s) { sep(); out += s; return *this; }

  template <class T>
  JsonWriter& kv(std::string_view k, T v) { key(k); return val(v); }

  static void escape(std::string& o, std::string_view s) {
    o += '"';
    for (unsigned char c : s) {
      switch (c) {
        case '"': o += "\\\""; break;
        case '\\': o += "\\\\"; break;
        case '\n': o += "\\n"; break;
        case '\r': o += "\\r"; break;
        case '\t': o += "\\t"; break;
        default:
          if (c < 0x20) {
            char buf[8];
            std::snprintf(buf, sizeof buf, "\\u%04x", c);
            o += buf;
          } else {
            o += static_cast<char>(c);
          }
      }
    }
    o += '"';
  }

 private:
  std::vector<bool> first_;
  bool afterKey_ = false;

  void sep() {
    if (afterKey_) { afterKey_ = false; return; }
    if (first_.empty()) return;
    if (first_.back()) first_.back() = false;
    else out += ',';
  }
  void str(std::string_view s) { escape(out, s); }
};

}  // namespace ds
