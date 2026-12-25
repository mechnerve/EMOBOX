#pragma once
#include <Arduino.h>
#include <map>
// Host stub of LittleFS: files live in memory.
extern std::map<std::string, std::vector<uint8_t>> g_files; extern bool g_fsMountOk;
class File {
 public:
  File() {}
  File(const std::string& p, bool w) : path_(p), write_(w), ok_(true) { if (w) g_files[p].clear(); }
  explicit operator bool() const { return ok_; }
  size_t write(const uint8_t* d, size_t n) { if (!ok_ || !write_) return 0; auto& v = g_files[path_]; v.insert(v.end(), d, d + n); return n; }
  size_t read(uint8_t* d, size_t n) { if (!ok_) return 0; auto& v = g_files[path_]; size_t k = std::min(n, v.size() - pos_); memcpy(d, v.data() + pos_, k); pos_ += k; return k; }
  size_t size() const { auto it = g_files.find(path_); return it == g_files.end() ? 0 : it->second.size(); }
  void close() { ok_ = false; }
 private:
  std::string path_; bool write_ = false, ok_ = false; size_t pos_ = 0;
};
class LittleFSSim {
 public:
  bool begin(bool = false, const char* = "/littlefs", uint8_t = 10, const char* = "spiffs") { return g_fsMountOk; }
  File open(const char* p, const char* mode = "r") {
    bool w = mode[0] == 'w';
    if (!w && !g_files.count(p)) return File();
    return File(p, w);
  }
  bool exists(const char* p) { return g_files.count(p) > 0; }
  bool remove(const char* p) { return g_files.erase(p) > 0; }
  bool rename(const char* a, const char* b) { if (!g_files.count(a)) return false; g_files[b] = g_files[a]; g_files.erase(a); return true; }
};
extern LittleFSSim LittleFS;
