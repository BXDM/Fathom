// 最小 JSON 解析器：只用于解析小型请求体（如自定义规则，≤ 64 KB）。
// 支持 object / array / string（含 \uXXXX 与代理对）/ number / true / false / null；深度限制 32。
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace ds::json {

struct Value {
  enum Type { Null, Bool, Number, String, Array, Object } type = Null;
  bool b = false;
  double n = 0;
  std::string s;
  std::vector<Value> arr;
  std::map<std::string, Value> obj;

  const Value* get(const std::string& k) const {
    if (type != Object) return nullptr;
    auto it = obj.find(k);
    return it == obj.end() ? nullptr : &it->second;
  }
  std::string str(const std::string& k, const std::string& def = {}) const {
    auto* v = get(k);
    return v && v->type == String ? v->s : def;
  }
};

class Parser {
 public:
  explicit Parser(std::string_view in) : p_(in.data()), e_(in.data() + in.size()) {}

  // 解析失败返回 false，err 给出原因
  bool parse(Value& out, std::string& err) {
    ws();
    if (!value(out, 0)) { err = err_.empty() ? "JSON 格式错误" : err_; return false; }
    ws();
    if (p_ != e_) { err = "JSON 末尾有多余内容"; return false; }
    return true;
  }

 private:
  const char* p_;
  const char* e_;
  std::string err_;

  void ws() { while (p_ < e_ && (*p_ == ' ' || *p_ == '\t' || *p_ == '\n' || *p_ == '\r')) p_++; }
  bool lit(std::string_view w) {
    if (static_cast<size_t>(e_ - p_) < w.size() || std::string_view(p_, w.size()) != w) return false;
    p_ += w.size();
    return true;
  }
  static void putUtf8(std::string& o, uint32_t cp) {
    if (cp < 0x80) o += static_cast<char>(cp);
    else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
  }
  bool hex4(uint32_t& v) {
    if (e_ - p_ < 4) return false;
    v = 0;
    for (int i = 0; i < 4; i++) {
      char c = *p_++;
      v <<= 4;
      if (c >= '0' && c <= '9') v |= c - '0';
      else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
      else return false;
    }
    return true;
  }
  bool string(std::string& o) {
    if (p_ >= e_ || *p_ != '"') return false;
    p_++;
    while (p_ < e_) {
      char c = *p_++;
      if (c == '"') return true;
      if (static_cast<unsigned char>(c) < 0x20) { err_ = "字符串中有控制字符"; return false; }
      if (c != '\\') { o += c; continue; }
      if (p_ >= e_) return false;
      char x = *p_++;
      switch (x) {
        case '"': o += '"'; break;
        case '\\': o += '\\'; break;
        case '/': o += '/'; break;
        case 'b': o += '\b'; break;
        case 'f': o += '\f'; break;
        case 'n': o += '\n'; break;
        case 'r': o += '\r'; break;
        case 't': o += '\t'; break;
        case 'u': {
          uint32_t cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp <= 0xDBFF) {
            uint32_t lo;
            if (!lit("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) { err_ = "无效的代理对"; return false; }
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
            err_ = "无效的代理对";
            return false;
          }
          putUtf8(o, cp);
          break;
        }
        default: return false;
      }
    }
    err_ = "字符串未结束";
    return false;
  }
  bool value(Value& v, int depth) {
    if (depth > 32) { err_ = "嵌套过深"; return false; }
    ws();
    if (p_ >= e_) return false;
    char c = *p_;
    if (c == '{') {
      p_++;
      v.type = Value::Object;
      ws();
      if (p_ < e_ && *p_ == '}') { p_++; return true; }
      for (;;) {
        ws();
        std::string k;
        if (!string(k)) return false;
        ws();
        if (p_ >= e_ || *p_++ != ':') return false;
        Value child;
        if (!value(child, depth + 1)) return false;
        v.obj[std::move(k)] = std::move(child);
        ws();
        if (p_ >= e_) return false;
        if (*p_ == ',') { p_++; continue; }
        if (*p_ == '}') { p_++; return true; }
        return false;
      }
    }
    if (c == '[') {
      p_++;
      v.type = Value::Array;
      ws();
      if (p_ < e_ && *p_ == ']') { p_++; return true; }
      for (;;) {
        Value child;
        if (!value(child, depth + 1)) return false;
        v.arr.push_back(std::move(child));
        ws();
        if (p_ >= e_) return false;
        if (*p_ == ',') { p_++; continue; }
        if (*p_ == ']') { p_++; return true; }
        return false;
      }
    }
    if (c == '"') { v.type = Value::String; return string(v.s); }
    if (lit("true")) { v.type = Value::Bool; v.b = true; return true; }
    if (lit("false")) { v.type = Value::Bool; v.b = false; return true; }
    if (lit("null")) { v.type = Value::Null; return true; }
    if (c == '-' || (c >= '0' && c <= '9')) {
      const char* s = p_;
      if (*p_ == '-') p_++;
      while (p_ < e_ && ((*p_ >= '0' && *p_ <= '9') || *p_ == '.' || *p_ == 'e' || *p_ == 'E' || *p_ == '+' || *p_ == '-')) p_++;
      try {
        v.n = std::stod(std::string(s, p_));
      } catch (...) {
        return false;
      }
      v.type = Value::Number;
      return true;
    }
    return false;
  }
};

}  // namespace ds::json
